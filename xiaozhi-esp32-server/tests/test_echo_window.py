# -*- coding: utf-8 -*-
"""20261124_self-echo-loop 服务端 tts stop 后回声窗（AC-164 / DEC-1 / DEC-2）。

覆盖：
- AC-164①：tts stop 后回声窗（1200ms，DEC-1）内 VAD 起音不开新话轮——判停状态
  client_have_voice 不置位 → 不判停、不提交 stt
- AC-164②：窗满后判定恢复正常（持续语音正常命中、可提交）
- AC-164③：帧级判定与 asr_audio 积累不受门控影响（DEC-2 仅压起音边沿 / AC-158 口径）
- AC-164④：tts stop 下发时记录回声窗起点（send_tts_message stop 分支接线）

隔离纪律：不监听端口、不连库、不触碰 data/xiaozhi.db；VAD 用 fake session
（不加载 onnx 模型，全环境可跑）。
"""
import time
from collections import deque
from typing import List

import numpy as np
import pytest

from core.utils import echo_window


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


class _FakeDecoder:
    """每包返回一帧 512*2 字节 PCM（16k 下 32ms）。"""

    def decode(self, packet, frame_size):
        return np.zeros(512 * 2, dtype=np.int16).tobytes()


class _FakeSession:
    """恒定高语音概率的 VAD onnx session 替身。"""

    def __init__(self, prob=0.9):
        self.prob = prob

    def run(self, _, ort_inputs):
        return (np.array([self.prob]), np.zeros((2, 1, 128), dtype=np.float32))


class _FakeConn:
    """silero.is_vad / send_tts_message 所需最小属性。"""

    def __init__(self):
        self.client_listen_mode = "auto"
        self.client_have_voice = False
        self.client_voice_stop = False
        self.client_voice_window = deque(maxlen=10)
        self.client_audio_buffer = bytearray()
        self.last_is_voice = False
        self.vad_last_voice_time = 0.0
        self._vad_opus_decoder = _FakeDecoder()
        self._vad_state = np.zeros((2, 1, 128), dtype=np.float32)
        self._vad_context = np.zeros((1, 64), dtype=np.float32)
        # send_tts_message 所需
        self.session_id = "sess-1"
        self.sentence_id = 0
        self.config = {}
        self.websocket = _WS()
        self.audio_rate_controller = None
        self.logger = _Logger()

    def clearSpeakStatus(self):
        self.client_is_speaking = False


def _make_vad(prob=0.9):
    """不加载 onnx 模型构造 VADProvider（fake session 注入）。"""
    from core.providers.vad.silero import VADProvider

    vad = object.__new__(VADProvider)
    vad.vad_threshold = 0.5
    vad.vad_threshold_low = 0.2
    vad.silence_threshold_ms = 1000
    vad.frame_window_threshold = 3
    vad.session = _FakeSession(prob)
    vad._last_vad_hb = 0.0
    vad._rms_ema = 0.0
    return vad


# ── 纯函数：echo_window ──


def test_suppress_false_without_mark():
    """未记录 tts stop（新会话/从未播报）：不压制。"""
    conn = _FakeConn()
    assert echo_window.suppress_new_turn(conn) is False


def test_suppress_true_within_window():
    """tts stop 后窗内（<1200ms）：压制新话轮。"""
    conn = _FakeConn()
    echo_window.mark_tts_stop(conn, now_ms=1000.0)
    assert echo_window.suppress_new_turn(conn, now_ms=1000.0 + 1199.0) is True


def test_suppress_false_after_window():
    """窗满（≥1200ms）：恢复判定。"""
    conn = _FakeConn()
    echo_window.mark_tts_stop(conn, now_ms=1000.0)
    assert echo_window.suppress_new_turn(conn, now_ms=1000.0 + 1200.0) is False


def test_window_constant_is_1200ms():
    """回声窗常量为 1200ms（DEC-1 口径）。"""
    assert echo_window.ECHO_WINDOW_MS == 1200


# ── is_vad 门控接线 ──


def test_is_vad_within_window_keeps_judge_state_off():
    """AC-164①：窗内 VAD 起音——is_vad 返回值（帧级判定/缓冲积累依据）仍为 True，
    但判停状态 client_have_voice 不置位 → 不判停、不提交 stt（DEC-2 仅压起音边沿）。"""
    vad = _make_vad()
    conn = _FakeConn()
    echo_window.mark_tts_stop(conn, now_ms=time.time() * 1000)
    ret = True
    for _ in range(5):  # 窗口阈值 3 帧：多帧持续语音
        ret = vad.is_vad(conn, b"\x00" * 400)
    assert ret is True  # 帧级语音判定不受影响 → asr_audio 积累照常（AC-164③）
    assert conn.client_have_voice is False  # 判停状态不置位 → 不开新话轮
    assert conn.client_voice_stop is False


def test_is_vad_after_window_judge_normal():
    """AC-164②：窗满后持续语音正常命中判停状态（恢复判定）。"""
    vad = _make_vad()
    conn = _FakeConn()
    echo_window.mark_tts_stop(conn, now_ms=time.time() * 1000 - 1300.0)
    for _ in range(5):
        vad.is_vad(conn, b"\x00" * 400)
    assert conn.client_have_voice is True  # 窗满：判定恢复正常


def test_is_vad_without_mark_normal():
    """无 tts stop 记录（正常会话）：行为与现状一致。"""
    vad = _make_vad()
    conn = _FakeConn()
    for _ in range(5):
        vad.is_vad(conn, b"\x00" * 400)
    assert conn.client_have_voice is True


# ── send_tts_message stop 记时接线 ──


@pytest.mark.asyncio
async def test_send_tts_stop_marks_window(monkeypatch):
    """AC-164④：下发 tts stop 时记录回声窗起点（last_tts_stop_ms）。"""
    from core.handle import sendAudioHandle

    async def _no_wait(conn):
        return None

    monkeypatch.setattr(sendAudioHandle, "_wait_for_audio_completion", _no_wait)
    conn = _FakeConn()
    before = time.time() * 1000
    await sendAudioHandle.send_tts_message(conn, "stop")
    after = time.time() * 1000
    assert getattr(conn, "last_tts_stop_ms", None) is not None
    assert before <= conn.last_tts_stop_ms <= after
    assert echo_window.suppress_new_turn(conn) is True  # 刚下发完 stop：处于回声窗内
