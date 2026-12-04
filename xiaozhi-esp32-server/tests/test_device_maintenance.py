# -*- coding: utf-8 -*-
"""设备维护三接口回归（20261202_device-info-align 第二轮 · moecat-device S-4）。

独立临时 SQLite（绝不读写 data/xiaozhi.db）；aiohttp TestClient 端口由框架动态分配。
"""
import asyncio
import json

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker

from core.api import maintenance_forward as fwd
from core.api import ota_handler as ota_mod
from core.user import database as db_mod
from core.user import device_maintenance_handler as dmh
from core.user import models
from core.user.device_maintenance_handler import DeviceMaintenanceHandler

USER_ID = 42
DEVICE_ID = "dev-maint-01"


class FakeWsServer:
    """伪 WebSocketServer：在线集合与下发帧记录（不占端口）。"""

    def __init__(self, online=True):
        self.online = online
        self.sent = []

    async def get_online_device_ids(self):
        return {DEVICE_ID} if self.online else set()

    async def send_to_device(self, device_id, message):
        self.sent.append((device_id, json.loads(message)))
        return self.online


@pytest.fixture
def env(monkeypatch, tmp_path):
    eng = create_engine(
        f"sqlite:///{tmp_path / 'maint.db'}", connect_args={"check_same_thread": False}
    )
    models.Device.__table__.create(eng, checkfirst=True)
    sm = sessionmaker(bind=eng, expire_on_commit=False)
    with sm() as s:
        s.add(
            models.Device(
                user_id=USER_ID,
                device_id=DEVICE_ID,
                device_name="小泡泡",
                is_default=True,
                model="moe",
                firmware_version="1.0.0",
            )
        )
        s.commit()
    monkeypatch.setattr(db_mod, "get_session", lambda: sm())
    monkeypatch.setattr(fwd, "push_to_bound_users", lambda *a, **k: asyncio.sleep(0, result=1))
    fwd._pending.clear()
    fwd._upgrade_status.clear()
    yield sm, eng
    eng.dispose()


def make_client(ws):
    handler = DeviceMaintenanceHandler(config={"bin_dir": "data/bin"}, websocket_server=ws)
    handler._current_user_id = lambda request: USER_ID
    app = web.Application()
    app.router.add_get("/xiaozhi/device/firmware", handler.handle_firmware)
    app.router.add_post("/xiaozhi/device/upgrade", handler.handle_upgrade)
    app.router.add_post("/xiaozhi/device/factory-reset", handler.handle_factory_reset)
    return TestClient(TestServer(app))


async def test_AC45_firmware_current_and_ownership(env):
    ws = FakeWsServer()
    async with make_client(ws) as c:
        r = await c.get("/xiaozhi/device/firmware", params={"device_id": DEVICE_ID})
        body = await r.json()
        assert r.status == 200 and body["ok"] is True
        assert body["data"]["current_version"] == "1.0.0"
        assert isinstance(body["data"]["has_update"], bool)
        r2 = await c.get("/xiaozhi/device/firmware", params={"device_id": "other"})
        body2 = await r2.json()
        assert r2.status == 404 and body2["code"] == "DEVICE_NOT_FOUND"


async def test_AC52_upgrade_accepted_sends_one_frame(env):
    ws = FakeWsServer()
    async with make_client(ws) as c:
        task = asyncio.create_task(
            c.post("/xiaozhi/device/upgrade", json={"device_id": DEVICE_ID})
        )
        await asyncio.sleep(0.05)
        assert len(ws.sent) == 1
        assert ws.sent[0][1] == {"type": "ota_trigger", "payload": {}}
        await fwd.handle_uplink(DEVICE_ID, "ota_trigger_result", {"status": "accepted"})
        r = await task
        body = await r.json()
        assert body["ok"] is True and body["data"] == {"status": "triggered"}
        assert fwd.get_upgrade_status(DEVICE_ID) == "triggered"


async def test_AC53_upgrade_offline_zero_frames(env):
    ws = FakeWsServer(online=False)
    async with make_client(ws) as c:
        r = await c.post("/xiaozhi/device/upgrade", json={"device_id": DEVICE_ID})
        body = await r.json()
        assert body["ok"] is False and body["code"] == "DEVICE_OFFLINE"
        assert ws.sent == []


async def test_AC53_upgrade_timeout(env, monkeypatch):
    monkeypatch.setattr(dmh, "COMMAND_TIMEOUT", 0.05)
    ws = FakeWsServer()
    async with make_client(ws) as c:
        r = await c.post("/xiaozhi/device/upgrade", json={"device_id": DEVICE_ID})
        body = await r.json()
        assert body["code"] == "DEVICE_NO_RESPONSE"
        assert fwd._pending.get(DEVICE_ID) is None


async def test_AC55_factory_reset_issued(env):
    ws = FakeWsServer()
    async with make_client(ws) as c:
        task = asyncio.create_task(
            c.post("/xiaozhi/device/factory-reset", json={"device_id": DEVICE_ID})
        )
        await asyncio.sleep(0.05)
        assert ws.sent[0][1] == {"type": "factory_reset", "payload": {}}
        await fwd.handle_uplink(DEVICE_ID, "factory_reset_result", {"status": "accepted"})
        body = await (await task).json()
        assert body["ok"] is True and body["data"] == {"status": "issued"}


async def test_AC_S4_progress_push_and_status(env):
    await fwd.handle_uplink(
        DEVICE_ID, "ota_progress", {"stage": "downloading", "progress": 40}
    )
    assert fwd.get_upgrade_status(DEVICE_ID) == "downloading"
    await fwd.handle_uplink(DEVICE_ID, "ota_result", {"status": "success"})
    assert fwd.get_upgrade_status(DEVICE_ID) == "success"


async def test_AC_S4_ota_post_syncs_model_version(env):
    handler = ota_mod.OTAHandler(
        config={"server": {"auth_key": "test-only-key"}, "firmware_cache_ttl": 30}
    )
    handler._sync_device_firmware(DEVICE_ID, "moe", "1.2.3")
    sm, _ = env
    with sm() as s:
        row = (
            s.query(models.Device)
            .filter(models.Device.device_id == DEVICE_ID)
            .first()
        )
        assert row.model == "moe" and row.firmware_version == "1.2.3"
