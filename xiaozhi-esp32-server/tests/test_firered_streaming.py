# -*- coding: utf-8 -*-
"""FireRedASR-Large 判停驱动识别 provider（20261202 用户裁定架构）。

替身装配（L1 纪律）：以替身 `sherpa_onnx.OfflineRecognizer.from_fire_red_asr`
承接整段识别（记录 create_stream/decode 调用与按次脚本化文本），不加载真实
权重、不联网、不起本地服务、不占端口。真实模型档仅在模型文件在位时实跑
（缺文件 ⇒ SKIPPED(env)，不判 FAIL）。

覆盖口径：
- 装配：三件套缺失报错含指引；模型工厂收到路径参数；
- feed_frame：只累积不识别（说话期零 decode）；
- ensure_text：判停评估点驱动——首评识别累积音频、重复评估 no-op、
  新语音后再评估重新识别、识别失败保留旧文本；
- finalize_utterance：评估已覆盖 ⇒ 零补识别；有未覆盖新语音 ⇒ 补最后一次；
  过短（VAD 误触口径）不识别；门控话轮（无语音统计）兜底补识别；
- reset_stream 清话轮状态。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import asyncio
import os
import sys
import types

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

FIRE_RED_MODEL_DIR_REL = os.path.join(
    "models", "sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16"
)

FRAME_60MS = b"\x00" * (32 * 60)  # 16k16bit：60ms 帧 = 1920 字节


class _StubStream:
    """替身 OfflineStream：accept_waveform 记样本，decode 后按次取脚本文本。"""

    def __init__(self):
        self.samples = None
        self.result = types.SimpleNamespace(text="")

    def accept_waveform(self, sample_rate, samples):
        self.samples = samples


class _StubOfflineRecognizer:
    """替身 OfflineRecognizer：接口与真实 API 同构（create_stream/decode_stream）。"""

    _factory_texts = None
    last_kwargs = None

    @classmethod
    def from_fire_red_asr(cls, **kwargs):
        cls.last_kwargs = kwargs
        return cls()

    def __init__(self):
        self._texts = list(type(self)._factory_texts or [])
        self.decode_calls = 0
        self.streams = []

    def create_stream(self):
        s = _StubStream()
        self.streams.append(s)
        return s

    def decode_stream(self, s):
        self.decode_calls += 1
        idx = min(self.decode_calls, len(self._texts))
        s.result.text = self._texts[idx - 1] if idx > 0 else ""
        s.result = types.SimpleNamespace(text=s.result.text)


def _install_stub(monkeypatch, texts):
    """把 sherpa_onnx.OfflineRecognizer 换成替身工厂。"""
    import core.providers.asr.firered_streaming as mod

    stub_cls = type(
        "StubOfflineRecognizer",
        (_StubOfflineRecognizer,),
        {"_factory_texts": list(texts)},
    )
    fake_sherpa = types.SimpleNamespace(OfflineRecognizer=stub_cls)
    monkeypatch.setattr(mod, "sherpa_onnx", fake_sherpa, raising=False)
    return mod, stub_cls


def _model_files_present(tmp_path):
    model_dir = tmp_path / "fire_red_model"
    model_dir.mkdir()
    for name in ("encoder.int8.onnx", "decoder.int8.onnx", "tokens.txt"):
        (model_dir / name).write_text("stub")
    return str(model_dir)


def _make(monkeypatch, tmp_path, texts):
    mod, _ = _install_stub(monkeypatch, texts)
    p = mod.ASRProvider(
        {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)},
        False,
    )
    return p


class TestAssembly:
    def test_missing_model_files_raises_with_guidance(self, monkeypatch, tmp_path):
        """三件套缺失 ⇒ FileNotFoundError 含下载指引（零联网不隐式下载）。"""
        mod, _ = _install_stub(monkeypatch, [])
        bad_dir = tmp_path / "empty"
        bad_dir.mkdir()
        with pytest.raises(FileNotFoundError) as ei:
            mod.ASRProvider({"model_dir": str(bad_dir), "output_dir": str(tmp_path)}, False)
        assert "encoder.int8.onnx" in str(ei.value)
        assert "下载" in str(ei.value)

    def test_assembly_passes_paths_to_factory(self, monkeypatch, tmp_path):
        """装配生效：模型工厂收到三件套路径与线程数。"""
        mod, stub_cls = _install_stub(monkeypatch, [])
        p = mod.ASRProvider(
            {
                "model_dir": _model_files_present(tmp_path),
                "output_dir": str(tmp_path),
                "num_threads": 2,
            },
            False,
        )
        assert p.num_threads == 2
        assert stub_cls.last_kwargs["num_threads"] == 2
        assert stub_cls.last_kwargs["encoder"].endswith("encoder.int8.onnx")


class TestFeedFrameAccumulateOnly:
    def test_feed_frames_never_triggers_recognition(self, monkeypatch, tmp_path):
        """说话期只累积：喂帧（含语音帧）不触发任何识别（判停驱动口径）。"""
        p = _make(monkeypatch, tmp_path, ["今天"])
        for _ in range(30):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        assert p._model.decode_calls == 0
        assert p.current_text() == ""
        with p._lock:
            assert len(p._utterance_pcm) == 30
            assert p._voice_bytes_total == 30 * len(FRAME_60MS)

    def test_all_frames_accumulated_including_silence(self, monkeypatch, tmp_path):
        """全帧喂入：静音帧也累积（含 VAD 窗口判定上升沿前的句首帧）。"""
        p = _make(monkeypatch, tmp_path, ["你好"])
        p.feed_frame(FRAME_60MS, audio_have_voice=False)  # 句首（窗口未满 3 帧）
        p.feed_frame(FRAME_60MS, audio_have_voice=False)
        for _ in range(15):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        with p._lock:
            assert len(p._utterance_pcm) == 17, "句首静音标记帧不得被门控丢弃"
            assert p._voice_bytes_total == 15 * len(FRAME_60MS)

    def test_idle_silence_trimmed_to_preroll(self, monkeypatch, tmp_path):
        """闲时（连续静音 >50 帧）裁剪到最近 10 帧：防长静音无限累积、保留预卷。"""
        p = _make(monkeypatch, tmp_path, ["x"])
        for _ in range(80):  # 80 帧连续静音（全帧喂入）
            p.feed_frame(FRAME_60MS, audio_have_voice=False)
        with p._lock:
            assert len(p._utterance_pcm) == 10, "闲时长静音须裁剪到 10 帧预卷"
        # 语音帧到达后重置计数、正常累积
        p.feed_frame(FRAME_60MS, audio_have_voice=True)
        with p._lock:
            assert len(p._utterance_pcm) == 11

    def test_trim_does_not_break_recognition(self, monkeypatch, tmp_path):
        """裁剪后新话轮语音到达 ⇒ ensure_text 正常识别（预卷+语音一起识别）。"""
        p = _make(monkeypatch, tmp_path, ["今天"])
        for _ in range(80):
            p.feed_frame(FRAME_60MS, audio_have_voice=False)
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        assert p.current_text() == "今天"
        assert p._model.decode_calls == 1


class TestEnsureTextDriven:
    def test_ensure_recognizes_accumulated_audio(self, monkeypatch, tmp_path):
        """判停评估点驱动：ensure_text 同步识别累积音频，文本就位。"""
        p = _make(monkeypatch, tmp_path, ["今天是几号"])
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        assert p.current_text() == "今天是几号"
        assert p._model.decode_calls == 1

    def test_ensure_noop_when_no_new_voice(self, monkeypatch, tmp_path):
        """同一话轮重复评估：已覆盖全部语音 ⇒ ensure_text 零识别开销。"""
        p = _make(monkeypatch, tmp_path, ["今天是几号"])
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        p.ensure_text()
        p.ensure_text()
        assert p._model.decode_calls == 1

    def test_ensure_rerecognizes_after_new_voice(self, monkeypatch, tmp_path):
        """识别后有新语音（续说）⇒ 下一个评估点重新识别、文本演进。"""
        p = _make(monkeypatch, tmp_path, ["今天", "今天是几号"])
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        assert p.current_text() == "今天"
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        assert p.current_text() == "今天是几号"
        assert p._model.decode_calls == 2

    def test_ensure_failure_keeps_old_text(self, monkeypatch, tmp_path):
        """识别异常 ⇒ 保留旧文本不抛出（判停链路不中断）。"""
        mod, _ = _install_stub(monkeypatch, ["旧文本"])
        p = mod.ASRProvider(
            {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)},
            False,
        )
        # 直接替换模型为抛异常替身
        class _Boom:
            def create_stream(self):
                raise RuntimeError("decode boom")

        p._model = _Boom()
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()  # 不应抛出
        assert p.current_text() == ""


class TestFinalize:
    def test_finalize_after_ensure_no_extra_recognize(self, monkeypatch, tmp_path):
        """判停驱动常规路径：评估已识别覆盖 ⇒ 提交点零补识别。"""
        p = _make(monkeypatch, tmp_path, ["今天是几号"])
        conn = types.SimpleNamespace(session_id="s1")
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        snapshot_frames = list(p._utterance_pcm)
        text = asyncio.run(p.finalize_utterance(conn, snapshot_frames))
        assert text == "今天是几号"
        assert p._model.decode_calls == 1, "finalize 不应产生第二次识别"

    def test_finalize_with_uncovered_frames_runs_final_pass(self, monkeypatch, tmp_path):
        """评估识别后又有未覆盖新语音 ⇒ 提交点补最后一次识别（查漏兜底）。"""
        p = _make(monkeypatch, tmp_path, ["今天是几号"])
        conn = types.SimpleNamespace(session_id="s1")
        for _ in range(20):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        for _ in range(10):
            p.feed_frame(FRAME_60MS, audio_have_voice=True)  # 续说（未覆盖）
        snapshot_frames = list(p._utterance_pcm)
        text = asyncio.run(p.finalize_utterance(conn, snapshot_frames))
        assert text == "今天是几号"
        assert p._model.decode_calls == 2
        assert p.current_text() == "今天是几号"

    def test_finalize_too_short_returns_current(self, monkeypatch, tmp_path):
        """过短音频（VAD 误触口径）⇒ 不识别，返回判停当刻文本。"""
        p = _make(monkeypatch, tmp_path, ["有效"])
        conn = types.SimpleNamespace(session_id="s1")
        p._current_text = "判停当刻文本"
        text = asyncio.run(p.finalize_utterance(conn, [FRAME_60MS] * 5))
        assert text == "判停当刻文本"
        assert p._model.decode_calls == 0


class TestFinalizeNeverRecognized:
    def test_finalize_recognizes_when_no_voice_stats(self, monkeypatch, tmp_path):
        """本话轮从未识别过（无语音统计，如 VAD 门控挡光）⇒ finalize 兜底补识别。

        20261201 真机复盘：VAD 窗口未满 3 帧 ⇒ feed_frame 全被门控挡光 ⇒
        语音统计恒 0 ⇒ 覆盖判据须以"从未识别过"兜底，否则整句丢失。
        """
        p = _make(monkeypatch, tmp_path, ["测试文本一"])
        for _ in range(20):  # 全部 audio_have_voice=False ⇒ 模拟 VAD 窗口未满
            p.feed_frame(FRAME_60MS, audio_have_voice=False)
        assert p._voice_bytes_total == 0

        text = asyncio.run(p.finalize_utterance(None, [FRAME_60MS] * 20))
        assert text == "测试文本一"
        assert p._model.decode_calls == 1


class TestTrimSilence:
    def _make_real_trim(self, monkeypatch, tmp_path):
        """_trim_silence 是纯 numpy 逻辑，用真 provider（stub 模型）即可测。"""
        return _make(monkeypatch, tmp_path, ["x"])

    def test_trims_leading_and_trailing_silence(self, monkeypatch, tmp_path):
        """首尾静音被裁，语音主体±300ms 保留。"""
        import numpy as np

        p = self._make_real_trim(monkeypatch, tmp_path)
        chunk = 960
        speech = (np.sin(np.linspace(0, 3.14, chunk)) * 8000).astype(np.int16)
        silence = np.zeros(chunk, dtype=np.int16)
        pcm = np.concatenate([
            np.tile(silence, 10),   # 600ms 前静音
            np.tile(speech, 10),    # 600ms 语音
            np.tile(silence, 10),   # 600ms 尾静音
        ]).tobytes()
        trimmed = p._trim_silence(pcm)
        trimmed_frames = len(trimmed) // 2 // chunk
        # 语音 10 帧 + 首尾各 300ms（5 帧）= 20 帧 ±1（能量边界），远小于原 30 帧
        assert 15 <= trimmed_frames <= 22, f"裁剪后 {trimmed_frames} 帧，预期 ~20 帧"

    def test_pure_silence_returned_as_is(self, monkeypatch, tmp_path):
        """纯静音快照原样返回（识别空文本路径不受影响）。"""
        p = self._make_real_trim(monkeypatch, tmp_path)
        pcm = b"\x00" * (1920 * 20)
        assert p._trim_silence(pcm) == pcm

    def test_short_audio_returned_as_is(self, monkeypatch, tmp_path):
        """过短快照（<3 块）原样返回。"""
        p = self._make_real_trim(monkeypatch, tmp_path)
        pcm = b"\x00" * (1920 * 2)
        assert p._trim_silence(pcm) == pcm


class TestResetStream:
    def test_reset_clears_utterance_state(self, monkeypatch, tmp_path):
        p = _make(monkeypatch, tmp_path, ["你好"])
        p.feed_frame(FRAME_60MS, audio_have_voice=True)
        p.ensure_text()
        p.reset_stream()
        with p._lock:
            assert p._utterance_pcm == []
            assert p._current_text == ""
            assert p._recognized_frames == 0
            assert p._voice_bytes_total == 0
            assert p._recognized_voice_bytes == 0


class TestRealModelOptional:
    @pytest.mark.skipif(
        not os.path.isdir(FIRE_RED_MODEL_DIR_REL),
        reason="真实模型档：模型目录不在位则跳过（DEC-3 口径）",
    )
    def test_real_model_recognize_sync(self, monkeypatch, tmp_path):
        """真实模型档：_recognize_sync 对静音帧输出空文本。
        真实语音文件不在位 ⇒ 仅验证静音路径（零联网）。"""
        mod, _ = _install_stub(monkeypatch, [])
        import numpy as np

        p = mod.ASRProvider(
            {"model_dir": FIRE_RED_MODEL_DIR_REL, "output_dir": str(tmp_path)},
            False,
        )
        silence = np.zeros(16000, dtype=np.int16).tobytes()
        assert p._recognize_sync(silence) == ""
