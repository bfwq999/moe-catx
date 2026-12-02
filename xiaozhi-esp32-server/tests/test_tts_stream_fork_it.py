# -*- coding: utf-8 -*-
"""文本流分叉（20261113_tts-stream T-19，IP-12 链路级单元档）。

design §3.4 冻结口径：同一路增量文本被两处消费——**合成侧吃增量**（直送流式
实现，边合成边出声），**表情侧吃分句**（共享切句整句扫描下发）。装配：生产
Piper 流式线程（真实分叉双消费 + 真实共享切句器），替身只换 voice 缝与下行缝。

覆盖：
  · 双消费：合成侧收增量原文（剥表情后），表情侧收共享切句整句（F-14 锚点口径）；
  · 打断联动：打断后合成与表情扫描同止；
  · 整句合成路径（Kokoro 回退形态）行为零回归（由既有 TTS 用例与 IT-12 全量兜底）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import asyncio
import json
import pathlib
import threading
import time

import pytest

from core.providers.tts.piper_stream import TTSProvider  # noqa: E402
from core.providers.tts.dto.dto import (  # noqa: E402
    TTSMessageDTO,
    ContentType,
    SentenceType,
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
    def __init__(self):
        self.synth_calls = []
        self.config = type("C", (), {"sample_rate": 16000})()

    def synthesize(self, text, syn_config=None):
        self.synth_calls.append(text)
        return iter([FakeChunk(b"\x01\x02" * 1600)])


class _WS:
    def __init__(self):
        self.frames = []

    async def send(self, msg):
        self.frames.append(msg)


class ForkConn:
    def __init__(self):
        self.logger = _Logger()
        self.loop = None  # 由 async 用例注入运行中的事件循环
        self.websocket = _WS()
        self.session_id = "fork-session"
        self.stop_event = threading.Event()
        self.client_abort = False
        self.sentence_id = "fork1"
        self.audio_format = "pcm"
        self.opus_encoder = None
        self.sample_rate = 16000
        self.config = {}

    def emotes(self):
        out = []
        for msg in self.websocket.frames:
            data = json.loads(msg)
            if data.get("type") == "emote":
                out.append(data["emotion"])
        return out


async def run_fork(monkeypatch, increments, conn=None):
    cfg = {"model_dir": "models/piper/zh_CN-huayan-medium", "autoload": False}
    provider = TTSProvider(cfg, True)
    fake = FakeVoice()
    provider._set_voice_for_test(fake)
    c = conn or ForkConn()
    c.loop = asyncio.get_running_loop()  # 表情旁路协程的调度循环
    provider.conn = c
    t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
    t.start()
    provider.tts_text_queue.put(
        TTSMessageDTO(sentence_id=c.sentence_id, sentence_type=SentenceType.FIRST,
                      content_type=ContentType.ACTION)
    )
    for inc in increments:
        provider.tts_text_queue.put(
            TTSMessageDTO(sentence_id=c.sentence_id, sentence_type=SentenceType.MIDDLE,
                          content_type=ContentType.TEXT, content_detail=inc)
        )
    provider.tts_text_queue.put(
        TTSMessageDTO(sentence_id=c.sentence_id, sentence_type=SentenceType.LAST,
                      content_type=ContentType.ACTION)
    )
    deadline = time.time() + 3
    done = False
    while time.time() < deadline:
        await asyncio.sleep(0.05)
        try:
            while True:
                it = provider.tts_audio_queue.get_nowait()
                if it[0] == SentenceType.LAST:
                    done = True
                    break
        except Exception:
            pass
        if done:
            break
    await asyncio.sleep(0.3)  # 表情扫描协程收尾
    c.stop_event.set()
    t.join(timeout=3)
    return fake, c


SERVER_ROOT = pathlib.Path(__file__).resolve().parents[1]  # xiaozhi-esp32-server 根


def _install_paopao_cards(monkeypatch):
    """20261116_standard-emotion-set：表情扫描按当前主题卡解析。

    挂真实 paopao 主题卡（跨仓直读 scripts 主题源，禁私造卡表）——
    无主题连接不再下发（server-api §1.12 冻结契约）。
    """
    import json as _json
    theme_json = SERVER_ROOT.parent / (
        "xiaozhi-esp32-scripts/make_human_assets/themes/paopao/theme.json"
    )
    cards = _json.loads(theme_json.read_text(encoding="utf-8"))["cards"]
    monkeypatch.setattr(
        "core.utils.device_theme.get_current_theme_cards", lambda conn: cards
    )


class TestTextForkDualConsumption:
    async def test_synth_side_eats_increments(self, monkeypatch):
        """合成侧吃增量原文（剥表情后）——不聚合、不等标点。"""
        fake, conn = await run_fork(None, ["😆哈喽，", "你来啦！", "今天不错。"])
        assert fake.synth_calls == ["哈喽，", "你来啦！", "今天不错。"]

    async def test_emote_side_eats_shared_sentences(self, monkeypatch):
        """表情侧吃共享切句整句（F-14 锚点）：句内表情逐句扫描下发。

        20261116_standard-emotion-set 起下发载荷=当前主题表情形象名（无主题不下发）；
        本用例挂真实 paopao 卡夹具验证解析链路：😆→HAPPY、😔→WRONGED。
        """
        _install_paopao_cards(monkeypatch)
        fake, conn = await run_fork(None, ["😆哈喽，", "你来啦！", "😔今天不容易。", "但是过去了。"])
        assert conn.emotes() == ["HAPPY", "WRONGED"], (
            f"表情侧应按共享分句扫描: {conn.emotes()}"
        )

    async def test_abort_stops_both_sides(self, monkeypatch):
        """打断联动：合成与表情扫描同止（首增量合法下发、此后零下发）。"""
        cfg = {"model_dir": "models/piper/zh_CN-huayan-medium", "autoload": False}
        _install_paopao_cards(monkeypatch)  # 20261116：下发按当前主题卡解析（😆→HAPPY）
        provider = TTSProvider(cfg, True)
        fake = FakeVoice()
        provider._set_voice_for_test(fake)
        conn = ForkConn()
        conn.loop = asyncio.get_running_loop()
        provider.conn = conn
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()

        class AbortAfterFirst(FakeVoice):
            def synthesize(self, text, syn_config=None):
                fake.synth_calls.append(text)
                conn.client_abort = True  # 首增量后打断
                return iter([FakeChunk(b"\x01\x02" * 1600)])

        provider._set_voice_for_test(AbortAfterFirst())
        provider.tts_text_queue.put(
            TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.FIRST,
                          content_type=ContentType.ACTION)
        )
        for inc in ["😆哈喽，", "你来啦！", "😔不容易。"]:
            provider.tts_text_queue.put(
                TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.MIDDLE,
                              content_type=ContentType.TEXT, content_detail=inc)
            )
        provider.tts_text_queue.put(
            TTSMessageDTO(sentence_id=conn.sentence_id, sentence_type=SentenceType.LAST,
                          content_type=ContentType.ACTION)
        )
        await asyncio.sleep(0.8)  # 循环运转：首增量合法下发、后续被阻断
        conn.stop_event.set()
        t.join(timeout=3)
        assert conn.emotes() == ["HAPPY"], (
            f"首增量表情应已合法下发、其后不得继续: {conn.emotes()}"
        )
        assert len(fake.synth_calls) == 1, f"打断后合成不得继续: {fake.synth_calls}"
