# -*- coding: utf-8 -*-
"""IT-5 跨端链 server 段：MoeCatHomeDeviceStateIT（归属 20261102_moecat-home · tasks T20）。

集成点 IP-5（integration-test.md）：embedded2 `SendTyped` 产物 → server `core/handle/`
真实分发 + 转写映射 + 心情维护 → app WS 通道帧（本期以内存 app 连接桩接 seam，真实
通道归 20261104_moecat-server-channel）。

「三端同一组帧样本」纪律：本文件定义的样本即固件 SendTyped 产物形状（embedded2 份
§1.3/§1.4），mobile 段（__tests__/it/MoeCatHomeDeviceStateIT.test.tsx）以同形状 JSON
作为注入样本，不各自造数据。

与单元测试（test_moecat_home_state.py）的分工：本文件走 TextMessageProcessor 全链路
（JSON 文本 → 信封拍平 → Registry 分发），单元测试走 Registry.get_handler 层。
"""
import json
import os
import tempfile
from typing import Any, Dict, List

import pytest
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker

from core.user import models
from core.api import moecat_home_forward as fwd
from core.handle.textHandle import message_processor
from config.logger import setup_logging

# ---------------------------------------------------------------------------
# 三端共享帧样本（embedded2 SendTyped 产物形状；mobile 段同形状注入）
# ---------------------------------------------------------------------------
SAMPLE_DEVICE_STATE_ONLINE = {"session_id": "sess-a", "type": "device_state",
                              "payload": {"battery": 85, "charging": False}}
SAMPLE_DEVICE_STATE_CHARGING = {"session_id": "sess-a", "type": "device_state",
                                "payload": {"battery": 72, "charging": True}}
SAMPLE_DEVICE_EVENT_TOUCH = {"session_id": "sess-a", "type": "device_event",
                             "payload": {"action": "touch"}}
SAMPLE_DEVICE_EVENT_PICKED = {"session_id": "sess-a", "type": "device_event",
                              "payload": {"action": "picked"}}
SAMPLE_DEVICE_EVENT_SHAKEN = {"session_id": "sess-a", "type": "device_event",
                              "payload": {"action": "shaken"}}


# ---------------------------------------------------------------------------
# 夹具（与单测同构：临时 SQLite + seam 打桩 + 状态复位）
# ---------------------------------------------------------------------------
@pytest.fixture(scope="module")
def fwd_engine():
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    eng = create_engine(f"sqlite:///{path}", connect_args={"check_same_thread": False})
    models.Device.__table__.create(eng, checkfirst=True)
    models.DeviceState.__table__.create(eng, checkfirst=True)
    yield eng
    eng.dispose()
    if os.path.exists(path):
        os.remove(path)


@pytest.fixture(autouse=True)
def _clean_fwd_tables(fwd_engine):
    from sqlalchemy import text

    with fwd_engine.connect() as conn:
        conn.execute(text("DELETE FROM t_devices"))
        conn.execute(text("DELETE FROM t_device_state"))
        conn.commit()
    yield


@pytest.fixture(autouse=True)
def _patch_forward_db(fwd_engine, monkeypatch):
    sm = sessionmaker(bind=fwd_engine, expire_on_commit=False)

    def fake_get_session():
        return sm()

    monkeypatch.setattr(fwd, "get_session", fake_get_session)


@pytest.fixture(autouse=True)
def _reset_forward_state():
    fwd.__reset_for_test()
    yield
    fwd.__reset_for_test()


class ITConn:
    """设备连接桩：真实分发链只需要 device_id 与 logger。"""

    def __init__(self, device_id: str):
        self.device_id = device_id
        self.logger = setup_logging()


class MemoryAppConn:
    def __init__(self) -> None:
        self.frames: List[Dict[str, Any]] = []

    def send(self, frame: Dict[str, Any]) -> None:
        self.frames.append(frame)


async def send_raw(conn: ITConn, envelope: Dict[str, Any]) -> None:
    """经真实 TextMessageProcessor 分发（JSON 文本入口，含信封拍平）。"""
    await message_processor.process_message(conn, json.dumps(envelope))


def bind(engine, user_id: int, device_id: str) -> None:
    sm = sessionmaker(bind=engine, expire_on_commit=False)
    with sm() as session:
        session.add(models.Device(user_id=user_id, device_id=device_id, device_name="测试设备"))
        session.commit()


# ---------------------------------------------------------------------------
# IT-5 server 段断言（integration-test.md IP-5 断言①~⑤ 的 server 侧承接）
# ---------------------------------------------------------------------------
class TestMoeCatHomeDeviceStateIT:
    """IP-5 设备事实端到端链 · server 段（真实 core/handle 分发 + 内存 app 连接）。"""

    @pytest.mark.asyncio
    async def test_ip5_1_battery_charging_field_consistency(self, fwd_engine):
        """断言①：电量/充电从上报样本到 state 帧字段值一致（AC-30）。"""
        bind(fwd_engine, 1, "dev1")
        app = MemoryAppConn()
        fwd.register_app_connection(1, app)
        conn = ITConn("dev1")

        await send_raw(conn, SAMPLE_DEVICE_STATE_ONLINE)

        assert len(app.frames) == 1
        frame = app.frames[0]
        assert frame["t"] == "evt" and frame["n"] == "state"
        assert frame["d"]["deviceId"] == "dev1"
        assert frame["d"]["battery"] == SAMPLE_DEVICE_STATE_ONLINE["payload"]["battery"]
        assert frame["d"]["charging"] == SAMPLE_DEVICE_STATE_ONLINE["payload"]["charging"]

    @pytest.mark.asyncio
    async def test_ip5_2_interaction_events_to_frames_with_dedup(self, fwd_engine):
        """断言②：touch/picked/shaken 到事件帧形状一致；120ms 同类去重（AC-31）。"""
        bind(fwd_engine, 1, "dev1")
        app = MemoryAppConn()
        fwd.register_app_connection(1, app)
        conn = ITConn("dev1")

        await send_raw(conn, SAMPLE_DEVICE_EVENT_TOUCH)
        await send_raw(conn, SAMPLE_DEVICE_EVENT_PICKED)
        await send_raw(conn, SAMPLE_DEVICE_EVENT_SHAKEN)
        await send_raw(conn, SAMPLE_DEVICE_EVENT_TOUCH)  # 120ms 内同类重复 → 去重

        names = [(f["n"], f["d"]) for f in app.frames]
        # 每有效事件两帧（事件帧 + state{mood}），重复的 touch 被去重：3 对而非 4 对
        assert names[0] == ("touch", {"deviceId": "dev1"})
        assert names[2] == ("imu", {"deviceId": "dev1", "action": "picked"})
        assert names[4] == ("imu", {"deviceId": "dev1", "action": "shaken"})
        assert len(app.frames) == 6

    @pytest.mark.asyncio
    async def test_ip5_3_mood_server_maintained_and_clamped(self, fwd_engine):
        """断言③：服务端 mood+1 钳制、payload mood 忽略、上行不产生 mood 语义（AC-32/INV-6）。"""
        bind(fwd_engine, 1, "dev1")
        app = MemoryAppConn()
        fwd.register_app_connection(1, app)
        conn = ITConn("dev1")

        # payload 混入 mood（固件侧违约场景）→ 服务端忽略，按自身规则维护
        envelope = {"session_id": "sess-a", "type": "device_event",
                    "payload": {"action": "touch", "mood": 999}}
        await send_raw(conn, envelope)

        mood_frames = [f for f in app.frames if f["n"] == "state"]
        assert len(mood_frames) == 1
        assert mood_frames[0]["d"] == {"deviceId": "dev1", "mood": 100}  # 初值 100 +1 钳制
        # sm 每连接单调：事件帧 s=1、state 帧 s=2
        assert [f["s"] for f in app.frames] == [1, 2]

    @pytest.mark.asyncio
    async def test_ip5_4_only_bound_users_receive(self, fwd_engine):
        """断言④：只推绑定用户、未绑定设备零帧（AC-33）。"""
        bind(fwd_engine, 1, "dev1")
        bound, unbound = MemoryAppConn(), MemoryAppConn()
        fwd.register_app_connection(1, bound)
        fwd.register_app_connection(2, unbound)

        await send_raw(ITConn("dev1"), SAMPLE_DEVICE_STATE_CHARGING)
        await send_raw(ITConn("devX"), SAMPLE_DEVICE_STATE_ONLINE)  # 未绑定设备

        assert len(bound.frames) == 1
        assert bound.frames[0]["d"]["charging"] is True
        assert unbound.frames == []

    @pytest.mark.asyncio
    async def test_ip5_5_reconnect_snapshot_exactly_once(self, fwd_engine):
        """断言⑤：连接建立/重连各恰一次 state 快照，s 重连从头计（AC-34）。"""
        bind(fwd_engine, 1, "dev1")
        app = MemoryAppConn()
        fwd.register_app_connection(1, app)
        await send_raw(ITConn("dev1"), SAMPLE_DEVICE_STATE_ONLINE)

        pushed = await fwd.push_user_snapshot(1)
        assert pushed == 1
        snapshot = app.frames[-1]
        assert snapshot["n"] == "state"
        assert snapshot["d"]["battery"] == 85

        # 重连：注销 + 重新登记 → 恰一次快照、s 从头计
        fwd.unregister_app_connection(app)
        app2 = MemoryAppConn()
        fwd.register_app_connection(1, app2)
        assert await fwd.push_user_snapshot(1) == 1
        assert app2.frames[0]["s"] == 1
        assert app2.frames[0]["d"]["battery"] == 85
