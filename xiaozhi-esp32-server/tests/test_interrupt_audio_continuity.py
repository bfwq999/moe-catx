# -*- coding: utf-8 -*-
"""20261123_interrupt-audio-continuity 单元/集成测试（F-26 打断音频流连续性）。

覆盖：
- AC-158：listen start 仅复位判停状态、不清 asr_audio（IT-23①）
- AC-159：abort 复位 EOU arbiter、已缓冲语音保留（IT-23②）
- AC-160：just_woken_up 丢帧分支移除、帧照常进接收链路（IT-23③）

隔离纪律：不监听端口、不连库、不触碰 data/xiaozhi.db。
"""
import json
from typing import Any, Dict, List

import pytest

from core.handle import receiveAudioHandle
from core.handle.abortHandle import handleAbortMessage
from core.handle.textHandler.listenMessageHandler import ListenTextMessageHandler


class _Logger:
    def bind(self, tag=None):
        return self

    def info(self, *a, **k):
        pass

    def warning(self, *a, **k):
        pass

    def debug(self, *a, **k):
        pass

    def error(self, *a, **k):
        pass


class _WS:
    def __init__(self):
        self.sent: List[str] = []

    async def send(self, data):
        self.sent.append(data)


class _VAD:
    def __init__(self, voice=True):
        self.voice = voice

    def is_vad(self, conn, audio):
        return self.voice


class _ASRSpy:
    """记录 receive_audio 调用的 ASR 替身（模拟缓冲积累）。"""

    # 非流式（None ≠ InterfaceType.STREAM）：listen stop 走本地提交分支
    interface_type = None

    def __init__(self):
        self.received: List[Any] = []

    async def receive_audio(self, conn, audio, have_voice):
        self.received.append((audio, have_voice))
        # 模拟缓冲积累：有语音帧进 asr_audio
        if have_voice:
            conn.asr_audio.append(audio)


class _ArbiterSpy:
    """EOU arbiter 替身：记录 reset 调用。"""

    degraded = False

    def __init__(self):
        self.reset_called = 0

    def reset(self):
        self.reset_called += 1


class _FakeConn:
    """handleAudioMessage / handleAbortMessage / listen handler 所需最小属性。"""

    def __init__(self, speaking=False, vad_voice=True, audio_started=True):
        self.client_is_speaking = speaking
        # 2026-11-27：barge-in 判据新增「本轮是否已真正下发音频」（默认模拟播放中）
        self.client_audio_started = audio_started
        self.client_abort = False
        self.client_have_voice = False
        self.client_voice_stop = False
        self.client_voice_window = []
        self.client_audio_buffer = []
        self.last_is_voice = False
        self.vad_last_voice_time = 0.0
        self.asr_audio = []
        self.session_id = "sess-1"
        self.websocket = _WS()
        self.vad = _VAD(vad_voice)
        self.logger = _Logger()
        self.chat_music_pump = None
        self.just_woken_up = False
        self.turn_taking = None

    def clear_queues(self):
        pass

    def clearSpeakStatus(self):
        self.client_is_speaking = False
        self.client_audio_started = False

    def mark_user_interaction(self):
        pass

    def reset_audio_states(self):
        from core.connection import ConnectionHandler

        ConnectionHandler.reset_audio_states(self)

    def reset_vad_judge_states(self):
        from core.connection import ConnectionHandler

        ConnectionHandler.reset_vad_judge_states(self)


async def _noop_byebye(conn, have_voice):
    pass


@pytest.mark.asyncio
async def test_ac158_listen_start_keeps_asr_audio(monkeypatch):
    """AC-158 / IT-23①：listen start 前注入语音帧，listen start 不清 asr_audio。"""
    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _FakeConn()
    conn.asr = _ASRSpy()
    # 打断期语音帧已上行并积累进缓冲（barge-in 不丢帧链路）
    voice_frame = b"opus-voice-frame"
    await receiveAudioHandle.handleAudioMessage(conn, voice_frame)
    assert conn.asr_audio == [voice_frame]

    # 设备收 tts stop 后补发 listen start
    await ListenTextMessageHandler().handle(
        conn, {"type": "listen", "state": "start"}
    )
    # 判停状态复位
    assert conn.client_have_voice is False
    assert conn.client_voice_stop is False
    assert conn.last_is_voice is False
    assert conn.vad_last_voice_time == 0.0
    # 关键断言：打断期语音保留在缓冲中（旧实现在此被清空）
    assert conn.asr_audio == [voice_frame]


@pytest.mark.asyncio
async def test_ac158_listen_start_then_stop_submits_interrupted_voice(monkeypatch):
    """AC-158 / IT-23① 链路段：listen start → stop 后打断期语音参与提交。"""
    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _FakeConn()
    submitted: List[Any] = []

    class _SubmittingASR(_ASRSpy):
        async def handle_voice_stop(self, conn, audio_task):
            submitted.append(list(audio_task))

    conn.asr = _SubmittingASR()
    voice_frame = b"opus-voice-frame"
    await receiveAudioHandle.handleAudioMessage(conn, voice_frame)
    await ListenTextMessageHandler().handle(
        conn, {"type": "listen", "state": "start"}
    )
    # 设备判停上报 listen stop → 非流式 ASR 提交
    await ListenTextMessageHandler().handle(
        conn, {"type": "listen", "state": "stop"}
    )
    assert submitted and voice_frame in submitted[0]


@pytest.mark.asyncio
async def test_ac159_abort_resets_arbiter_and_keeps_audio(monkeypatch):
    """AC-159 / IT-23②：barge-in abort 复位 EOU arbiter 且保留已缓冲语音。"""
    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _FakeConn(speaking=True, vad_voice=True)
    arbiter = _ArbiterSpy()
    conn.turn_taking = arbiter
    conn.asr = _ASRSpy()
    conn.asr_audio.append(b"pre-abort-voice")

    await receiveAudioHandle.handleAudioMessage(conn, b"barge-in-frame")
    # barge-in：中断旧输出
    assert conn.client_abort is True
    # arbiter 已复位
    assert arbiter.reset_called == 1
    # 已缓冲语音保留（F-18 口径延续：不清 asr_audio）
    assert conn.asr_audio == ["pre-abort-voice", "barge-in-frame"] or (
        b"pre-abort-voice" in conn.asr_audio
    )
    # 打断后语音帧继续进入接收链路（ASR 收到当帧）
    assert any(a == b"barge-in-frame" for a, _ in conn.asr.received)


@pytest.mark.asyncio
async def test_ac159_abort_skips_arbiter_reset_when_degraded(monkeypatch):
    """AC-159 边界：arbiter 退化（degraded）时不调 reset、不抛异常。"""
    conn = _FakeConn()

    class _DegradedArbiter(_ArbiterSpy):
        degraded = True

    arbiter = _DegradedArbiter()
    conn.turn_taking = arbiter
    await handleAbortMessage(conn)
    assert arbiter.reset_called == 0
    assert any(
        json.loads(s).get("state") == "stop" for s in conn.websocket.sent
    )


@pytest.mark.asyncio
async def test_ac160_woken_up_frames_still_received(monkeypatch):
    """AC-160 / IT-23③：just_woken_up=True 时帧照常进入 ASR 接收链路。"""
    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _FakeConn(vad_voice=True)
    conn.just_woken_up = True
    conn.asr = _ASRSpy()
    await receiveAudioHandle.handleAudioMessage(conn, b"post-wake-voice")
    # 旧实现在此整体 return 丢弃；新实现帧照常进接收链路
    assert len(conn.asr.received) == 1
    assert conn.asr.received[0] == (b"post-wake-voice", True)


@pytest.mark.asyncio
async def test_ac160_no_vad_resume_task_created(monkeypatch):
    """AC-160 边界：唤醒后不再创建 vad_resume_task（丢帧机制已移除）。"""
    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _FakeConn(vad_voice=False)
    conn.just_woken_up = True
    conn.asr = _ASRSpy()
    await receiveAudioHandle.handleAudioMessage(conn, b"silence-frame")
    assert not hasattr(conn, "vad_resume_task")
    # 静音帧照常送 ASR（由预卷机制淘汰）
    assert len(conn.asr.received) == 1
