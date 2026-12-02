# -*- coding: utf-8 -*-
"""byebye 动作与"永不中断"语义单测。

对应 specs/websocket-persistent-connection 的 REQ-12 / REQ-13（AC-12 / AC-13）：
1. 空闲超时执行的是 byebye 动作（说告别语 + 下发 listen stop），**不是关闭连接**；
2. 空闲计时由服务端承担，业务空闲（no_voice_byebye_time）与链路失活
   （link_idle_timeout_seconds）是两个解耦的阈值，且判定不依赖音频帧。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_byebye_no_disconnect.py -v
"""
import inspect
import time
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import core.handle.receiveAudioHandle as receive_audio
import core.handle.sendAudioHandle as send_audio
from core.connection import ConnectionHandler
from core.handle.receiveAudioHandle import no_voice_byebye_check

ROOT = Path(__file__).resolve().parents[1]
LEGACY_KEY = "close_connection_no_voice_time"


def _make_conn(config=None, last_activity_ms=None, **overrides):
    """构造 ConnectionHandler 的轻量替身（只含 byebye / 空闲判定相关字段）。"""
    now = time.time() * 1000
    conn = SimpleNamespace(
        config=config if config is not None else {},
        logger=MagicMock(),
        websocket=MagicMock(send=AsyncMock()),
        close=AsyncMock(),
        # 覆盖真实实现（真实实现依赖事件循环，此处只关心"是否被调用"）
        _send_end_session_command=MagicMock(),
        last_activity_time=now if last_activity_ms is None else last_activity_ms,
        last_keepalive_time=0.0,
        pending_byebye=False,
        idle_byebye_done=False,
        client_abort=True,
        client_is_speaking=False,
        calling=False,
        need_bind=False,
        no_voice_byebye_time=120,
    )
    for key, value in overrides.items():
        setattr(conn, key, value)

    # 绑定真实的 ConnectionHandler 方法（替身是 SimpleNamespace，无类方法查找）
    conn.trigger_byebye = lambda: ConnectionHandler.trigger_byebye(conn)
    conn.finish_byebye = lambda: ConnectionHandler.finish_byebye(conn)
    conn.is_idle_for_byebye = lambda: ConnectionHandler._is_idle_for_byebye(conn)
    conn.mark_user_interaction = lambda: ConnectionHandler.mark_user_interaction(conn)
    return conn


# --- AC-12 (1) 空闲触发 byebye，不关闭连接 ---------------------------------


async def test_idle_triggers_byebye_without_closing():
    conn = _make_conn(
        config={"end_prompt": {"enable": False}},
        last_activity_ms=time.time() * 1000 - 5_000,
        no_voice_byebye_time=1,
    )

    assert ConnectionHandler._is_idle_for_byebye(conn) is True

    await ConnectionHandler.trigger_byebye(conn)

    # 静默路径：直接收尾（listen stop），连接保持
    conn._send_end_session_command.assert_called_once()
    conn.close.assert_not_called()
    assert conn.pending_byebye is False


# --- AC-12 (2) end_prompt 开启时说告别语 -----------------------------------


async def test_byebye_speaks_farewell_when_end_prompt_enabled(monkeypatch):
    prompts = []

    async def fake_start_to_chat(conn, prompt):
        prompts.append(prompt)

    monkeypatch.setattr(receive_audio, "startToChat", fake_start_to_chat)

    conn = _make_conn(
        config={"end_prompt": {"enable": True, "prompt": "该说再见啦"}},
        last_activity_ms=time.time() * 1000 - 10_000,
        no_voice_byebye_time=1,
    )

    await ConnectionHandler.trigger_byebye(conn)

    assert prompts == ["该说再见啦"]  # 说告别语
    conn.close.assert_not_called()  # 但绝不关闭连接
    assert conn.pending_byebye is True  # 等 TTS 播完再收尾


# --- AC-12 (3) TTS 播完只收尾，不关闭 --------------------------------------


async def test_last_sentence_finishes_byebye_instead_of_close():
    conn = _make_conn(pending_byebye=True, client_is_speaking=True)

    await ConnectionHandler.finish_byebye(conn)

    assert conn.pending_byebye is False
    assert conn.client_is_speaking is False
    conn._send_end_session_command.assert_called_once()
    conn.close.assert_not_called()

    # 回归防护：sendAudioHandle 的收尾分支不得再出现 conn.close()
    source = inspect.getsource(send_audio)
    assert "await conn.close()" not in source


# --- AC-12 (4) 用户重新交互后自动解除 byebye --------------------------------


async def test_pending_byebye_cleared_when_user_speaks():
    conn = _make_conn(pending_byebye=True, last_activity_ms=0.0)

    await no_voice_byebye_check(conn, have_voice=True)

    assert conn.pending_byebye is False
    assert conn.last_activity_time > 0.0


# --- AC-13 (3) 判定不依赖音频帧 --------------------------------------------


def test_idle_detection_independent_of_audio_frames():
    expired = time.time() * 1000 - 10_000

    base = _make_conn(last_activity_ms=expired, no_voice_byebye_time=1)
    assert ConnectionHandler._is_idle_for_byebye(base) is True  # 无音频帧也能判定

    speaking = _make_conn(
        last_activity_ms=expired, no_voice_byebye_time=1, client_is_speaking=True
    )
    assert ConnectionHandler._is_idle_for_byebye(speaking) is False  # 播报中不打断

    calling = _make_conn(last_activity_ms=expired, no_voice_byebye_time=1, calling=True)
    assert ConnectionHandler._is_idle_for_byebye(calling) is False

    pending = _make_conn(
        last_activity_ms=expired, no_voice_byebye_time=1, pending_byebye=True
    )
    assert ConnectionHandler._is_idle_for_byebye(pending) is False  # 不重复触发

    binding = _make_conn(last_activity_ms=expired, no_voice_byebye_time=1, need_bind=True)
    assert ConnectionHandler._is_idle_for_byebye(binding) is False


# --- AC-13 (1)(4) 双阈值解耦 + 旧键废弃 ------------------------------------


def test_link_idle_timeout_decoupled_from_byebye():
    init_source = inspect.getsource(ConnectionHandler.__init__)
    assert "link_idle_timeout_seconds" in init_source
    assert LEGACY_KEY not in init_source

    # 空闲轮询任务已由连接建立时启动（不依赖音频帧）
    handler_source = inspect.getsource(ConnectionHandler)
    assert "_check_idle_byebye" in handler_source
    assert "byebye_task" in handler_source

    # 配置模板：旧键已不再是配置项（注释中提及旧名无妨），新键在位
    config_text = (ROOT / "config.yaml").read_text(encoding="utf-8")
    assert f"{LEGACY_KEY}:" not in config_text
    assert "no_voice_byebye_time" in config_text
    assert "link_idle_timeout_seconds" in config_text


def test_legacy_key_not_read_anywhere_in_core():
    for path in (ROOT / "core").rglob("*.py"):
        if LEGACY_KEY in path.read_text(encoding="utf-8"):
            raise AssertionError(f"遗留配置键仍被读取: {path}")


# --- AC-14 (1) 收尾后不再重复触发（idle 态不刷屏） ------------------------


async def test_byebye_not_retriggered_after_finish():
    conn = _make_conn(
        config={"end_prompt": {"enable": False}},
        last_activity_ms=time.time() * 1000 - 5_000,
        no_voice_byebye_time=1,
    )

    await ConnectionHandler.trigger_byebye(conn)  # 第一次：收尾 + listen stop
    assert conn.idle_byebye_done is True
    assert conn._send_end_session_command.call_count == 1

    # 收尾后仍是"空闲"，但不得再判定为空闲、不得再来第二次 listen stop
    assert ConnectionHandler._is_idle_for_byebye(conn) is False
    await ConnectionHandler.trigger_byebye(conn)
    assert conn._send_end_session_command.call_count == 1
    conn.close.assert_not_called()


# --- AC-14 (2) 用户重新交互后解除 -----------------------------------------


async def test_user_interaction_clears_byebye_done():
    conn = _make_conn(
        config={"end_prompt": {"enable": False}},
        last_activity_ms=time.time() * 1000 - 5_000,
        no_voice_byebye_time=1,
    )
    await ConnectionHandler.trigger_byebye(conn)
    assert conn.idle_byebye_done is True

    await no_voice_byebye_check(conn, have_voice=True)

    assert conn.idle_byebye_done is False
    assert conn.pending_byebye is False
    assert ConnectionHandler._is_idle_for_byebye(conn) is False  # 刚交互完不算空闲

    # 再静置超过阈值：空闲判定恢复，可再次触发 byebye
    conn.last_activity_time = time.time() * 1000 - 5_000
    assert ConnectionHandler._is_idle_for_byebye(conn) is True
    await ConnectionHandler.trigger_byebye(conn)
    assert conn._send_end_session_command.call_count == 2


# --- AC-14 (3) 心跳不解除（REQ-10 不变） ----------------------------------


async def test_keepalive_does_not_clear_byebye_done():
    from core.handle.textHandler.pingMessageHandler import PingMessageHandler

    conn = _make_conn(
        config={"enable_websocket_ping": True},
        last_activity_ms=time.time() * 1000 - 5_000,
        no_voice_byebye_time=1,
    )
    await ConnectionHandler.trigger_byebye(conn)
    activity_before = conn.last_activity_time

    await PingMessageHandler().handle(conn, {"type": "ping"})

    assert conn.idle_byebye_done is True  # 心跳不得解除待命态
    assert conn.last_activity_time == activity_before  # 心跳不刷用户活动时间戳
    assert conn.last_keepalive_time > 0.0  # 只刷保活时间戳
    assert ConnectionHandler._is_idle_for_byebye(conn) is False
