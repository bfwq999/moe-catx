# -*- coding: utf-8 -*-
"""IT-7 设备 WS 连接生命周期 → 状态中枢推送（moecat-home · IP-7 / AC-38 / AC-39 / AC-40）。

真实依赖：真实 `core/websocket_server.WebSocketServer._handle_connection` 的连接建立 /
断开事件 + 系统动态分配端口的真实 WebSocket 连接 + 内存 app 连接 + 进程内缓存。
不桩掉 `set_device_online` 与缓存读取，不直调 `set_device_online` 模拟上下线。
端口由内核动态分配（bind 0）、测毕随 `async with` 释放；数据库用 /tmp 独立临时库。
"""
import asyncio
import os
import tempfile
from typing import Any, Dict, List

import pytest
import websockets
from sqlalchemy import create_engine, text
from sqlalchemy.orm import sessionmaker

from config.logger import setup_logging
from core import websocket_server as ws_mod
from core.api import moecat_home_forward as fwd
from core.user import models

DEVICE_ID = "dev-it7"
USER_ID = 1


class MemoryAppConn:
    """app 连接内存桩：同步收集下行帧（真实 WS 通道的 send 是协程，此处同 seam）。"""

    def __init__(self) -> None:
        self.frames: List[Dict[str, Any]] = []

    def send(self, frame: Dict[str, Any]) -> None:
        self.frames.append(frame)


class StubConnectionHandler:
    """只替换会话栈，保持「长驻直到真实断开」的生命周期语义；钩子与缓存均不桩。"""

    entered: asyncio.Event = None

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        self.device_id = DEVICE_ID
        self.server = None

    async def handle_connection(self, websocket: Any) -> None:
        if StubConnectionHandler.entered is not None:
            StubConnectionHandler.entered.set()
        async for _ in websocket:
            pass


@pytest.fixture(scope="module")
def it_engine():
    """独立临时 SQLite：只建 t_devices（绑定关系）；设备状态走进程内缓存。"""
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    eng = create_engine(f"sqlite:///{path}", connect_args={"check_same_thread": False})
    models.Device.__table__.create(eng, checkfirst=True)
    yield eng
    eng.dispose()
    if os.path.exists(path):
        os.remove(path)


@pytest.fixture(autouse=True)
def _setup(it_engine, monkeypatch):
    """每例复位：清绑定表、把 DB 会话指向临时库、替换会话栈、清转发层内存态。"""
    with it_engine.connect() as conn:
        conn.execute(text("DELETE FROM t_devices"))
        conn.commit()
    sm = sessionmaker(bind=it_engine, expire_on_commit=False)
    monkeypatch.setattr(fwd, "get_session", lambda: sm())

    def bound_device_ids(user_id: int) -> List[str]:
        """绑定关系查询走本用例临时库（等价生产实现）。

        其它测试模块存在模块级永久打桩（test_app_ws_handler.py 顶层直接赋值
        fwd._sync_user_device_ids），会让全量跑时的快照路径恒返回空；此处按用例
        内 monkeypatch 恢复为真实查库，保证 IT-7 不受跨模块状态污染。
        """
        with sm() as session:
            return [
                row[0]
                for row in session.query(models.Device.device_id)
                .filter(models.Device.user_id == user_id)
                .all()
            ]

    monkeypatch.setattr(fwd, "_sync_user_device_ids", bound_device_ids)
    monkeypatch.setattr(ws_mod, "ConnectionHandler", StubConnectionHandler)
    fwd.__reset_for_test()
    StubConnectionHandler.entered = None
    yield
    fwd.__reset_for_test()
    StubConnectionHandler.entered = None


def _make_server() -> ws_mod.WebSocketServer:
    """绕过重量级模块初始化，只保留 `_handle_connection` 真实方法所需属性。"""
    server = ws_mod.WebSocketServer.__new__(ws_mod.WebSocketServer)
    server.config = {"server": {"auth": {"enabled": False}, "auth_key": "it7"}}
    server.logger = setup_logging()
    server._connections = []
    server._connections_lock = asyncio.Lock()
    server.auth_enable = False
    server.allowed_devices = set()
    server.auth = None
    for attr in ("_vad", "_asr", "_llm", "_memory", "_intent"):
        setattr(server, attr, None)
    # EOU 判停组件（20261113_asr-eot → 20261129）：__init__ 只装配 EOU provider
    server._eou = None
    return server


def _bind_device(engine) -> None:
    sm = sessionmaker(bind=engine, expire_on_commit=False)
    with sm() as session:
        session.add(models.Device(user_id=USER_ID, device_id=DEVICE_ID, device_name="IT-7 设备"))
        session.commit()


async def _wait_until(predicate, timeout: float = 2.0) -> bool:
    loop = asyncio.get_event_loop()
    deadline = loop.time() + timeout
    while loop.time() < deadline:
        if predicate():
            return True
        await asyncio.sleep(0.01)
    return False


def _state_frames(app: MemoryAppConn) -> List[Dict[str, Any]]:
    return [f for f in app.frames if f["n"] == "state"]


@pytest.mark.asyncio
async def test_IT_7_1_device_ws_online_pushes_state_online_true_while_connected(it_engine):
    """① 设备 WS 建立且连接仍在线期间，绑定用户 App 即收到 state{online:true}（AC-38）。"""
    _bind_device(it_engine)
    app = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app)
    StubConnectionHandler.entered = asyncio.Event()
    server = _make_server()

    async with websockets.serve(server._handle_connection, "127.0.0.1", 0) as ws_server:
        port = ws_server.sockets[0].getsockname()[1]
        async with websockets.connect(
            f"ws://127.0.0.1:{port}/xiaozhi/v1/",
            additional_headers={"device-id": DEVICE_ID, "client-id": DEVICE_ID},
        ):
            await asyncio.wait_for(StubConnectionHandler.entered.wait(), timeout=2.0)
            # 连接此刻仍在线：上线帧必须已经发出，而不是等断开瞬间才补发
            assert any(f["d"].get("online") is True for f in _state_frames(app)), (
                "设备 WS 在线期间未推 state{online:true}；上线钩子不得挂在长驻 "
                "handle_connection 返回之后"
            )
            state = await asyncio.to_thread(fwd._sync_read_state, DEVICE_ID)
            assert state is not None and state["online"] is True


@pytest.mark.asyncio
async def test_IT_7_2_device_ws_close_pushes_state_online_false(it_engine):
    """③ 设备 WS 断开 → 绑定用户 App 收到 state{online:false}（AC-39）。"""
    _bind_device(it_engine)
    app = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app)
    StubConnectionHandler.entered = asyncio.Event()
    server = _make_server()

    async with websockets.serve(server._handle_connection, "127.0.0.1", 0) as ws_server:
        port = ws_server.sockets[0].getsockname()[1]
        async with websockets.connect(
            f"ws://127.0.0.1:{port}/xiaozhi/v1/",
            additional_headers={"device-id": DEVICE_ID, "client-id": DEVICE_ID},
        ):
            await asyncio.wait_for(StubConnectionHandler.entered.wait(), timeout=2.0)
        assert await _wait_until(
            lambda: any(f["d"].get("online") is False for f in _state_frames(app))
        ), "设备 WS 断开后未推 state{online:false}"


@pytest.mark.asyncio
async def test_IT_7_3_app_snapshot_contains_online_after_device_up(it_engine):
    """④ 设备已上线时 app 建立 / 重连，快照帧含 online:true（AC-34/AC-40）与 mood=100（AC-48）。"""
    _bind_device(it_engine)
    app = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app)
    StubConnectionHandler.entered = asyncio.Event()
    server = _make_server()

    async with websockets.serve(server._handle_connection, "127.0.0.1", 0) as ws_server:
        port = ws_server.sockets[0].getsockname()[1]
        async with websockets.connect(
            f"ws://127.0.0.1:{port}/xiaozhi/v1/",
            additional_headers={"device-id": DEVICE_ID, "client-id": DEVICE_ID},
        ):
            await asyncio.wait_for(StubConnectionHandler.entered.wait(), timeout=2.0)
            pushed = await fwd.push_user_snapshot(USER_ID)
            assert pushed == 1
            snapshot = _state_frames(app)[-1]
            assert snapshot["d"].get("online") is True, (
                "设备在线时 app 重连快照缺 online:true；缓存须由连接建立钩子写入"
            )
            assert snapshot["d"].get("mood") == 100, (
                "缓存首次建立即写心情初值 100，绑定用户快照须恒带 mood（AC-48）；"
                "不得等到首次互动才初始化，也不得呈未知态"
            )
