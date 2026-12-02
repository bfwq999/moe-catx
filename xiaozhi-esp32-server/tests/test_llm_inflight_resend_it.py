# -*- coding: utf-8 -*-
"""IT-16 大模型在途中断 + 新消息重发（20261114_full-duplex-voice 延伸 / 新需求）。

装配同构（服务端一侧）：
  · 真实 `handleAudioMessage`（receiveAudioHandle）→ 真实 `handleAbortMessage`（abortHandle）；
  · 替身换两缝：VAD（conn.vad.is_vad）、ASR（conn.asr.receive_audio 记为 spy）；
  · 真实 `chat`（connection）跑两代生成，LLM 用可中断替身（在途期检测 token/client_abort 即让出）；
  · 不加载真实模型权重、不联网、不起本地服务（端口纪律：零监听）。

断言：
  A. 播放中（client_is_speaking）注入含语音音频帧 → 仍中断旧输出（client_abort 置位 + tts stop），
     且**不再丢弃**该帧：ASR.receive_audio 被调用（新语音被捕获，可在 EOU 后重发）。
  B. 在途第一代（思考/生成中）被第二代 token 取代 → 第一代被打断、不写半句脏历史；
     第二代以新消息提交（写新 user + assistant），LLM 以新 user 内容被调用两次（first / second）。
"""
import json
import os
import sys
import time
import queue
import threading
from concurrent.futures import ThreadPoolExecutor

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

from core.handle import receiveAudioHandle  # noqa: E402
from core.utils.dialogue import Dialogue, Message  # noqa: E402
from core.connection import ConnectionHandler  # noqa: E402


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

    def debug(self, *a, **k):
        pass


class _ASRSpy:
    def __init__(self):
        self.received = []

    async def receive_audio(self, conn, audio, have_voice):
        self.received.append((audio, have_voice))


class _TTS:
    def __init__(self):
        self.tts_text_queue = queue.Queue()
        self.store = {}

    def store_tts_text(self, sid, text):
        self.store[sid] = text


class _LLM:
    """可中断 LLM 替身：first 代在途期检测 token/client_abort 让出；second 代正常完成。"""

    def __init__(self, conn, started_evt=None):
        self.conn = conn
        self.calls = []
        self.started_evt = started_evt

    def response(self, session_id, messages, **kw):
        last_user = next(
            (m["content"] for m in reversed(messages) if m["role"] == "user"), None
        )
        self.calls.append(last_user)
        if last_user == "first":
            yield "旧回答前半"
            if self.started_evt is not None:
                self.started_evt.set()
            # 在途：等待被打断（第二代 token 取代或 client_abort）。第一代 my_seq=1，
            # 第二代提交后 conn.chat_seq=2 ≠ 1 → 模拟生产 chat 循环用局部 my_seq 判定被取代。
            for _ in range(400):
                if self.conn.client_abort or self.conn.chat_seq != 1:
                    break
                time.sleep(0.005)
            yield ""  # 让 chat 循环 fetch 后于顶部 break
        else:
            yield "新回答完整"


def _make_conn():
    conn = ConnectionHandler.__new__(ConnectionHandler)
    conn.client_is_speaking = False
    conn.client_abort = False
    conn.session_id = "sess-1"
    conn.websocket = _WS()
    conn.vad = _VAD(voice=True)
    conn.logger = _Logger()
    conn.chat_music_pump = None
    conn.dialogue = Dialogue()
    conn.tts = _TTS()
    conn.memory = None
    conn.intent_type = "none"
    conn.config = {}
    conn.current_speaker = None
    conn.func_handler = None
    conn.chat_seq = 0
    conn._gen_seq = 0
    conn.sentence_id = None
    conn._speaker_unknown = False
    conn.executor = ThreadPoolExecutor(max_workers=2)
    return conn


class _FakeConnShallow:
    """Test A 用：仅需 handleAudioMessage 依赖的最小属性（不跑 chat）。"""

    def __init__(self, speaking, vad_voice, audio_started=True):
        self.client_is_speaking = speaking
        # 2026-11-27：barge-in 判据新增「本轮是否已真正下发音频」（默认模拟播放中）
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
        self.just_woken_up = False

    def clear_queues(self):
        self._cleared_queues = True

    def clearSpeakStatus(self):
        self._cleared_speak = True
        self.client_is_speaking = False
        self.client_audio_started = False

    def mark_user_interaction(self):
        self._user_interacted = True


@pytest.mark.asyncio
async def test_playing_voice_frame_not_dropped(monkeypatch):
    """A. 播放中注入含语音帧：仍中断旧输出，但新语音被送进 ASR（不再丢弃）。"""
    async def _noop_byebye(conn, have_voice):
        pass

    monkeypatch.setattr(receiveAudioHandle, "no_voice_byebye_check", _noop_byebye)
    conn = _FakeConnShallow(speaking=True, vad_voice=True)
    asr = _ASRSpy()
    conn.asr = asr
    await receiveAudioHandle.handleAudioMessage(conn, b"opus-frame")
    # 仍中断旧输出（早于整段提交）
    assert conn.client_abort is True
    assert conn._cleared_speak is True
    assert conn._user_interacted is True
    assert any(
        json.loads(s) == {"type": "tts", "state": "stop", "session_id": "sess-1"}
        for s in conn.websocket.sent
    )
    # 新语音未被丢弃：ASR.receive_audio 被调用（旧实现在此处 return 直接丢弃）
    assert len(asr.received) == 1
    assert asr.received[0][0] == b"opus-frame"


@pytest.mark.asyncio
async def test_inflight_llm_interrupt_then_resend():
    """B. 在途第一代被第二代取代：第一代不写脏历史；第二代以新消息提交。"""
    conn = _make_conn()
    started_evt = threading.Event()
    llm = _LLM(conn, started_evt)
    conn.llm = llm
    # 发送 stt start 模拟"已进入 speaking（思考/生成中）"
    conn.client_is_speaking = True

    # 第一代（first）：提交 gen_seq=1
    g1 = conn.chat_seq + 1
    conn.chat_seq = g1
    f1 = conn.executor.submit(conn.chat, "first", 0, g1)

    # 等待第一代进入在途（已 yield 首段并进入等待）
    assert started_evt.wait(timeout=5)

    # 第二代（second）：提交 gen_seq=2 —— 模拟"大模型未返回前用户又输入"
    g2 = conn.chat_seq + 1
    conn.chat_seq = g2
    f2 = conn.executor.submit(conn.chat, "second", 0, g2)

    # 等两代结束
    f2.result(timeout=10)
    f1.result(timeout=10)

    # LLM 以两代各自的 user 内容被调用
    assert "first" in llm.calls
    assert "second" in llm.calls

    # 对话历史：user[first, second] + 仅一代 assistant（新回答），无"旧回答"脏历史
    msgs = conn.dialogue.dialogue
    user_contents = [m.content for m in msgs if m.role == "user"]
    assistant_contents = [m.content for m in msgs if m.role == "assistant"]
    assert user_contents == ["first", "second"], user_contents
    assert assistant_contents == ["新回答完整"], assistant_contents
    # 关键：第一代被中断，不得写入"旧回答"半句
    assert not any("旧回答" in c for c in assistant_contents)
