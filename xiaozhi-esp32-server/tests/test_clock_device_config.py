# -*- coding: utf-8 -*-
"""表盘配置直调端点测试（20261126_clock-device-config）。

覆盖 GET /xiaozhi/clock/device-config（设备真源 / 离线镜像降级 / 老固件降级）
与 POST（写入成功 / 离线明确失败 / 参数校验 / 未授权）。

装配同构（沿 test_device_volume_fetch 范式）：真实 MCPClient + 真实
call_mcp_tool + 真实 handle_mcp_message 回放设备回执；handler 直调（不起真实
HTTP 服务），ws_server / 设备连接 / DeviceService / decode_token / get_session
为替身，镜像数据源经模块命名空间打桩（clock_mod.get_session）。

运行：
    cd xiaozhi-esp32-server
    pytest tests/test_clock_device_config.py -v
"""

import asyncio
import json
from types import SimpleNamespace
from unittest.mock import MagicMock

import pytest

from core.api import clock_handler as clock_mod
from core.providers.tools.device_mcp import MCPClient
from core.providers.tools.device_mcp.mcp_handler import handle_mcp_message

GET_TOOL = "self.clock.get_config"
SET_TOOL = "self.clock.set_config"


class _ReplayingWebSocket:
    """桩 WebSocket：捕获下发帧并回放设备 JSON-RPC result（None = 不应答）。"""

    def __init__(self, conn, mcp_client, receipt):
        self.sent = []
        self._conn = conn
        self._client = mcp_client
        self.receipt = receipt

    async def send(self, message):
        self.sent.append(message)
        if self.receipt is None:
            return
        payload = json.loads(message)
        receipt_frame = {
            "jsonrpc": "2.0",
            "id": payload["payload"]["id"],
            "result": self.receipt,
        }
        await handle_mcp_message(self._conn, self._client, receipt_frame)


async def _make_mcp_client(receipt):
    client = MCPClient()
    await client.set_ready(True)
    conn = SimpleNamespace(features={"mcp": True}, device_id="000000000003")
    conn.mcp_client = client   # 真实连接形态：_resolve_device_mcp 经 getattr(conn, "mcp_client") 取用
    conn.websocket = _ReplayingWebSocket(conn, client, receipt)
    client._test_conn = conn   # 供断言捕获下发帧
    return client


class _FakeDeviceService:
    """DeviceService 替身：仅提供 list_devices（返回固定设备清单）。"""

    def __init__(self, devices):
        self._devices = devices

    def list_devices(self, user_id, online_ids=None):
        return {"success": True, "devices": self._devices}


class _FakeWsServer:
    def __init__(self, connections):
        self._connections_lock = asyncio.Lock()
        self._connections = connections


class _FakeRequest:
    """aiohttp Request 最小替身：headers + async json() + match_info。"""

    def __init__(self, headers=None, body=None):
        self.headers = headers or {}
        self._body = body
        self.match_info = {}

    async def json(self):
        return self._body


def _ok_receipt(text):
    return {"content": [{"type": "text", "text": text}], "isError": False}


def _make_handler(monkeypatch, devices, connections, mirror_package=""):
    """构造 ClockHandler 并打桩：默认用户 1 + 设备清单 + 镜像数据源。"""
    # 打桩必须先于 handler 构造：ClockHandler.__init__ 里即实例化 DeviceService，
    # 后打桩的话 self.device_service 仍是连真实库的真实例。
    monkeypatch.setattr(clock_mod, "decode_token", lambda token, config: {"sub": "1"})
    monkeypatch.setattr(clock_mod, "DeviceService", lambda: _FakeDeviceService(devices))
    handler = clock_mod.ClockHandler({"server": {}}, None)
    handler.ws_server = _FakeWsServer(connections) if connections is not None else None
    # 镜像数据源打桩：is_default 默认设备行的 current_clock_package_id
    fake_row = SimpleNamespace(current_clock_package_id=mirror_package)
    fake_session = MagicMock()
    fake_session.query.return_value.filter.return_value.first.return_value = fake_row
    fake_ctx = MagicMock()
    fake_ctx.__enter__ = MagicMock(return_value=fake_session)
    fake_ctx.__exit__ = MagicMock(return_value=False)
    monkeypatch.setattr(clock_mod, "get_session", lambda: fake_ctx)
    return handler


def _default_devices():
    return [
        {"device_id": "000000000003", "is_default": True, "device_name": "qemu"},
        {"device_id": "3c0f02f96c27", "is_default": False, "device_name": "moe"},
    ]


# —— GET /xiaozhi/clock/device-config ——

class TestDeviceConfigGet:
    async def test_dc01_device_source_returns_truth(self, monkeypatch):
        """设备在线：直调 get_config 回执 ⇒ source=device，真源透传。"""
        client = await _make_mcp_client(
            _ok_receipt('{"package_id":"cat-minimal","use_24h":false}')
        )
        handler = _make_handler(
            monkeypatch, _default_devices(), [client._test_conn], mirror_package="stale"
        )
        resp = await handler.handle_device_config_get(
            _FakeRequest(headers={"Authorization": "Bearer t"})
        )
        body = json.loads(resp.text)
        assert body["success"] is True
        assert body["source"] == "device"
        assert body["device_online"] is True
        assert body["package_id"] == "cat-minimal"
        assert body["use_24h"] is False
        # 下发帧捕获：tools/call self.clock.get_config 空参
        frames = [
            json.loads(m)
            for m in client._test_conn.websocket.sent
            if json.loads(m).get("type") == "mcp"
        ]
        assert len(frames) == 1
        assert frames[0]["payload"]["params"]["name"] == GET_TOOL

    async def test_dc02_offline_degrades_to_mirror(self, monkeypatch):
        """设备离线：降级服务端镜像（package_id），use_24h 未知为 null。"""
        handler = _make_handler(
            monkeypatch, _default_devices(), [], mirror_package="cat-minimal"
        )
        resp = await handler.handle_device_config_get(
            _FakeRequest(headers={"Authorization": "Bearer t"})
        )
        body = json.loads(resp.text)
        assert body["success"] is True
        assert body["source"] == "mirror"
        assert body["device_online"] is False
        assert body["package_id"] == "cat-minimal"
        assert body["use_24h"] is None

    async def test_dc03_error_receipt_degrades_to_mirror(self, monkeypatch):
        """老固件无该工具（isError 回执）⇒ 降级镜像，不视为请求失败。"""
        client = await _make_mcp_client(
            {"content": [{"type": "text", "text": "Unknown tool"}], "isError": True}
        )
        handler = _make_handler(
            monkeypatch, _default_devices(), [client._test_conn], mirror_package="cat-week-7d"
        )
        resp = await handler.handle_device_config_get(
            _FakeRequest(headers={"Authorization": "Bearer t"})
        )
        body = json.loads(resp.text)
        assert body["source"] == "mirror"
        assert body["package_id"] == "cat-week-7d"
        assert body["use_24h"] is None

    async def test_dc04_unauthorized(self, monkeypatch):
        """无登录态 → 401 统一响应体。"""
        handler = _make_handler(monkeypatch, _default_devices(), [])
        resp = await handler.handle_device_config_get(_FakeRequest(headers={}))
        assert resp.status == 401


# —— POST /xiaozhi/clock/device-config ——

class TestDeviceConfigSet:
    async def test_dc05_set_use24h_ok(self, monkeypatch):
        """设备在线写入：下发 arguments {"use_24h":0}，回执确认透传。"""
        client = await _make_mcp_client(_ok_receipt('{"use_24h":false}'))
        handler = _make_handler(monkeypatch, _default_devices(), [client._test_conn])
        resp = await handler.handle_device_config_set(
            _FakeRequest(
                headers={"Authorization": "Bearer t"}, body={"use_24h": False}
            )
        )
        body = json.loads(resp.text)
        assert body["success"] is True
        assert body["use_24h"] is False
        frames = [
            json.loads(m)
            for m in client._test_conn.websocket.sent
            if json.loads(m).get("type") == "mcp"
        ]
        assert frames[0]["payload"]["params"]["name"] == SET_TOOL
        assert frames[0]["payload"]["params"]["arguments"] == {"use_24h": 0}

    async def test_dc06_set_offline_fails_explicitly(self, monkeypatch):
        """写操作不做镜像降级：设备离线必须明确失败（防「假写成功」）。"""
        handler = _make_handler(monkeypatch, _default_devices(), [])
        resp = await handler.handle_device_config_set(
            _FakeRequest(
                headers={"Authorization": "Bearer t"}, body={"use_24h": True}
            )
        )
        body = json.loads(resp.text)
        assert body["success"] is False
        assert body["code"] == "DEVICE_OFFLINE"

    async def test_dc07_set_bad_request(self, monkeypatch):
        """use_24h 非布尔 → 400 BAD_REQUEST，不下发任何帧。"""
        client = await _make_mcp_client(_ok_receipt('{"use_24h":true}'))
        handler = _make_handler(monkeypatch, _default_devices(), [client._test_conn])
        resp = await handler.handle_device_config_set(
            _FakeRequest(
                headers={"Authorization": "Bearer t"}, body={"use_24h": "true"}
            )
        )
        assert resp.status == 400
        assert client._test_conn.websocket.sent == []

    async def test_dc08_set_device_call_failed(self, monkeypatch):
        """设备回执 isError（老固件无工具）⇒ 写失败明确上报，移动端据此回滚。"""
        client = await _make_mcp_client(
            {"content": [{"type": "text", "text": "Unknown tool"}], "isError": True}
        )
        handler = _make_handler(monkeypatch, _default_devices(), [client._test_conn])
        resp = await handler.handle_device_config_set(
            _FakeRequest(
                headers={"Authorization": "Bearer t"}, body={"use_24h": True}
            )
        )
        body = json.loads(resp.text)
        assert body["success"] is False
        assert body["code"] == "DEVICE_CALL_FAILED"

    async def test_dc09_unauthorized(self, monkeypatch):
        """无登录态 → 401。"""
        handler = _make_handler(monkeypatch, _default_devices(), [])
        resp = await handler.handle_device_config_set(
            _FakeRequest(headers={}, body={"use_24h": True})
        )
        assert resp.status == 401
