# -*- coding: utf-8 -*-
"""WebSocket 心跳保活语义单测。

对应 specs/websocket-persistent-connection 的 REQ-10 / REQ-11（AC-10 / AC-11）：
心跳只用于"保住常驻连接不被超时关闭"，不得被计为"用户语音活动"，
因此不得压制"无语音自动结束对话"。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_websocket_keepalive.py -v
"""
import time
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import core.handle.receiveAudioHandle as receive_audio
from core.connection import ConnectionHandler
from core.handle.receiveAudioHandle import no_voice_byebye_check
from core.handle.textHandler.pingMessageHandler import PingMessageHandler


def _make_conn(enable_ping=True, no_voice_seconds=30, last_activity_ms=None):
    """构造 ConnectionHandler 的轻量替身（只含心跳/超时相关字段）。"""
    now = time.time() * 1000
    return SimpleNamespace(
        config={
            "enable_websocket_ping": enable_ping,
            "no_voice_byebye_time": no_voice_seconds,
        },
        logger=MagicMock(),
        websocket=MagicMock(send=AsyncMock()),
        last_activity_time=now if last_activity_ms is None else last_activity_ms,
        last_keepalive_time=0.0,
        pending_byebye=False,
        idle_byebye_done=False,
        no_voice_byebye_time=no_voice_seconds,
        client_abort=True,
    )


def _sent_text(conn):
    return conn.websocket.send.await_args.args[0]


# --- AC-10 (1) 心跳回 pong，且只刷新保活字段 -------------------------------


async def test_ping_replies_pong_and_only_refreshes_keepalive_time():
    conn = _make_conn(last_activity_ms=1000.0)

    await PingMessageHandler().handle(conn, {"type": "ping"})

    conn.websocket.send.assert_awaited_once()
    assert '"type": "pong"' in _sent_text(conn)
    # 核心断言：心跳不得冒充用户语音活动
    assert conn.last_activity_time == 1000.0
    assert conn.last_keepalive_time > 1000.0


# --- AC-10 (2) 超时判定取语音活动与心跳的较新者 -----------------------------


def test_effective_activity_time_uses_keepalive_to_avoid_timeout():
    now = time.time() * 1000
    conn = SimpleNamespace(
        need_bind=False,
        first_activity_time=0.0,
        last_activity_time=now - 120_000,  # 已超过 timeout_seconds(90s)
        last_keepalive_time=now,  # 但心跳刚刷新
    )

    assert ConnectionHandler._effective_activity_time(conn) == now


def test_effective_activity_time_falls_back_to_last_activity():
    now = time.time() * 1000
    conn = SimpleNamespace(
        need_bind=False,
        first_activity_time=0.0,
        last_activity_time=now,
        last_keepalive_time=0.0,  # 从未心跳
    )

    assert ConnectionHandler._effective_activity_time(conn) == now


def test_effective_activity_time_ignores_keepalive_when_need_bind():
    now = time.time() * 1000
    conn = SimpleNamespace(
        need_bind=True,
        first_activity_time=5000.0,
        last_activity_time=now,
        last_keepalive_time=now + 60_000,
    )

    # 绑定流程保持原语义：只看 first_activity_time
    assert ConnectionHandler._effective_activity_time(conn) == 5000.0


# --- AC-10 (3) 心跳不压制"无语音自动结束对话" -------------------------------


async def test_no_voice_byebye_still_triggered_with_fresh_keepalive(monkeypatch):
    """心跳不冒充语音活动：无语音超时仍触发 byebye（且不再关闭连接，REQ-12）。"""
    prompts = []

    async def fake_start_to_chat(conn, prompt):
        prompts.append(prompt)

    monkeypatch.setattr(receive_audio, "startToChat", fake_start_to_chat)

    now = time.time() * 1000
    conn = _make_conn()
    conn.last_activity_time = now - 60_000  # 60s 无语音 > no_voice_byebye_time(30s)
    conn.last_keepalive_time = now  # 心跳刚刷新过
    conn.config["end_prompt"] = {"enable": True, "prompt": "结束语"}

    async def _trigger_byebye():
        await ConnectionHandler.trigger_byebye(conn)

    conn.trigger_byebye = _trigger_byebye

    await no_voice_byebye_check(conn, have_voice=False)

    # 走的是 byebye 动作（告别语），不是"关闭连接"
    assert conn.pending_byebye is True
    assert conn.client_abort is False
    assert prompts  # 仍会发结束语（byebye 语）


# --- AC-10 (4) / AC-11 开关语义 --------------------------------------------


async def test_ping_ignored_when_explicitly_disabled():
    conn = _make_conn(enable_ping=False, last_activity_ms=1000.0)

    await PingMessageHandler().handle(conn, {"type": "ping"})

    conn.websocket.send.assert_not_awaited()
    assert conn.last_activity_time == 1000.0
    assert conn.last_keepalive_time == 0.0


async def test_ping_enabled_by_default_when_config_key_missing():
    conn = _make_conn(last_activity_ms=1000.0)
    conn.config = {}  # 配置中无该键 → 缺省开启（AC-11）

    await PingMessageHandler().handle(conn, {"type": "ping"})

    conn.websocket.send.assert_awaited_once()
    assert conn.last_keepalive_time > 1000.0
