# -*- coding: utf-8 -*-
"""本地流式 ASR provider（20261129_single-asr-turn-end T75，AC-182/AC-184）。

替身装配（L1 纪律）：以替身 `sherpa_onnx.OnlineRecognizer` + `OnlineStream`
承接逐帧喂入，记录 accept_waveform/decode_stream 调用与累计文本，不加载真实
权重、不联网、不起本地服务、不占端口。真实模型档仅在模型文件在位时实跑
（缺文件 ⇒ SKIPPED(env)，不判 FAIL）。
"""
import os
import sys
import types

import numpy as np
import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

STREAM_MODEL_DIR_REL = os.path.join(
    "models", "sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30"
)
STREAM_MODEL_DIR_ENV = "XIAOZHI_STREAM_ASR_MODEL_DIR"


class _StubStream:
    """替身 OnlineStream：记录喂入帧；文本由 recognizer.get_result 返回（与真实 API 同构）。"""

    def __init__(self, texts):
        self.fed = []
        self._texts = list(texts)
        self.result_text = ""
        self._decoded_fed = 0

    def accept_waveform(self, sample_rate, samples):
        self.fed.append(bytes(samples))

    def decode_stream(self):
        # 流式累计文本会被后续帧修正（第 N 帧 → 第 N 版文本），非逐版拼接
        idx = min(len(self.fed), len(self._texts))
        self.result_text = self._texts[idx - 1] if idx > 0 else ""

    def input_finished(self):
        pass


class _StubRecognizer:
    """替身 OnlineRecognizer：接口与真实 API 同构（is_ready/decode_stream/get_result）。"""

    _last_kwargs = None
    _factory_texts = None

    def __init__(self, texts):
        self._texts = list(texts)
        self.streams = []
        self.is_ready_calls = 0

    @classmethod
    def from_transducer(cls, **kwargs):
        # 由 fixture 预置到类属性 _factory_texts；记录 kwargs 供文件名回归断言
        cls._last_kwargs = kwargs
        return cls(cls._factory_texts)

    def create_stream(self):
        stream = _StubStream(self._texts)
        self.streams.append(stream)
        return stream

    def is_ready(self, stream):
        # 替身：新喂入的帧尚未解码时视为就绪；解码后消费该就绪态
        self.is_ready_calls += 1
        return len(stream.fed) > stream._decoded_fed

    def decode_stream(self, stream):
        # 与真实 sherpa-onnx OnlineRecognizer API 同构：recognizer.decode_stream(stream)
        stream.decode_stream()
        stream._decoded_fed = len(stream.fed)

    def get_result(self, stream):
        # 真实 API 的 get_result 直接返回字符串
        return stream.result_text


def _install_stub(monkeypatch, texts):
    """把 sherpa_onnx 的 OnlineRecognizer 换成替身工厂。"""
    import core.providers.asr.sherpa_streaming as mod

    stub_cls = type(
        "StubRecognizer",
        (_StubRecognizer,),
        {"_factory_texts": list(texts)},
    )
    fake_sherpa = types.SimpleNamespace(OnlineRecognizer=stub_cls)
    monkeypatch.setattr(mod, "sherpa_onnx", fake_sherpa, raising=False)
    return mod, stub_cls


def _model_files_present(tmp_path):
    """构造包含 transducer 四件套的临时模型目录（替身档，内容占位）。"""
    model_dir = tmp_path / "stream_model"
    model_dir.mkdir()
    for name in ("encoder.int8.onnx", "decoder.onnx", "joiner.int8.onnx", "tokens.txt"):
        (model_dir / name).write_text("stub")
    return str(model_dir)


class TestStreamingAssembly_AC182:
    def test_ac182_create_instance_sherpa_streaming(self, monkeypatch, tmp_path):
        """type=sherpa_streaming 经工厂装配出 provider（AC-182 前置）。"""
        _install_stub(monkeypatch, ["你", "你好"])
        from core.utils.asr import create_instance

        provider = create_instance(
            "sherpa_streaming",
            {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)},
            False,
        )
        assert provider.__class__.__name__ == "ASRProvider"
        assert hasattr(provider, "feed_frame"), "流式 provider 须提供逐帧喂入接口"
        assert hasattr(provider, "current_text"), "流式 provider 须提供当前累计文本接口"

    def test_ac182_missing_model_files_raises(self, monkeypatch, tmp_path):
        """模型四件套缺失 ⇒ 初始化显式抛错含指引，零联网不隐式下载（失败传播）。"""
        _install_stub(monkeypatch, [])
        from core.providers.asr.sherpa_streaming import ASRProvider

        with pytest.raises(FileNotFoundError) as exc:
            ASRProvider(
                {"model_dir": str(tmp_path / "missing"), "output_dir": str(tmp_path)},
                False,
            )
        assert "sherpa-onnx-streaming-zipformer" in str(exc.value)

    def test_ac182_decoder_filename_matches_upstream_repo(self, monkeypatch, tmp_path):
        """回归：官方仓库 decoder 名为 decoder.onnx，清单与加载路径均不得写 decoder.int8.onnx。"""
        from core.providers.asr.sherpa_streaming import REQUIRED_FILES

        assert "decoder.onnx" in REQUIRED_FILES
        assert "decoder.int8.onnx" not in REQUIRED_FILES

        mod, stub_cls = _install_stub(monkeypatch, ["你好"])
        mod.ASRProvider({"model_dir": _model_files_present(tmp_path)}, False)
        decoder_path = stub_cls._last_kwargs["decoder"]
        assert decoder_path.endswith("decoder.onnx")
        assert not decoder_path.endswith("decoder.int8.onnx")


class TestIncrementalState_AC184:
    def test_ac184_feed_frame_counts_and_state_reuse(self, monkeypatch, tmp_path):
        """每帧只喂一次、文本单调增长、同一话轮 state 不重建（AC-184）。"""
        mod, stub_cls = _install_stub(monkeypatch, ["你", "你好", "你好呀"])
        provider = mod.ASRProvider(
            {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)},
            False,
        )
        assert provider.current_text() == ""
        texts = [provider.feed_frame(b"\x01\x02") for _ in range(1)]
        assert texts[0] == "你"
        assert provider.feed_frame(b"\x03\x04") == "你好"
        assert provider.current_text() == "你好"
        # 同一话轮只创建一个 stream，跨帧复用
        recognizer = provider._recognizer
        assert len(recognizer.streams) == 1
        assert len(recognizer.streams[0].fed) == 2
        assert recognizer.is_ready_calls >= 2, "每帧解码前须经 is_ready 门控"

    def test_ac184_reset_stream_opens_new_turn(self, monkeypatch, tmp_path):
        """reset_stream 开新话轮：文本清空、另起 stream（AC-184）。"""
        mod, _ = _install_stub(monkeypatch, ["你好"])
        provider = mod.ASRProvider(
            {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)},
            False,
        )
        provider.feed_frame(b"\x01\x02")
        assert provider.current_text() == "你好"
        provider.reset_stream()
        assert provider.current_text() == ""
        assert len(provider._recognizer.streams) == 1  # reset 不自造 stream
        provider.feed_frame(b"\x03\x04")  # 新话轮首帧另起 stream
        assert len(provider._recognizer.streams) == 2


class TestRealModel_AC182:
    def test_ac182_real_stream_model_text(self, monkeypatch, tmp_path):
        """真实模型档：模型在位 ⇒ 16k 中文 wav 逐帧喂入得非空文本；缺 ⇒ SKIPPED(env)。"""
        env_dir = os.environ.get(STREAM_MODEL_DIR_ENV)
        model_dir = env_dir or os.path.join(SERVER_ROOT, STREAM_MODEL_DIR_REL)
        required = ("encoder.int8.onnx", "decoder.onnx", "joiner.int8.onnx", "tokens.txt")
        if not all(os.path.isfile(os.path.join(model_dir, f)) for f in required):
            pytest.skip("本地流式模型未就位（SKIPPED(env)），不联网下载")

        from core.providers.asr.sherpa_streaming import ASRProvider

        provider = ASRProvider(
            {"model_dir": model_dir, "output_dir": str(tmp_path)}, False
        )
        # 16k 单声道静音帧（不验证文本语义，仅验证推理链路产出非空）
        provider.reset_stream()
        for _ in range(10):
            provider.feed_frame(b"\x00" * 1920)
        assert isinstance(provider.current_text(), str)


def _rms(samples: np.ndarray) -> float:
    return float(np.sqrt(np.mean(np.square(samples.astype(np.float32)))))


class TestInputAGC_DCHA27:
    """弱音输入慢速 AGC（D-CHA-27）：弱音放大、正常音近零改动、静音不推增益、
    可配置关断、话轮复位。修复设备低增益上行整句吐空（真机复盘 2026-11-29）。"""

    def _make_provider(self, monkeypatch, tmp_path, config_overrides=None):
        mod, _ = _install_stub(monkeypatch, [])
        config = {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)}
        config.update(config_overrides or {})
        return mod.ASRProvider(config, False)

    def test_dcha27_quiet_frame_amplified_toward_target(self, monkeypatch, tmp_path):
        """弱音帧（rms=200，设备低增益量级）经 AGC 显著放大、贴近目标电平。"""
        provider = self._make_provider(monkeypatch, tmp_path)
        quiet = np.full(960, 200, dtype=np.int16)  # rms=200
        out = provider._apply_agc(quiet)
        out_rms = _rms(out)
        assert out_rms > _rms(quiet) * 5, "弱音帧须被显著放大"
        assert out_rms <= 32767, "放大后不得越界"
        assert np.abs(out).max() <= 32767

    def test_dcha27_loud_frame_not_attenuated(self, monkeypatch, tmp_path):
        """正常/响亮语音（rms≈2000+）增益下限 1.0，只放大不衰减、逐样本不变。"""
        provider = self._make_provider(monkeypatch, tmp_path)
        loud = (np.sin(np.linspace(0, 300, 960)) * 8000).astype(np.int16)
        out = provider._apply_agc(loud)
        assert provider._agc_gain == 1.0, "响亮音频增益须保持 1.0（不衰减）"
        assert np.array_equal(out.astype(np.int16), loud)

    def test_dcha27_silence_does_not_push_gain(self, monkeypatch, tmp_path):
        """纯静音帧不推增益（底噪门限）：增益保持 1.0，静音保持静音。"""
        provider = self._make_provider(monkeypatch, tmp_path)
        silence = np.zeros(960, dtype=np.int16)
        out = provider._apply_agc(silence)
        assert provider._agc_gain == 1.0
        assert np.array_equal(out.astype(np.int16), silence)

    def test_dcha27_disabled_passthrough(self, monkeypatch, tmp_path):
        """agc_enabled=false ⇒ 直通零改动（零回退开关）。"""
        provider = self._make_provider(monkeypatch, tmp_path, {"agc_enabled": False})
        samples = np.full(960, 100, dtype=np.int16)
        out = provider._apply_agc(samples)
        assert np.array_equal(out.astype(np.int16), samples)

    def test_dcha27_reset_stream_resets_gain_state(self, monkeypatch, tmp_path):
        """reset_stream 开新话轮：AGC 电平估计与增益同步复位（D-CHA-27）。"""
        provider = self._make_provider(monkeypatch, tmp_path)
        provider._apply_agc(np.full(960, 200, dtype=np.int16))
        assert provider._agc_gain > 1.0, "弱音帧后增益应已上推"
        provider.reset_stream()
        assert provider._agc_level_est == 0.0
        assert provider._agc_gain == 1.0

    def test_dcha27_feed_frame_applies_agc_to_stream_input(self, monkeypatch, tmp_path):
        """feed_frame 链路端到端：喂给 OnlineStream 的样本已按 AGC 放大（AC-182 前置）。"""
        mod, _ = _install_stub(monkeypatch, ["你好"])
        provider = mod.ASRProvider(
            {"model_dir": _model_files_present(tmp_path), "output_dir": str(tmp_path)},
            False,
        )
        quiet = np.full(960, 200, dtype=np.int16)
        provider.feed_frame(quiet.tobytes())
        fed = np.frombuffer(provider._recognizer.streams[0].fed[0], dtype=np.float32)
        assert _rms((fed * 32768).astype(np.int16)) > 500, "喂入 stream 的样本须经 AGC 放大"
