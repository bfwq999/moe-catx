# -*- coding: utf-8 -*-
"""IT：push_user_snapshot 末帧确定性——当前默认设备帧固定为末帧。

真实链路：真实 ``_sync_user_device_ids`` 查询（/tmp 临时库排序）+ 真实快照组装
``_snapshot_d`` + 真实 ``push_to_user`` 推送；app 连接为内存桩（同既有 IT 的 seam
范式）。设备状态走进程内缓存（``_state_cache``），online 已知 / 未知两态都覆盖。

覆盖：moecat-home AC-43（末帧确定性）、moecat-app AC-55（每帧恒带 deviceId 键）。
不变量：推送范围不变（仍推全部绑定设备）；``_snapshot_d`` 形状零变更。
"""
import os
import tempfile
from typing import Any, Dict, List

import pytest
from sqlalchemy import create_engine, text
from sqlalchemy.orm import sessionmaker

from core.api import moecat_home_forward as fwd
from core.user import models

USER_ID = 9


class MemoryAppConn:
    """app 连接内存桩：同步收集下行帧（真实 WS 通道的 send 是协程，此处同 seam）。"""

    def __init__(self) -> None:
        self.frames: List[Dict[str, Any]] = []

    def send(self, frame: Dict[str, Any]) -> None:
        self.frames.append(frame)


@pytest.fixture(scope="module")
def order_engine():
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
def _setup(order_engine, monkeypatch):
    """每例复位：清绑定表、forward 层 DB 会话指向临时库、清转发层内存态。"""
    with order_engine.connect() as conn:
        conn.execute(text("DELETE FROM t_devices"))
        conn.commit()
    sm = sessionmaker(bind=order_engine, expire_on_commit=False)
    monkeypatch.setattr(fwd, "get_session", lambda: sm())
    fwd.__reset_for_test()
    yield
    fwd.__reset_for_test()


def _add_device(engine, device_id: str, is_default: bool) -> None:
    """按给定默认标记插入一台绑定设备（主键 id 随插入顺序自增）。"""
    sm = sessionmaker(bind=engine, expire_on_commit=False)
    with sm() as session:
        session.add(
            models.Device(
                user_id=USER_ID,
                device_id=device_id,
                device_name=f"设备-{device_id}",
                is_default=is_default,
            )
        )
        session.commit()


async def test_AC43_push_user_snapshot_puts_default_device_frame_last(order_engine):
    """AC-43：用户绑两台设备（新设备 is_default=true），push_user_snapshot 恰 2 帧、
    末帧 deviceId = is_default=true 设备。

    故意让默认设备**先**绑定（主键 id 更小）：若实现按绑定序 / 主键序推送（旧实现
    即如此），默认帧会排首、用例即失败——以此锁定「默认设备帧为末帧」由 is_default
    排序保证，而非插入顺序的巧合。
    """
    # 插入顺序：默认设备在前（id 小）、非默认设备在后（id 大）
    _add_device(order_engine, "dev-default", True)
    _add_device(order_engine, "dev-other", False)
    app = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app)

    pushed = await fwd.push_user_snapshot(USER_ID)

    # 恰 2 帧：推送范围不变（全部绑定设备各一帧），只是顺序确定化
    assert pushed == 2
    assert len(app.frames) == 2
    assert all(f["n"] == "state" for f in app.frames)
    assert all(f["t"] == "evt" for f in app.frames)
    # 非默认帧在前、默认帧收尾（末帧 = 当前默认设备）
    assert app.frames[0]["d"]["deviceId"] == "dev-other"
    assert app.frames[1]["d"]["deviceId"] == "dev-default"


async def test_AC55_every_snapshot_frame_carries_deviceId_even_when_state_unknown(order_engine):
    """AC-55（moecat-app）：每帧载荷恒带 deviceId 键（含 online/battery 未知时）。

    dev-a 预置在线事实（真实缓存写入路径 _sync_set_online）→ 帧含 online/charging
    已知布尔；dev-b 空缓存（online/battery/mood 全未知）→ 帧只带 deviceId/bound，
    不缺 deviceId、也不臆造未知字段。
    """
    _add_device(order_engine, "dev-a", True)
    _add_device(order_engine, "dev-b", False)
    # dev-a 的在线事实走真实缓存写入口（与连接生命周期同一函数）
    import asyncio

    await asyncio.to_thread(fwd._sync_set_online, "dev-a", True)
    app = MemoryAppConn()
    fwd.register_app_connection(USER_ID, app)

    pushed = await fwd.push_user_snapshot(USER_ID)

    assert pushed == 2
    frames_by_device = {f["d"]["deviceId"]: f["d"] for f in app.frames}
    # 每帧恒带 deviceId 键（冻结契约 d 必带 deviceId）
    assert set(frames_by_device) == {"dev-a", "dev-b"}
    # 已知态如实携带：dev-a online=True（缓存事实）、charging=False（持久布尔事实），
    # 缓存经上线钩子建立即写心情初值 100（20261203_mood-init / AC-48）
    assert frames_by_device["dev-a"]["online"] is True
    assert frames_by_device["dev-a"]["charging"] is False
    assert frames_by_device["dev-a"]["mood"] == 100
    # battery 从未上报：两帧都不臆造
    for d in frames_by_device.values():
        assert "battery" not in d
    # 全未知设备（缓存从未建立）：帧最小形状只有 deviceId + bound，mood 不臆造
    assert frames_by_device["dev-b"] == {"deviceId": "dev-b", "bound": True}
