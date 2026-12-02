# -*- coding: utf-8 -*-
"""服务端程序化获取设备扬声器音量（specs/specs/sound-volume AC-8 / IP-2 / IT-2）。

覆盖（IT-2 五条断言，测试名带 AC-8 号）：
  ① 下发帧捕获：经既有 call_mcp_tool 下发 "mcp" 帧 JSON-RPC tools/call
    （device.get_volume，arguments 空对象），回放正常回执 content[0].text="80"
    ⇒ 返回整数 80；
  ② 回执 isError:true ⇒ 抛明确异常（RuntimeError），无返回值；
  ③ 回执超时（等待超时路径触发）⇒ TimeoutError、不返回缓存值；
  ④ content[0].text 缺失或非 0–100 整数（"abc" / "-1" / "150" / 空 / 缺 text 键）
    ⇒ 解析失败异常，不返回半成品数值；
  ⑤ 服务端零留存：无缓存写入（二次获取实时回传新值）、无数据库表调用
    （get_session 计数 0）、无文件写入（open 计数 0）、无残留 Future。

装配同构：真实 MCPClient + 真实 call_mcp_tool + 真实 handle_mcp_message
（生产接收路径回放设备回执）；桩仅 conn/websocket（设备远端替身），
不为测试另造请求-响应或直连回调；断言指向帧结构/返回整数/异常类型/留存计数，
不以日志当通过判据。

运行：
    cd xiaozhi-esp32-server
    pytest tests/test_device_volume_fetch.py -v
"""

import asyncio
import builtins
import json
from types import SimpleNamespace
from unittest.mock import MagicMock

import pytest

from core.providers.tools.device_mcp import MCPClient
from core.providers.tools.device_mcp.mcp_handler import handle_mcp_message
from core.providers.tools.device_mcp.volume_fetch import fetch_device_volume

VOLUME_TOOL = {
    "name": "device.get_volume",
    "description": "获取设备扬声器当前音量（0-100）",
    "inputSchema": {"type": "object", "properties": {}, "required": []},
}


class _ReplayingWebSocket:
    """桩 WebSocket：捕获服务端下发帧，并经真实 handle_mcp_message 回放设备回执。

    receipt 为设备端 JSON-RPC result 载荷（与 components/framework/mcp
    mcp_server.cc ReplyResult 形态一致）；None 表示设备不应答（超时场景）。
    """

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


async def _make_client():
    client = MCPClient()
    await client.add_tool(VOLUME_TOOL)
    await client.set_ready(True)
    return client


def _make_conn(client, receipt):
    conn = SimpleNamespace(features={"mcp": True}, device_id="dev-vol")
    conn.websocket = _ReplayingWebSocket(conn, client, receipt)
    return conn


def _sent_tools_call_frames(conn):
    frames = []
    for message in conn.websocket.sent:
        msg = json.loads(message)
        if msg.get("type") == "mcp" and msg["payload"].get("method") == "tools/call":
            frames.append(msg)
    return frames


def _ok_receipt(text):
    return {"content": [{"type": "text", "text": text}], "isError": False}


class TestDeviceVolumeFetchIT:
    # ① AC-8 正常链路（IT-2 断言①）：下发帧为既有 "mcp" 帧 tools/call，
    #    正常回执 content[0].text="80" ⇒ 返回整数 80。
    async def test_ac8_normal_receipt_parses_to_int(self):
        client = await _make_client()
        conn = _make_conn(client, _ok_receipt("80"))

        value = await fetch_device_volume(conn, client)

        assert value == 80
        assert isinstance(value, int) and not isinstance(value, bool)

        # 下发帧捕获断言：复用既有 "mcp" 帧形态，tools/call device.get_volume 空参
        frames = _sent_tools_call_frames(conn)
        assert len(frames) == 1
        payload = frames[0]["payload"]
        assert frames[0]["type"] == "mcp"
        assert payload["jsonrpc"] == "2.0"
        assert payload["params"] == {"name": "device.get_volume", "arguments": {}}

    # ② AC-8①（IT-2 断言②）：回执 isError:true ⇒ 明确异常，无返回值。
    async def test_ac8_exc2_error_receipt_raises(self):
        client = await _make_client()
        conn = _make_conn(
            client,
            {"content": [{"type": "text", "text": "codec 未就绪"}], "isError": True},
        )

        with pytest.raises(RuntimeError, match="工具调用错误"):
            await fetch_device_volume(conn, client)

    # ③ AC-8①（IT-2 断言③）：回执超时（等待超时路径触发）⇒ TimeoutError、
    #    不返回缓存值；Future 清理无残留。
    async def test_ac8_exc1_timeout_raises_timeout_error(self):
        client = await _make_client()
        conn = _make_conn(client, None)  # 设备不应答

        with pytest.raises(TimeoutError):
            await fetch_device_volume(conn, client, timeout=0.05)

        # 下发确实发生（超时不是没发），且无残留等待
        assert len(_sent_tools_call_frames(conn)) == 1
        assert client.call_results == {}

    # ④ AC-8②（IT-2 断言④）：文本缺失 / 非 0–100 整数 ⇒ 解析失败异常，
    #    不返回半成品数值。
    @pytest.mark.parametrize("bad_text", ["abc", "-1", "150", ""])
    async def test_ac8_exc2_unparseable_text_raises(self, bad_text):
        client = await _make_client()
        conn = _make_conn(client, _ok_receipt(bad_text))

        with pytest.raises(ValueError, match="音量回执"):
            await fetch_device_volume(conn, client)

    # ④ AC-8②（IT-2 断言④ 补充）：content[0].text 缺失（content 空数组 /
    #    元素缺 text 键）⇒ 解析失败异常。
    @pytest.mark.parametrize(
        "receipt",
        [
            {"content": [], "isError": False},
            {"content": [{"type": "text"}], "isError": False},
        ],
    )
    async def test_ac8_exc2_missing_text_raises(self, receipt):
        client = await _make_client()
        conn = _make_conn(client, receipt)

        with pytest.raises(ValueError, match="音量回执"):
            await fetch_device_volume(conn, client)

    # ⑤ AC-8③（IT-2 断言⑤）：服务端零留存 —— 无缓存（二次获取实时回传新值）、
    #    无数据库表调用（get_session 计数 0）、无文件写入（open 计数 0）、
    #    无残留 Future。
    async def test_ac8_exc3_zero_retention(self, monkeypatch):
        db_counter = MagicMock()
        monkeypatch.setattr(
            "core.providers.tools.device_mcp.mcp_handler.get_session", db_counter
        )

        real_open = builtins.open
        opened = []

        def counting_open(*args, **kwargs):
            opened.append(args[0] if args else None)
            return real_open(*args, **kwargs)

        monkeypatch.setattr(builtins, "open", counting_open)

        client = await _make_client()
        conn = _make_conn(client, _ok_receipt("80"))
        assert await fetch_device_volume(conn, client) == 80

        # 设备真值变化后二次获取：必须实时回传新值，不得命中缓存
        conn.websocket.receipt = _ok_receipt("30")
        assert await fetch_device_volume(conn, client) == 30

        assert db_counter.call_count == 0
        assert opened == []
        assert client.call_results == {}
        # 让出事件循环，确认无挂起的等待任务残留
        for _ in range(5):
            await asyncio.sleep(0)
        assert client.call_results == {}
