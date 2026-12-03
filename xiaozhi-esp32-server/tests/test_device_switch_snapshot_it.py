# -*- coding: utf-8 -*-
"""IT：set-default 切换成功 → 恰推 1 帧 state 快照给该用户全部 app 连接。

真实依赖：真实 ``DeviceHandler.handle_set_default`` 路由（aiohttp TestServer，端口由
内核动态分配，遵守测试端口纪律）+ 真实 ``DeviceService.set_default_device``（真实落
/tmp 临时 SQLite）+ 真实 ``snapshot_state`` 推送链（绑定关系查临时库、状态读进程内
缓存）；app 连接为内存桩（同既有 IT 的 seam 范式）。鉴权仅打桩 ``decode_token``
（鉴权不是本测对象，``_current_user_id`` 保持真实代码）。

覆盖：moecat-home AC-41 / AC-18、moecat-device AC-17。
T32 缺陷驱动口径：实现补重推之前 AC-41 / AC-17 必须先跑失败（旧实现成功后零推送）。
"""
import asyncio
import os
import tempfile
from typing import Any, Dict, List

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer
from sqlalchemy import create_engine, text
from sqlalchemy.orm import sessionmaker

from core.api import moecat_home_forward as fwd
from core.user import models
from core.user.device_handler import DeviceHandler

# 导入期（collection，先于任何 fixture）固化真实 DeviceService：
# conftest.patch_device_service 会在用例运行期把 core.user.device.DeviceService
# 换成桩，此处绑定不受影响，用于在夹具里显式固化 handler 的真实装配。
from core.user.device import DeviceService as RealDeviceService

USER_ID = 7
OLD_DEVICE = "dev-old"  # 既有默认设备（is_default=true）
NEW_DEVICE = "dev-new"  # 待切换的新设备（is_default=false）


class MemoryAppConn:
    """app 连接内存桩：同步收集下行帧（真实 WS 通道的 send 是协程，此处同 seam）。"""

    def __init__(self) -> None:
        self.frames: List[Dict[str, Any]] = []

    def send(self, frame: Dict[str, Any]) -> None:
        self.frames.append(frame)


@pytest.fixture(scope="module")
def switch_engine():
    """独立临时 SQLite（/tmp），仅承载 t_devices 绑定关系；设备状态走进程内缓存。"""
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
def _setup(switch_engine, monkeypatch):
    """每例复位：清绑定表、DB 会话指向临时库（service 层与 forward 层）、清转发内存态。"""
    with switch_engine.connect() as conn:
        conn.execute(text("DELETE FROM t_devices"))
        conn.commit()
    sm = sessionmaker(bind=switch_engine, expire_on_commit=False)
    # forward 层在导入期绑定 get_session 名，须直接打桩其模块命名空间
    monkeypatch.setattr(fwd, "get_session", lambda: sm())
    # DeviceService（core.user.device）同样在导入期绑定 get_session 名
    monkeypatch.setattr("core.user.device.get_session", lambda: sm())
    # device_handler 在导入期绑定 decode_token 名（conftest.patch_token 只覆盖
    # jwt_util 与 alarm_handler 两处），此处打桩为固定用户，鉴权链路保持真实代码
    monkeypatch.setattr(
        "core.user.device_handler.decode_token",
        lambda token, config=None: {"sub": str(USER_ID)},
    )
    # 显式固化真实 DeviceService（防 conftest 桩经其它导入路径渗入 handler）
    monkeypatch.setattr("core.user.device_handler.DeviceService", RealDeviceService)
    fwd.__reset_for_test()
    yield
    fwd.__reset_for_test()


def _bind_two_devices(engine) -> None:
    """绑定两台设备：旧设备为默认（is_default=true）、新设备非默认（切换后成为默认）。"""
    sm = sessionmaker(bind=engine, expire_on_commit=False)
    with sm() as session:
        session.add(
            models.Device(
                user_id=USER_ID, device_id=OLD_DEVICE, device_name="旧设备", is_default=True
            )
        )
        session.add(
            models.Device(
                user_id=USER_ID, device_id=NEW_DEVICE, device_name="新设备", is_default=False
            )
        )
        session.commit()


def _device_defaults(engine) -> Dict[str, bool]:
    """读临时库的设备默认归属（断言切换 / 失败路径的落库事实）。"""
    sm = sessionmaker(bind=engine, expire_on_commit=False)
    with sm() as session:
        rows = session.query(models.Device.device_id, models.Device.is_default).all()
        return {r[0]: bool(r[1]) for r in rows}


def _make_client() -> TestClient:
    """真实 DeviceHandler + 冻结契约路由（本测只需 set-default 路由，端口内核分配）。"""
    handler = DeviceHandler(config={}, websocket_server=None)
    app = web.Application()
    app.router.add_post("/xiaozhi/device/set-default", handler.handle_set_default)
    return TestClient(TestServer(app))


def _state_frames(app: MemoryAppConn) -> List[Dict[str, Any]]:
    return [f for f in app.frames if f["n"] == "state"]


async def test_AC41_set_default_success_pushes_exactly_one_state_frame(switch_engine):
    """AC-41：切换成功 → app 连接恰收 1 帧 state；deviceId=新默认设备、online=连接
    事实、不臆造 battery/mood；set-default 成功响应体形状零变更（统一响应体成功态）。
    """
    _bind_two_devices(switch_engine)
    # 预置新设备的在线事实（与连接生命周期同一缓存写入路径 _sync_set_online；
    # 完整 WS 连接生命周期 → 在线帧已由 IT-7 覆盖，不在此重复起真实 WS）
    await asyncio.to_thread(fwd._sync_set_online, NEW_DEVICE, True)
    app = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app)

    client = _make_client()
    await client.start_server()
    try:
        # 切换前：0 帧
        assert app.frames == []
        resp = await client.post(
            "/xiaozhi/device/set-default",
            json={"device_id": NEW_DEVICE},
            headers={"Authorization": "Bearer test-token"},
        )
        assert resp.status == 200
        body = await resp.json()
        # 响应体形状零变更：仍为既有 _unified 成功形状（ok=true、data 空对象）
        assert body == {"ok": True, "data": {}}
    finally:
        await client.close()

    # 恰 1 帧 state（除 state 外无其它事件帧）
    assert len(app.frames) == 1
    assert len(_state_frames(app)) == 1
    frame = app.frames[0]
    assert frame["t"] == "evt"
    assert frame["s"] == 1  # 连接内首帧
    d = frame["d"]
    assert d["deviceId"] == NEW_DEVICE
    assert d["bound"] is True
    assert d["online"] is True  # online = 该设备连接事实（缓存预置在线）
    # battery 从未上报 → 不臆造；缓存经上线钩子建立即写心情初值 100（20261203_mood-init / AC-48）
    assert "battery" not in d
    assert d["mood"] == 100
    # 落库事实：新设备已是默认、旧设备退位（帧推的确实是「新默认设备」）
    defaults = _device_defaults(switch_engine)
    assert defaults[NEW_DEVICE] is True
    assert defaults[OLD_DEVICE] is False


async def test_AC17_frame_delivered_to_every_app_connection_of_user(switch_engine):
    """AC-17（moecat-device）：帧推给该用户全部 app 连接——同用户双连接各收 1 帧；
    帧序列 = 切换前 0 帧 → 成功后恰 1 帧；其它用户的连接不收帧。
    """
    _bind_two_devices(switch_engine)
    app1 = MemoryAppConn()
    app2 = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app1)
    fwd.register_app_connection(USER_ID, app2)
    other_user_conn = MemoryAppConn()
    fwd.register_app_connection(USER_ID + 1, other_user_conn)

    client = _make_client()
    await client.start_server()
    try:
        # 切换前：双连接均为 0 帧
        assert app1.frames == []
        assert app2.frames == []
        resp = await client.post(
            "/xiaozhi/device/set-default",
            json={"device_id": NEW_DEVICE},
            headers={"Authorization": "Bearer test-token"},
        )
        assert resp.status == 200
        body = await resp.json()
        assert body["ok"] is True
    finally:
        await client.close()

    # 成功后：每条该用户的连接各恰收 1 帧 state，帧序号各连接独立从 1 计
    for app in (app1, app2):
        assert len(app.frames) == 1
        assert app.frames[0]["n"] == "state"
        assert app.frames[0]["s"] == 1
        assert app.frames[0]["d"]["deviceId"] == NEW_DEVICE
    # 其它用户的连接零帧
    assert other_user_conn.frames == []


async def test_AC18_set_default_failure_pushes_zero_frames_and_failure_body(switch_engine):
    """AC-18：切换失败（device_id 未绑定 / 非法空值）→ 推送帧数 0、响应体失败态
    （ok=false + message）、状态码 400；默认归属不被破坏。
    """
    _bind_two_devices(switch_engine)
    cases = (
        ("未绑定", {"device_id": "ghost-dev"}, "未找到该设备的绑定记录"),
        ("非法空值", {"device_id": ""}, "设备ID不能为空"),
    )
    for label, payload, expected_message in cases:
        app = MemoryAppConn()
        fwd.register_app_connection(USER_ID, app)
        client = _make_client()
        await client.start_server()
        try:
            resp = await client.post(
                "/xiaozhi/device/set-default",
                json=payload,
                headers={"Authorization": "Bearer test-token"},
            )
            assert resp.status == 400, label
            body = await resp.json()
            assert body["ok"] is False, label
            assert body["message"] == expected_message, label
            # 失败路径零推送
            assert app.frames == [], label
        finally:
            await client.close()
            fwd.unregister_app_connection(app)
        # 失败不改变默认归属：旧设备仍为默认、新设备仍非默认
        defaults = _device_defaults(switch_engine)
        assert defaults[OLD_DEVICE] is True, label
        assert defaults[NEW_DEVICE] is False, label
