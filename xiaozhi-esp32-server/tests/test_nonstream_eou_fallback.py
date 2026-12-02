# -*- coding: utf-8 -*-
"""AC-189 / IP-27 断言⑨：非流式 ASR provider 退化既有停顿阈值上传（20261129_nonstream-eou-fallback T85）。

装配同构：真实 `should_attach_eou` 门禁 + 真实 `receive_audio` 链路，
`startToChat`/EOU 以替身缝替换；不加载模型权重、不联网、不占 8000/8003/8013。
"""
import asyncio
import os
import sys

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.handle.turn_taking import should_attach_eou  # noqa: E402
from core.providers.asr.base import ASRProviderBase  # noqa: E402
from core.providers.asr.dto.dto import InterfaceType  # noqa: E402


class NonStreamAsr(ASRProviderBase):
    """非流式替身：只有 speech_to_text；无 current_text/feed_frame（真实非流式 provider 形态）。

    显式定义 `recognize()` 抛断言：证明删掉的兼容分支若仍被调用会立即失败；
    `should_attach_eou` 的 `getattr(current_text)` 探测自然返回 None。
    """

    def __init__(self):
        self.interface_type = InterfaceType.NON_STREAM
        self.speech_to_text_calls = 0
        self.submit_calls = []

    async def speech_to_text(self, opus_data, session_id, audio_format="opus", artifacts=None):
        self.speech_to_text_calls += 1
        return "既有识别文本", None

    async def handle_text_submit(self, conn, text, audio_snapshot=None):
        self.submit_calls.append(text)
        conn.chat_calls.append(text)

    def recognize(self, pcm_frames):
        raise AssertionError("非流式 provider 不得被 EOU 判停链路调用 recognize()（兼容分支已删）")


class StreamAsr(NonStreamAsr):
    """流式替身：具备 current_text，应装配 EOU 直送。"""

    def __init__(self):
        super().__init__()
        self.interface_type = InterfaceType.LOCAL

    def current_text(self):
        return "流式累计文本"


class Conn:
    def __init__(self):
        self.logger = None
        self.session_id = "s"
        self.audio_format = "pcm"
        self.asr_audio = []
        self.client_listen_mode = "auto"
        self.client_have_voice = True
        self.client_voice_stop = False
        self.last_turn_decision = None
        self.reset_calls = 0
        self.chat_calls = []
        self.voiceprint_provider = None
        self.turn_taking = None

    def reset_audio_states(self):
        self.asr_audio.clear()
        self.reset_calls += 1

    def mark_user_interaction(self):
        pass

    def chat(self, text, *a):
        self.chat_calls.append(text)


def test_AC189_nonstream_no_current_text_not_attach():
    """AC-189：无 current_text 的非流式 provider 不装配 EOU 文本判停。"""
    assert should_attach_eou(NonStreamAsr()) is False


def test_AC189_stream_current_text_attach():
    """AC-182 回归：具备 current_text 的流式 provider 仍装配 EOU。"""
    assert should_attach_eou(StreamAsr()) is True


@pytest.mark.asyncio
async def test_AC189_nonstream_degrades_to_silence_threshold_upload(monkeypatch):
    """AC-189：非流式 provider 上行音频走既有 VAD 静音阈值 → handle_voice_stop → startToChat。"""
    import core.providers.asr.base as asr_base

    asr = NonStreamAsr()
    conn = Conn()
    conn.asr = asr
    conn.turn_taking = None  # 装配门禁结果：未装配

    # 替换 handle_voice_stop 为计数缝，验证「走既有识别提交路径」而非二次识别实现细节
    called = []

    async def fake_handle_voice_stop(c, frames):
        called.append(len(frames))
        text, _ = await asr.speech_to_text(frames, c.session_id)
        await asr.handle_text_submit(c, text)

    monkeypatch.setattr(asr, "handle_voice_stop", fake_handle_voice_stop, raising=False)

    # 20 帧有声 + client_voice_stop 下降沿 ⇒ 既有静音阈值路径提交
    for _ in range(20):
        conn.asr_audio.append(b"\x00" * 1920)
    conn.client_voice_stop = True
    await asr.receive_audio(conn, b"\x00" * 1920, True)

    assert called == [21]  # 既有路径触发一次，携全量缓存帧
    assert asr.speech_to_text_calls == 1
    assert asr.submit_calls == ["既有识别文本"]
    assert conn.chat_calls == ["既有识别文本"]
    assert conn.turn_taking is None  # 不经 EOU（recognize 若被调用替身立即抛断言）
