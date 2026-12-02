# -*- coding: utf-8 -*-
"""流式化配置模板与首帧可观测（20261113_tts-stream T-20，AC-79/86/88）。

覆盖：
  · AC-79：模板默认选中本地流式引擎（DEC-1 裁定切模板）、Kokoro 整句保留为可切回回退；
  · AC-86：TTS 模板段无外部凭据字段（DEC-3 只做离线）、无密钥入库；
  · AC-88：首帧延迟可观测——「首个文本增量入队 → 首个音频帧下发」耗时被记录且非负
    （阈值达标为运行级条件项，本档只断可观测）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import os
import sys
import time

import pytest
import yaml

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

TEMPLATE = os.path.join(SERVER_ROOT, "config.yaml")
CREDENTIAL_KEYS = ("api_key", "apikey", "secret", "token", "password", "app_id")


@pytest.fixture(scope="module")
def template():
    with open(TEMPLATE, "r", encoding="utf-8") as f:
        return yaml.safe_load(f)


class TestStreamConfigTemplate:
    def test_ac79_default_selected_local_stream_engine(self, template):
        """默认选中项切换为本地流式引擎 PiperStream（DEC-1 切模板）。"""
        selected = (template.get("selected_module") or {}).get("TTS")
        assert selected == "PiperStream", f"模板默认 TTS 应为 PiperStream，实际 {selected}"

    def test_ac79_kokoro_fallback_entry_retained(self, template):
        """Kokoro 整句合成保留为可手动切回的回退（DEC-4 只做离线人工回退）。"""
        tts_section = template.get("TTS") or {}
        assert "KokoroTTS" in tts_section, "KokoroTTS 回退条目应保留"

    def test_ac86_no_credentials_in_stream_engine_section(self, template):
        """PiperStream 段无外部凭据字段（DEC-3 只做离线）。"""
        fire = (template.get("TTS") or {}).get("PiperStream") or {}
        assert fire, "模板应含 TTS.PiperStream 段"
        assert fire.get("type") == "piper_stream"
        dumped = yaml.safe_dump(fire).lower()
        for cred in CREDENTIAL_KEYS:
            assert cred not in dumped, f"流式引擎段不得含凭据字段: {cred}"

    def test_ac86_model_dir_local_only(self, template):
        fire = (template.get("TTS") or {}).get("PiperStream") or {}
        model_dir = fire.get("model_dir", "")
        assert model_dir.startswith("models/"), "模型目录应为本地相对路径"
        assert not os.path.isabs(model_dir)


class TestFirstFrameObservability:
    def test_ac88_first_frame_latency_recorded_non_negative(self, monkeypatch):
        """首个文本增量入队 → 首个音频帧下发 耗时被记录且非负（AC-88 可观测）。"""
        import threading
        import time as _time

        from core.providers.tts.piper_stream import TTSProvider
        from core.providers.tts.dto.dto import (
            TTSMessageDTO, ContentType, SentenceType,
        )

        class FakeChunk:
            audio_int16_bytes = b"\x01\x02" * 1600

        class FakeVoice:
            config = type("C", (), {"sample_rate": 16000})()

            def synthesize(self, text, syn_config=None):
                return iter([FakeChunk()])

        class _L:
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

        class Conn:
            def __init__(self):
                self.logger = _L()
                self.stop_event = threading.Event()
                self.client_abort = False
                self.sentence_id = "obs1"
                self.audio_format = "pcm"
                self.opus_encoder = None
                self.sample_rate = 16000

        provider = TTSProvider(
            {"model_dir": "models/piper/zh_CN-huayan-medium", "autoload": False}, True
        )
        provider._set_voice_for_test(FakeVoice())
        conn = Conn()
        provider.conn = conn
        provider._mark_first_increment_queued()  # 模拟首个文本增量入队时刻
        t = threading.Thread(target=provider.tts_text_priority_thread, daemon=True)
        t.start()
        provider.tts_text_queue.put(
            TTSMessageDTO(sentence_id="obs1", sentence_type=SentenceType.FIRST,
                          content_type=ContentType.ACTION)
        )
        provider.tts_text_queue.put(
            TTSMessageDTO(sentence_id="obs1", sentence_type=SentenceType.MIDDLE,
                          content_type=ContentType.TEXT, content_detail="首帧观测")
        )
        deadline = time.time() + 2
        while time.time() < deadline and provider.first_frame_latency_ms is None:
            time.sleep(0.02)
        conn.stop_event.set()
        t.join(timeout=3)
        assert provider.first_frame_latency_ms is not None, "首帧延迟应被记录"
        assert provider.first_frame_latency_ms >= 0.0
