# -*- coding: utf-8 -*-
"""IT-15 全双工语音 barge-in 服务端即时 abort（20261114_full-duplex-voice，T-20 / AC-102）。

装配同构（IP-15 服务端一侧）：
  · 生产链路：真实 `handleAudioMessage`（receiveAudioHandle） → 算 `have_voice`（VAD 缝替身）
    → F-18 分支 `if conn.client_is_speaking and have_voice: await handleAbortMessage(conn)`
    → 真实 `handleAbortMessage`（abortHandle）下发 `tts stop` + 置 `client_abort`；
  · 替身只换两缝：VAD（`conn.vad.is_vad` 返回 True/False）、ASR（`conn.asr.receive_audio` noop）；
    `no_voice_byebye_check` 桩为 noop（隔离长时间空闲 byebye 干扰）；
  · 不加载真实模型权重、不联网、不起本地服务（端口纪律：零监听）。

断言（IP-15 两条硬口径）：
  ① 播放中注入含语音音频帧 → 即时 `client_abort` 置位、下发 `tts stop`、早于整段提交；
  ② 无语音帧不误中断（`client_abort` 不置位、未下发 `tts stop`）。
"""
import json
import os
import sys

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

from core.handle import receiveAudioHandle  # noqa: E402


class _WS:
    def __init__(self):
        self.sent = []

    async def send(self, data):
        self.sent.append(data)


class _VAD:
    def __init__(self, voice):
        self._voice = voice

    def is_vad(self, conn, audio):
        return self._voice


class _Logger:
    def bind(self, tag=None):
        return self

    def info(self, *a, **k):
        pass

    def warning(self, *a, **k):
        pass

    def error(self, *a, **k):
        pass


class _Conn:
    def __init__(self, speaking, vad_voice, audio_started=True):
        self.client_is_speaking = speaking
        # 2026-11-27：barge-in 判据新增「本轮是否已真正下发音频」。本用例模拟的是
        # 「播放中」场景 ⇒ 默认 True；思考期（未出声）用例显式传 False。
        self.client_audio_started = audio_started
        self.client_abort = False
        self.session_id = "sess-1"
        self.websocket = _WS()
        self.vad = _VAD(vad_voice)
        self.logger = _Logger()
        self._cleared_queues = False
        self._cleared_speak = False
        self._user_interacted = False
        self.chat_music_pump = None

    def clear_queues(self):
        self._cleared_queues = True

    def clearSpeakStatus(self):
        self._cleared_speak = True
        self.client_is_speaking = False
        self.client_audio_started = False

    def mark_user_interaction(self):
        self._user_interacted = True


class _ASR:
    async def receive_audio(self, conn, audio, have_voice):
        pass


async def _drive(conn):
    await receiveAudioHandle.handleAudioMessage(conn, b"opus-frame")


@pytest.mark.asyncio
async def test_playing_voice_frame_triggers_abort(monkeypatch):
    async def _noop_byebye(conn, have_voice):
        pass

    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _Conn(speaking=True, vad_voice=True)
    conn.asr = _ASR()
    await _drive(conn)
    # ① 播放中含语音帧 → 即时 abort（早于整段提交，AC-102）
    assert conn.client_abort is True
    assert conn._cleared_speak is True
    assert conn._user_interacted is True
    assert any(
        json.loads(s) == {"type": "tts", "state": "stop", "session_id": "sess-1"}
        for s in conn.websocket.sent
    )


@pytest.mark.asyncio
async def test_thinking_phase_voice_frame_no_abort(monkeypatch):
    """③ 2026-11-27 回归：思考/合成期（tts start 已置 speaking，但一帧音频都没发）的
    VAD 起音不得 abort——否则单帧误判就会把整轮回复掐掉（真机日志：TTS 队列本就为空、
    用户什么都没听到，随后静默 25s）。语音仍照常送 ASR，留给成形的新话轮打断。"""
    async def _noop_byebye(conn, have_voice):
        pass

    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _Conn(speaking=True, vad_voice=True, audio_started=False)
    asr = _ASR()
    conn.asr = asr
    await _drive(conn)
    assert conn.client_abort is False
    assert conn._cleared_speak is False
    assert conn.websocket.sent == []


@pytest.mark.asyncio
async def test_no_voice_frame_no_abort(monkeypatch):
    async def _noop_byebye(conn, have_voice):
        pass

    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _Conn(speaking=True, vad_voice=False)
    conn.asr = _ASR()
    await _drive(conn)
    # ② 无语音帧不误中断（DE 不变量）
    assert conn.client_abort is False
    assert conn.websocket.sent == []
