# -*- coding: utf-8 -*-
"""设备时区设置端点单测（20261114_device-timezone · T55）。

覆盖：
- AC-32 全断言 + IT-15 ②段（IP-9）：POST /xiaozhi/timezone 落库值 == 入参 → 在线设备恰 1 次
  self.device.set_timezone 转发 → 越界 BAD_REQUEST 零落库零下发 → NO_DEVICE →
  UNAUTHORIZED（HTTP 401）→ 设备上线补发恰 1 次 → 离线设备仅落库。
- T51/T52 纯函数：timezone_offset 校验与下发帧构造（含边界值）。

跑法（工程根目录）：pytest tests/test_timezone_handler.py -v
夹具：复用 tests/conftest.py 临时文件 SQLite 引擎（真实 ORM 建表，含 timezone_offset 列）；
      本文件模块级补打桩 timezone_handler 命名空间引用（get_session / decode_token /
      DeviceService），conftest 零改动。
"""
import asyncio
import json

import pytest

import core.api.timezone_handler as tz_mod
from core.api.timezone_handler import TimezoneHandler, sync_device_timezone_on_ready
from core.user.models import Device
from plugins_func.functions.set_device_timezone import (
    DEVICE_SET_TIMEZONE_ACTION,
    build_set_timezone_frame,
    is_valid_timezone_offset,
)

# ---------------------------------------------------------------------------
# 工具：假 aiohttp Request / WebSocket 连接 / WS Server（沿 test_alarm.py 范式）
# ---------------------------------------------------------------------------


class FakeRequest:
    _MISSING = object()

    def __init__(self, token="tok", body=_MISSING):
        self._token = token
        self._body = body

    @property
    def headers(self):
        token = self._token

        class H:
            def get(self, key, default=None):
                if key == "Authorization":
                    return "Bearer " + token if token else ""
                return default

        return H()

    async def json(self):
        if self._body is FakeRequest._MISSING:
            return {}
        if self._body is None:
            raise ValueError("bad json")
        return self._body


class FakeWebSocket:
    def __init__(self):
        self.frames = []

    async def send(self, text):
        self.frames.append(text)


class FakeConn:
    """在线设备连接桩：websocket.send 捕获下发帧（值层断言用）。"""

    def __init__(self, device_id):
        self.device_id = device_id
        self.websocket = FakeWebSocket()
        self.loop = asyncio.get_event_loop()


class FakeWsServer:
    def __init__(self, connections):
        self._connections = connections


def make_handler(ws_server=None, config=None):
    cfg = config if config is not None else {"server": {}}
    return TimezoneHandler(cfg, websocket_server=ws_server)


def parse_resp(resp):
    return json.loads(resp.text), resp.status


def add_device(session_factory, device_id, offset=None, is_default=True, user_id=1):
    """插入固定主键段设备行（专用段，绝不随机/雪花当断言基准）。"""
    sm = session_factory()
    try:
        device = Device(
            user_id=user_id,
            device_id=device_id,
            device_name="测试设备",
            is_default=is_default,
        )
        if offset is not None:
            device.timezone_offset = offset
        sm.add(device)
        sm.commit()
        return device.id
    finally:
        sm.close()


def get_offset(session_factory, device_id):
    sm = session_factory()
    try:
        device = sm.query(Device).filter_by(device_id=device_id).first()
        return None if device is None else device.timezone_offset
    finally:
        sm.close()


@pytest.fixture(autouse=True)
def tz_namespace_patches(session_factory, monkeypatch):
    """timezone_handler 模块命名空间引用打桩（conftest 全局桩之外的模块内导入名）。

    - get_session → 临时文件 SQLite（生产同型原生库方言，非 H2 类替身）
    - decode_token → 固定用户（UNAUTHORIZED 用例走空 token 路径，不经 decode）
    - DeviceService → 假实现返回一台默认设备（ NO_DEVICE 用例在测内覆写为空台账）
    """
    sm = session_factory

    def fake_get_session():
        return sm()

    def fake_decode(token, config=None):
        return {"sub": "1"}

    monkeypatch.setattr(tz_mod, "get_session", fake_get_session)
    monkeypatch.setattr(tz_mod, "decode_token", fake_decode)

    from core.user import device as device_mod

    class FakeDeviceService:
        def __init__(self, devices=None):
            self._devices = devices if devices is not None else [
                {"device_id": "dev-tz-1", "device_name": "小泡泡", "is_default": True, "user_id": 1}
            ]

        def list_devices(self, user_id, fields):
            return {"success": True, "devices": list(self._devices)}

    monkeypatch.setattr(device_mod, "DeviceService", FakeDeviceService)
    monkeypatch.setattr(tz_mod, "DeviceService", FakeDeviceService)


# ---------------------------------------------------------------------------
# T51/T52 纯函数：校验与帧构造（AC-32 下发帧契约的值层守护）
# ---------------------------------------------------------------------------


def test_timezone_offset_validation_boundaries():
    """边界校验：±86400 合法、±86401 非法、0 合法、布尔/非整数非法。"""
    assert is_valid_timezone_offset(86400) is True
    assert is_valid_timezone_offset(-86400) is True
    assert is_valid_timezone_offset(0) is True
    assert is_valid_timezone_offset(480) is True
    assert is_valid_timezone_offset(86401) is False
    assert is_valid_timezone_offset(-86401) is False
    assert is_valid_timezone_offset(90000) is False
    assert is_valid_timezone_offset(None) is False
    assert is_valid_timezone_offset("480") is False
    assert is_valid_timezone_offset(480.5) is False
    assert is_valid_timezone_offset(True) is False  # bool 是 int 子类，显式排除


def test_set_timezone_frame_shape():
    """下发帧契约：xiaozhi 通道 + 动作名 self.device.set_timezone + timezone_offset 值（无 url）。"""
    frame = build_set_timezone_frame(480)
    assert frame == {"type": "xiaozhi", "action": DEVICE_SET_TIMEZONE_ACTION, "timezone_offset": 480}
    assert build_set_timezone_frame(-300)["timezone_offset"] == -300
    assert "url" not in build_set_timezone_frame(0)  # 非下载类动作，无 url 字段


# ---------------------------------------------------------------------------
# AC-32 主链（IT-15 ②段）
# ---------------------------------------------------------------------------


@pytest.mark.asyncio
async def test_ac32_save_persists_offset_and_returns_value(session_factory):
    """AC-32.1 落库值 == 入参（正/负/非默认三例）；响应 {success: true, timezone_offset}。"""
    add_device(session_factory, "dev-tz-1")
    handler = make_handler()

    for offset in (480, -300, 330):
        body, status = parse_resp(await handler.handle_save(FakeRequest(body={"timezone_offset": offset})))
        assert status == 200
        assert body == {"success": True, "timezone_offset": offset}
        assert get_offset(session_factory, "dev-tz-1") == offset  # 落库值 == 入参


@pytest.mark.asyncio
async def test_ac32_online_device_receives_single_forward(session_factory):
    """AC-32.2（IT-15②）在线默认设备恰 1 次 self.device.set_timezone 转发，帧含动作名与偏移值。"""
    add_device(session_factory, "dev-tz-1")
    conn = FakeConn("dev-tz-1")
    handler = make_handler(ws_server=FakeWsServer([conn]))

    body, status = parse_resp(await handler.handle_save(FakeRequest(body={"timezone_offset": -300})))
    assert status == 200
    assert body["success"] is True
    # 恰 1 次转发 + 帧值层断言（动作名与 timezone_offset）
    assert len(conn.websocket.frames) == 1
    frame = json.loads(conn.websocket.frames[0])
    assert frame["type"] == "xiaozhi"
    assert frame["action"] == DEVICE_SET_TIMEZONE_ACTION
    assert frame["timezone_offset"] == -300


@pytest.mark.asyncio
async def test_ac32_out_of_range_rejected_no_write_no_forward(session_factory):
    """AC-32.3（IT-15②）越界/非法 → BAD_REQUEST 且库值不变、零转发。"""
    add_device(session_factory, "dev-tz-1", offset=480)
    conn = FakeConn("dev-tz-1")
    handler = make_handler(ws_server=FakeWsServer([conn]))

    for bad in (90000, -90000, "480", None, True):
        body, status = parse_resp(await handler.handle_save(FakeRequest(body={"timezone_offset": bad})))
        assert status == 200
        assert body["success"] is False
        assert body["code"] == "BAD_REQUEST"
        assert get_offset(session_factory, "dev-tz-1") == 480  # 库值不变
        assert conn.websocket.frames == []  # 零转发


@pytest.mark.asyncio
async def test_ac32_no_device_returns_no_device(session_factory, monkeypatch):
    """AC-32.4（IT-15②）无绑定设备 → NO_DEVICE；有设备无默认 → NO_DEFAULT_DEVICE。"""
    # 空台账 → NO_DEVICE（覆写须在 handler 构造前——device_service 于 __init__ 绑定）
    class EmptyDeviceService:
        def list_devices(self, user_id, fields):
            return {"success": True, "devices": []}

    monkeypatch.setattr(tz_mod, "DeviceService", EmptyDeviceService)
    handler = make_handler()
    body, status = parse_resp(await handler.handle_save(FakeRequest(body={"timezone_offset": 480})))
    assert status == 200
    assert body["success"] is False
    assert body["code"] == "NO_DEVICE"

    # 有设备无默认 → NO_DEFAULT_DEVICE
    class NoDefaultService:
        def list_devices(self, user_id, fields):
            return {"success": True, "devices": [
                {"device_id": "dev-tz-2", "device_name": "非默认", "is_default": False, "user_id": 1}
            ]}

    monkeypatch.setattr(tz_mod, "DeviceService", NoDefaultService)
    handler = make_handler()
    body, _ = parse_resp(await handler.handle_save(FakeRequest(body={"timezone_offset": 480})))
    assert body["code"] == "NO_DEFAULT_DEVICE"


@pytest.mark.asyncio
async def test_ac32_unauthorized_returns_401():
    """AC-32.5 未携带/失效令牌 → UNAUTHORIZED（HTTP 401）。"""
    handler = make_handler()
    body, status = parse_resp(await handler.handle_save(FakeRequest(token="", body={"timezone_offset": 480})))
    assert status == 401
    assert body["success"] is False
    assert body["code"] == "UNAUTHORIZED"


@pytest.mark.asyncio
async def test_ac32_offline_device_persists_without_forward(session_factory):
    """AC-32.6（IT-15②）设备离线 → 仅落库、零转发（上线补发兜底）。"""
    add_device(session_factory, "dev-tz-1")
    handler = make_handler(ws_server=FakeWsServer([]))  # 空连接表 = 设备离线

    body, _ = parse_resp(await handler.handle_save(FakeRequest(body={"timezone_offset": 540})))
    assert body["success"] is True
    assert get_offset(session_factory, "dev-tz-1") == 540  # 已落库


@pytest.mark.asyncio
async def test_ac32_online_push_on_device_ready(session_factory):
    """AC-32.7（IT-15②）设备上线补发恰 1 次：sync_device_timezone_on_ready 读库值下发一帧。"""
    add_device(session_factory, "dev-tz-1", offset=-300)
    conn = FakeConn("dev-tz-1")

    sent = await sync_device_timezone_on_ready(conn)
    assert sent is True
    # 恰 1 次补发 + 帧值 == 库存储值
    assert len(conn.websocket.frames) == 1
    frame = json.loads(conn.websocket.frames[0])
    assert frame["action"] == DEVICE_SET_TIMEZONE_ACTION
    assert frame["timezone_offset"] == -300

    # 二次调用（模拟重复就绪不发生：钩子每连接恰一次；直调重入仍只发一帧/次）
    sent2 = await sync_device_timezone_on_ready(conn)
    assert sent2 is True
    assert len(conn.websocket.frames) == 2  # 每次调用恰一帧


@pytest.mark.asyncio
async def test_ac32_online_push_defaults_480_for_zero_column(session_factory):
    """AC-32.8（IT-15②）上线补发缺省口径：列值非空恒为迁移默认 480（NOT NULL DEFAULT 480）。"""
    add_device(session_factory, "dev-tz-1")  # 不显式赋值 → 列默认 480
    conn = FakeConn("dev-tz-1")
    await sync_device_timezone_on_ready(conn)
    frame = json.loads(conn.websocket.frames[0])
    assert frame["timezone_offset"] == 480


@pytest.mark.asyncio
async def test_ac32_online_push_unknown_device_skipped():
    """AC-32.9（IT-15②）未绑定设备上线 → 跳过补发（返回 False、零发送）。"""
    conn = FakeConn("dev-tz-unknown")
    sent = await sync_device_timezone_on_ready(conn)
    assert sent is False
    assert conn.websocket.frames == []
