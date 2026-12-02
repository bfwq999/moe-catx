# -*- coding: utf-8 -*-
"""handle_exit_intent 函数工具单元测试（见 specs/wake REQ-16~REQ-19）。"""
from unittest.mock import MagicMock

from core.utils.end_session import build_end_session_message
from plugins_func.functions.handle_exit_intent import handle_exit_intent
from plugins_func.register import Action


def test_build_end_session_message():
    assert build_end_session_message() == {"type": "listen", "state": "stop"}


def test_exit_intent_sends_listen_stop_and_returns_response():
    conn = MagicMock()
    resp = handle_exit_intent(conn, say_goodbye="再见啦~")

    conn._send_end_session_command.assert_called_once()
    # 回归防护：不再走"关闭连接"路径
    assert conn.pending_byebye is not True
    assert resp.action == Action.RESPONSE
    assert resp.response == "再见啦~"


def test_exit_intent_default_goodbye():
    conn = MagicMock()
    resp = handle_exit_intent(conn)
    conn._send_end_session_command.assert_called_once()
    assert resp.action == Action.RESPONSE
    assert "再见" in resp.response


def test_exit_intent_exception_returns_none_action():
    conn = MagicMock()
    conn._send_end_session_command.side_effect = Exception("boom")
    resp = handle_exit_intent(conn, say_goodbye="拜拜")
    assert resp.action == Action.NONE
    assert resp.response == ""
