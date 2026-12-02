# -*- coding: utf-8 -*-
"""设备上行「固定信封」报文兼容单测（specs/xiaozhi-service REQ-48 / AC-48）。

背景：设备侧（xiaozhi-esp32-embedded2）上行报文格式重新规划为固定信封
`{"session_id", "type", "payload"}`（specs/transport REQ-8），业务字段收进 payload：
    {"session_id": "xxx", "type": "listen", "payload": {"state": "start", "mode": "auto"}}
服务端在消息入口 `TextMessageProcessor.process_message` 对含 payload 的报文做**拍平合并**，
使既有按平铺字段取值的 handler（listen / hello / mcp …）零改动即兼容；
旧平铺格式（无 payload 键）与异常路径（非 JSON、纯数字、未知 type）行为完全不变。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_text_message_processor.py -v
"""
import json
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

from core.handle.textMessageHandlerRegistry import TextMessageHandlerRegistry
from core.handle.textMessageProcessor import TextMessageProcessor


class _CapturingHandler:
    """替身 handler：只记录收到的 msg_json（鸭子类型，满足 handle(conn, msg_json) 即可）。"""

    def __init__(self):
        self.received = None

    async def handle(self, conn, msg_json):
        self.received = msg_json


def _make_conn():
    return SimpleNamespace(
        logger=MagicMock(),
        websocket=MagicMock(send=AsyncMock()),
    )


async def _process(message: str, message_type: str):
    """把 message 交给消息入口处理，返回 (handler 收到的 msg_json, conn)。"""
    handler = _CapturingHandler()
    registry = TextMessageHandlerRegistry()
    registry._handlers[message_type] = handler  # 用替身覆盖该类型的默认 handler
    conn = _make_conn()
    await TextMessageProcessor(registry).process_message(conn, message)
    return handler.received, conn


# --- AC-48 ① 新信封格式：payload 拍平进顶层，既有 handler 取值命中 -------------


async def test_new_envelope_listen_is_flattened():
    message = json.dumps(
        {
            "session_id": "sid-1",
            "type": "listen",
            "payload": {"state": "start", "mode": "auto"},
        }
    )
    received, _ = await _process(message, "listen")

    assert received is not None, "listen handler 未被分发"
    # 拍平生效：payload 的业务字段出现在顶层（既有 handler 按平铺字段读取）
    assert received["state"] == "start"
    assert received["mode"] == "auto"
    # 信封字段（type / session_id）保留在顶层
    assert received["type"] == "listen"
    assert received["session_id"] == "sid-1"


async def test_new_envelope_hello_is_flattened():
    message = json.dumps(
        {
            "session_id": "",
            "type": "hello",
            "payload": {
                "version": 1,
                "features": {"mcp": True},
                "transport": "websocket",
                "audio_params": {"format": "opus", "sample_rate": 16000},
            },
        }
    )
    received, _ = await _process(message, "hello")

    assert received is not None, "hello handler 未被分发"
    assert received["version"] == 1
    assert received["features"] == {"mcp": True}
    assert received["transport"] == "websocket"
    assert received["audio_params"]["sample_rate"] == 16000
    assert received["session_id"] == ""  # 未协商时为空串，保留


async def test_new_envelope_mcp_is_flattened():
    message = json.dumps(
        {"session_id": "sid-2", "type": "mcp", "payload": {"tools": []}}
    )
    received, _ = await _process(message, "mcp")

    assert received is not None, "mcp handler 未被分发"
    assert received["tools"] == []


# --- AC-48 ② 旧平铺格式：行为完全不变（无 payload 键）------------------------


async def test_legacy_flat_message_unchanged():
    payload = {"type": "listen", "state": "stop", "session_id": "sid-3"}
    received, _ = await _process(json.dumps(payload), "listen")

    assert received == payload, "旧平铺格式必须原样透传，不得被改写"


async def test_legacy_flat_message_without_session_id_unchanged():
    payload = {"type": "listen", "state": "detect", "text": "你好小智"}
    received, _ = await _process(json.dumps(payload, ensure_ascii=False), "listen")

    assert received == payload


# --- AC-48 ③ 异常 / 旁路路径不变 -------------------------------------------


async def test_non_dict_json_is_echoed():
    _, conn = await _process("42", "listen")
    conn.websocket.send.assert_awaited_once_with("42")  # 纯数字：原样回显


async def test_invalid_json_is_echoed():
    _, conn = await _process("not-a-json", "listen")
    conn.websocket.send.assert_awaited_once_with("not-a-json")


async def test_unknown_type_is_not_dispatched():
    received, conn = await _process(json.dumps({"type": "totally_unknown"}), "listen")

    assert received is None, "未知 type 不得分发到 listen handler"
    conn.websocket.send.assert_not_awaited()
