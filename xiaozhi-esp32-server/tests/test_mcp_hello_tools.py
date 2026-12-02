# -*- coding: utf-8 -*-
"""设备上行 hello 携带 MCP 工具清单 + 服务端按设备缓存（specs/mcp AC-15 / AC-16 / AC-18）。

覆盖：
  ① hello 携带 mcp_tools（非空）⇒ 更新设备缓存 + conn.mcp_client ready + **未发送** initialize；
  ② 同一设备再次携带不同清单 ⇒ 缓存覆写（旧工具不残留）；
  ③ 同一设备第二次连接不带 mcp_tools ⇒ 命中缓存 adopt + **未发送** initialize；
  ④ 全新设备不带 mcp_tools ⇒ 发送 initialize（既有索取路径，未升级设备不回归）；
  ⑤ device-id 头缺失 ⇒ 缓存 key 回落 session_id（不断链、不串设备）；
  ⑥ 字段存在性协商：mcp_tools 为空 list / 非 list / 缺失均走回退；
  ⑦ normalize_reported_tools 纯函数口径（sanitize 映射 / inputSchema 归一化）与
     MCPClient.add_tool 一致。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_mcp_hello_tools.py -v
"""

import asyncio
from types import SimpleNamespace
from unittest.mock import MagicMock

import pytest

from core.handle.helloHandle import handleHelloMessage
from core.providers.tools.device_mcp import DeviceMcpToolCache, MCPClient
from core.providers.tools.device_mcp.mcp_tool_cache import normalize_reported_tools

TOOLS_A = [
    {
        "name": "device.set_volume",
        "description": "设置设备扬声器音量(0-100)，越界自动夹紧，重启后保留",
        "inputSchema": {
            "type": "object",
            "properties": {"volume": {"type": "integer", "minimum": 0, "maximum": 100}},
            "required": ["volume"],
        },
    },
    {"name": "self.screen.set_theme", "description": "切换时钟主题", "inputSchema": {}},
]
TOOLS_B = [{"name": "self.alarm.add", "description": "添加闹钟"}]


class _RecordingWebSocket:
    """替身 WebSocket：只记录发送过的文本（断言是否索取 initialize）。"""

    def __init__(self):
        self.sent = []

    async def send(self, message):
        self.sent.append(message)


def _make_conn(device_id="dev-A", session_id="sess-A"):
    return SimpleNamespace(
        logger=MagicMock(),
        websocket=_RecordingWebSocket(),
        welcome_msg={
            "type": "hello",
            "version": 1,
            "transport": "websocket",
            "audio_params": {
                "format": "opus",
                "sample_rate": 16000,
                "channels": 1,
                "frame_duration": 60,
            },
        },
        # 回退路径（initialize）会读 server.auth_key 与 vision url，替身须提供
        config={
            "server": {
                "auth_key": "test-key",
                "vision_explain": "http://127.0.0.1:8003/mcp/vision/explain",
                "http_port": 8003,
            }
        },
        device_id=device_id,
        session_id=session_id,
        # 回退路径（initialize）经 AuthToken 读 device-id 头
        headers={"device-id": device_id} if device_id else {},
        features=None,
        mcp_client=None,
        func_handler=None,
    )


def _hello_msg(mcp_tools=None, with_mcp_feature=True):
    msg = {
        "version": 1,
        "transport": "websocket",
        "audio_params": {
            "format": "opus",
            "sample_rate": 16000,
            "channels": 1,
            "frame_duration": 60,
        },
    }
    if with_mcp_feature:
        msg["features"] = {"mcp": True}
    if mcp_tools is not None:
        msg["mcp_tools"] = mcp_tools
    return msg


def _sent_initialize(conn):
    return any(
        '"method": "initialize"' in m or '"method":"initialize"' in m
        for m in conn.websocket.sent
    )


async def _drain_tasks():
    """让出事件循环，驱动 handleHelloMessage 内经 create_task 调度的 initialize 发送完成。"""
    for _ in range(20):
        await asyncio.sleep(0)


@pytest.fixture(autouse=True)
def _clean_cache():
    # 每个用例独立缓存态（进程内单例，测试间必须隔离）。
    DeviceMcpToolCache.instance().clear()
    yield
    DeviceMcpToolCache.instance().clear()


# ① AC-15①：hello 携带 mcp_tools ⇒ 缓存 + ready，且不发送 initialize。
async def test_hello_reported_tools_adopted_without_initialize():
    conn = _make_conn(device_id="dev-A")
    await handleHelloMessage(conn, _hello_msg(mcp_tools=TOOLS_A))

    cached = DeviceMcpToolCache.instance().get("dev-A")
    assert cached is not None
    assert set(cached["tools"].keys()) == {"device_set_volume", "self_screen_set_theme"}
    assert conn.mcp_client is not None
    assert await conn.mcp_client.is_ready() is True
    assert len(conn.mcp_client.get_available_tools()) == 2
    assert not _sent_initialize(conn)
    # 欢迎语（服务端 hello 响应）仍正常下发
    assert len(conn.websocket.sent) == 1


# ② AC-15②：再次上报不同清单 ⇒ 覆写（旧工具不残留）。
async def test_hello_reported_tools_overwrite_cache():
    conn = _make_conn(device_id="dev-A")
    await handleHelloMessage(conn, _hello_msg(mcp_tools=TOOLS_A))
    await handleHelloMessage(conn, _hello_msg(mcp_tools=TOOLS_B))

    cached = DeviceMcpToolCache.instance().get("dev-A")
    assert set(cached["tools"].keys()) == {"self_alarm_add"}
    assert "device_set_volume" not in cached["tools"]


# ③ AC-16①：同一设备第二次连接不带清单 ⇒ 命中缓存 adopt，不发送 initialize。
async def test_second_connection_uses_cache_without_initialize():
    first = _make_conn(device_id="dev-A", session_id="sess-1")
    await handleHelloMessage(first, _hello_msg(mcp_tools=TOOLS_A))

    second = _make_conn(device_id="dev-A", session_id="sess-2")
    await handleHelloMessage(second, _hello_msg())  # 不带 mcp_tools

    assert second.mcp_client is not None
    assert await second.mcp_client.is_ready() is True
    assert len(second.mcp_client.get_available_tools()) == 2
    assert not _sent_initialize(second)


# ④ AC-16②：全新设备不带清单 ⇒ 既有 initialize 索取路径（零回归）。
async def test_new_device_without_tools_falls_back_to_initialize():
    conn = _make_conn(device_id="dev-NEW")
    await handleHelloMessage(conn, _hello_msg())

    await _drain_tasks()
    assert conn.mcp_client is not None
    assert await conn.mcp_client.is_ready() is False
    assert _sent_initialize(conn)


# ⑤ AC-16③：device-id 缺失 ⇒ key 回落 session_id。
async def test_missing_device_id_falls_back_to_session_id():
    conn = _make_conn(device_id=None, session_id="sess-X")
    await handleHelloMessage(conn, _hello_msg(mcp_tools=TOOLS_A))

    cached = DeviceMcpToolCache.instance().get("sess-X")
    assert cached is not None
    assert set(cached["tools"].keys()) == {"device_set_volume", "self_screen_set_theme"}


# ⑥ AC-17①：字段存在性协商 —— 空 list / 非 list / 缺失均走回退。
@pytest.mark.parametrize("bad", [[], "not-a-list", None, 42])
async def test_invalid_mcp_tools_field_falls_back(bad):
    conn = _make_conn(device_id="dev-BAD")
    await handleHelloMessage(conn, _hello_msg(mcp_tools=bad))
    await _drain_tasks()
    assert conn.mcp_client is not None
    assert await conn.mcp_client.is_ready() is False
    assert _sent_initialize(conn)


# ⑦ AC-18③：normalize_reported_tools 口径（sanitize 映射 + inputSchema 归一化）
# 与 MCPClient.add_tool 一致（hello 上报路径 vs tools/list 路径同源，REQ-13）。
async def test_normalize_reported_tools_matches_add_tool():
    tools, name_mapping = normalize_reported_tools(TOOLS_A)

    # sanitize 名称映射
    assert name_mapping == {
        "device_set_volume": "device.set_volume",
        "self_screen_set_theme": "self.screen.set_theme",
    }
    # inputSchema 归一化：缺 properties/required 补空集合
    assert tools["self_screen_set_theme"]["inputSchema"] == {
        "type": "object",
        "properties": {},
        "required": [],
    }
    # 完整 schema 原样保留
    assert (
        tools["device_set_volume"]["inputSchema"]["properties"]["volume"]["maximum"]
        == 100
    )

    # 与逐条 add_tool 路径比对：工具集合与映射完全一致
    client = MCPClient()
    for tool_data in TOOLS_A:
        await client.add_tool(tool_data)
    assert set(client.tools.keys()) == set(tools.keys())
    assert client.name_mapping == name_mapping


# ⑧ 非法元素（非 dict / 缺 name）被安全跳过，不影响其余工具。
async def test_normalize_reported_tools_skips_invalid_entries():
    tools, _ = normalize_reported_tools(
        [TOOLS_B[0], "junk", {"description": "no-name"}, None]
    )
    assert set(tools.keys()) == {"self_alarm_add"}
