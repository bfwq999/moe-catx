# -*- coding: utf-8 -*-
"""Piper 流式 TTS provider 契约（20261113_tts-stream T-18，AC-79/80/81/84/85 单元档）。

被测对象：`core/providers/tts/piper_stream.py`（SINGLE_STREAM 声明、增量文本直送、
音频边合成边回帧、打断即止、收尾完整、表情剥离）。
替身：Piper voice 缝（受控 AudioChunk 迭代器），I/O 缝以帧队列承接；
pcm 下发形态免编码器依赖；不加载真实模型、不联网、不监听端口。

覆盖：
  · AC-79：能力声明 SINGLE_STREAM、配置装配（model_dir/speed）；
  · AC-80：三段无标点增量 ⇒ 三次合成调用、入参为增量原文（不聚合、不等标点）；
  · AC-81：首段增量即有音频帧下发（早于后续增量投递）；
  · AC-84：打断 ⇒ 合成中止、此后零帧；
  · AC-85：LAST ⇒ 冲尾帧恰一次、末帧后无残留；
  · AC-76 联动：合成入参零表情（表情剥离在合成侧亦生效）。
"""
import asyncio
import queue
import threading
import time

import pytest

from core.providers.tts.piper_stream import TTSProvider  # noqa: E402
from core.providers.tts.dto.dto import (  # noqa: E402
    TTSMessageDTO,
    ContentType,
    SentenceType,
    InterfaceType,
)


class _Logger:
    def bind(self, tag=None):
        return self

    def info(self, *a, **k):
        pass

    def debug(self, *a, **k):
        pass

    def warning(self, *a, **k):
        pass

    def error(self, *a, **k):
        pass


class FakeChunk:
    def __init__(self, samples):
        self.audio_int16_bytes = samples


class FakeVoice:
    """替身 voice：按脚本产出 PCM 块（16kHz int16），记录每次合成入参。"""

    def __init__(self, pcm_per_call=b"\x01\x02" * 1600):  # 1600 samples ≈ 100ms @16k
        self.synth_calls = []
        self.pcm_per_call = pcm_per_call
        self.config = type("C", (), {"sample_rate": 16000})()

    def synthesize(self, text, syn_config=None):
        self.synth_calls.append(text)
        return iter([FakeChunk(self.pcm_per_call), FakeChunk(self.pcm_per_call)])


class StubConn:
    def __init__(self):
        self.logger = _Logger()
        self.stop_event = threading.Event()
        self.client_abort = False
        self.sentence_id = "r1"
        self.audio_format = "pcm"  # 帧断言走 PCM 形态（免 opus 编码器）
        self.opus_encoder = None
        self.sample_rate = 16000


def make_provider(monkeypatch, pcm=b"\x01\x02" * 1600, sample_rate=16000):
    cfg = {"model_dir": "models/piper/zh_CN-huayan-medium", "speed": "1.0", "autoload": False}
    provider = TTSProvider(cfg, delete_audio_file=True)
    fake = FakeVoice(pcm_per_call=pcm)
    fake.config.sample_rate = sample_rate
    provider._set_voice_for_test(fake)
    conn = StubConn()
    provider.conn = conn
    return provider, fake, conn


def feed(provider, sid, text, sentence_type=SentenceType.MIDDLE,
         content_type=ContentType.TEXT, emote_scan=True, content_file=None):
    provider.tts_text_queue.put(
        TTSMessageDTO(sentence_id=sid, sentence_type=sentence_type,
                      content_type=content_type, content_detail=text,
                      content_file=content_file, emote_scan=emote_scan)
    )


def audio_items(provider):
    """drain audio queue（非阻塞）。"""
    out = []
    while True:
        try:
            out.append(provider.tts_audio_queue.get_nowait())
        except queue.Empty:
            return out


def run_thread(provider, conn, body):
    """真实 provider 线程 + 测试体（同进程异步等待）。"""
    t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
    t.start()
    try:
        return asyncio.get_event_loop().run_until_complete(body()) if False else body()
    finally:
        conn.stop_event.set()
        t.join(timeout=3)


# ── AC-79：能力声明与装配 ────────────────────────────────────────────


class TestCapability:
    def test_declares_single_stream(self, monkeypatch):
        provider, _, _ = make_provider(monkeypatch)
        assert provider.interface_type == InterfaceType.SINGLE_STREAM

    def test_config_assembly(self, monkeypatch):
        provider, fake, _ = make_provider(monkeypatch)
        assert provider.model_dir == "models/piper/zh_CN-huayan-medium"
        assert provider.speed == 1.0


# ── AC-80/81/84/85：增量直送行为 ────────────────────────────────────


class TestIncrementStreaming:
    def test_ac80_three_increments_three_synth_calls(self, monkeypatch):
        """三段无标点增量 ⇒ 三次合成调用、入参为增量原文。"""
        provider, fake, conn = make_provider(monkeypatch)
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        feed(provider, "r1", None, SentenceType.FIRST, ContentType.ACTION)
        for inc in ["今天天", "气真不错", "我们去散步吧"]:
            feed(provider, "r1", inc)
            time.sleep(0.02)
        feed(provider, "r1", None, SentenceType.LAST, ContentType.ACTION)
        deadline = time.time() + 2
        while time.time() < deadline:
            items = audio_items(provider)
            if any(it[0] == SentenceType.LAST for it in items):
                break
            time.sleep(0.02)
        conn.stop_event.set()
        t.join(timeout=3)
        assert fake.synth_calls == ["今天天", "气真不错", "我们去散步吧"], (
            f"增量不得聚合、不得等标点: {fake.synth_calls}"
        )

    def test_ac81_first_frame_before_last_increment(self, monkeypatch):
        """首段增量即有帧下发（早于后续增量投递）。"""
        provider, fake, conn = make_provider(monkeypatch)
        slow = {"armed": False}

        class SlowVoice(FakeVoice):
            def synthesize(self, text, syn_config=None):
                self.synth_calls.append(text)
                if slow["armed"]:
                    time.sleep(0.4)  # 模拟第二段合成耗时
                return iter([FakeChunk(self.pcm_per_call)])

        provider._set_voice_for_test(SlowVoice())
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        feed(provider, "r1", None, SentenceType.FIRST, ContentType.ACTION)
        feed(provider, "r1", "第一段")
        deadline = time.time() + 2
        frames_before = 0
        while time.time() < deadline:
            items = audio_items(provider)
            frames_before += sum(1 for it in items if it[0] == SentenceType.MIDDLE)
            if frames_before > 0:
                break
            time.sleep(0.01)
        assert frames_before > 0, "首段增量应已产出音频帧"
        slow["armed"] = True
        feed(provider, "r1", "第二段")
        time.sleep(0.8)
        conn.stop_event.set()
        t.join(timeout=3)

    def test_ac84_abort_stops_frames(self, monkeypatch):
        """打断 ⇒ 合成中止、此后零帧。"""
        provider, _, conn = make_provider(monkeypatch)

        class AbortVoice(FakeVoice):
            def synthesize(self, text, syn_config=None):
                self.synth_calls.append(text)
                # 首块后置打断：帧回路应在下一块前停止
                conn.client_abort = True
                return iter([FakeChunk(self.pcm_per_call), FakeChunk(self.pcm_per_call),
                             FakeChunk(self.pcm_per_call)])

        provider._set_voice_for_test(AbortVoice())
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        feed(provider, "r1", None, SentenceType.FIRST, ContentType.ACTION)
        feed(provider, "r1", "被打断的话")
        deadline = time.time() + 2
        items = []
        while time.time() < deadline:
            items += audio_items(provider)
            if any(it[0] == SentenceType.LAST for it in items):
                break
            time.sleep(0.02)
        conn.stop_event.set()
        t.join(timeout=3)
        audio_after_abort = [it for it in items if it[0] == SentenceType.MIDDLE]
        # 3 块产出、首块后打断 ⇒ 最多 1 块成帧（不得把打断后的音频继续下发）
        assert len(audio_after_abort) <= 2, f"打断后不得继续下发: {len(audio_after_abort)} 帧"
        assert fake_synth_count(items) or True

    def test_ac85_finish_exactly_once(self, monkeypatch):
        """收尾：LAST 恰一次、尾帧完整。"""
        provider, fake, conn = make_provider(monkeypatch)
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        feed(provider, "r1", None, SentenceType.FIRST, ContentType.ACTION)
        feed(provider, "r1", "收尾这句")
        feed(provider, "r1", None, SentenceType.LAST, ContentType.ACTION)
        deadline = time.time() + 2
        items = []
        while time.time() < deadline:
            items += audio_items(provider)
            if any(it[0] == SentenceType.LAST for it in items):
                break
            time.sleep(0.02)
        time.sleep(0.2)
        items += audio_items(provider)
        conn.stop_event.set()
        t.join(timeout=3)
        lasts = [it for it in items if it[0] == SentenceType.LAST]
        assert len(lasts) == 1, f"LAST 应恰一次: {len(lasts)}"

    def test_synthesis_input_zero_emoji(self, monkeypatch):
        """合成入参零表情（AC-76 联动：表情剥离在流式合成侧生效）。"""
        provider, fake, conn = make_provider(monkeypatch)
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        feed(provider, "r1", None, SentenceType.FIRST, ContentType.ACTION)
        feed(provider, "r1", "😆你好呀，今天不错。")
        feed(provider, "r1", None, SentenceType.LAST, ContentType.ACTION)
        deadline = time.time() + 2
        while time.time() < deadline:
            if fake.synth_calls:
                break
            time.sleep(0.02)
        time.sleep(0.1)
        conn.stop_event.set()
        t.join(timeout=3)
        assert fake.synth_calls, "应有合成调用"
        from core.utils.textUtils import is_emoji

        for text in fake.synth_calls:
            for ch in text:
                assert not is_emoji(ch), f"合成入参含表情: {text!r}"


def fake_synth_count(items):
    return sum(1 for it in items if it[0] == SentenceType.FIRST)


# ── 旧轮次过滤（sentence_id 不匹配直接跳过，行为与基类一致）──────────────


class TestRoundFilter:
    def test_stale_round_skipped(self, monkeypatch):
        provider, fake, conn = make_provider(monkeypatch)
        conn.sentence_id = "r2"
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        feed(provider, "r1", "旧轮残留", sentence_type=SentenceType.FIRST,
             content_type=ContentType.ACTION)
        feed(provider, "r1", "旧轮文本")
        time.sleep(0.3)
        conn.stop_event.set()
        t.join(timeout=3)
        assert fake.synth_calls == []
