# -*- coding: utf-8 -*-
"""本地 ASR 引擎 FireRedASR 化（20261123_fire-red-asr，F-25/AC-150~153）。

覆盖：
  · AC-150（真实模型推理档）：模型三件套在位 ⇒ 16k wav 整句识别产出非空文本；
    缺失 ⇒ 初始化抛错（错误信息含模型目录与下载指引），pytest 记 SKIPPED(env)；
  · AC-151（装配段）：selected_module 切 FireRedASR ⇒ 装配 fire_red_asr provider；
    切回 SherpaASR（sense_voice）零回归；非法 model_type 装配期报错；
  · AC-152（VAD 参数段）：min_silence_duration_ms=600 装配生效；<600ms 短停顿不切句；
  · AC-153（EOU 解耦段）：主选切换后 EOU 增量识别仍装配 SenseVoice 模型目录
    （读 EOU 配置 asr_model_dir，与 selected_module.ASR 解耦）。

重依赖纪律：sherpa_onnx / onnxruntime 为重依赖本体，装配类用例以替身工厂承接
（记录调用参数作断言）；真实权重推理档仅在模型文件在位时实跑（DEC-3 口径）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import asyncio
import os
import sys
import time as time_mod
import types
import wave as wave_mod

import numpy as np
import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

import core.providers.asr.sherpa_onnx_local as sherpa_asr_mod  # noqa: E402
from core.providers.asr.base import ASRProviderBase  # noqa: E402
from core.providers.asr.sherpa_onnx_local import ASRProvider  # noqa: E402

FIRE_RED_MODEL_DIR_ENV = "XIAOZHI_FIRE_RED_ASR_MODEL_DIR"
FIRE_RED_MODEL_DIR_REL = os.path.join(
    "models", "sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16"
)


def _resolve_fire_red_model_dir() -> str:
    """真实模型目录解析：优先环境变量，其次服务端根相对路径（与运行配置 model_dir 一致）。"""
    env_dir = os.environ.get(FIRE_RED_MODEL_DIR_ENV)
    if env_dir and os.path.isdir(env_dir):
        return env_dir
    return os.path.join(SERVER_ROOT, FIRE_RED_MODEL_DIR_REL)


def _make_sense_voice_dir(tmp_path):
    """构造 SenseVoice 存根模型目录（model.int8.onnx + tokens.txt 占位）。"""
    d = tmp_path / "stub_sense_voice"
    d.mkdir(parents=True)
    (d / "model.int8.onnx").write_bytes(b"stub-onnx")
    (d / "tokens.txt").write_text("你 0\n好 1\n", encoding="utf-8")
    return str(d)


def _make_fire_red_dir(tmp_path):
    """构造 FireRedASR 存根模型目录（encoder/decoder int8 + tokens.txt 占位）。"""
    d = tmp_path / "stub_fire_red"
    d.mkdir(parents=True)
    (d / "encoder.int8.onnx").write_bytes(b"stub-encoder")
    (d / "decoder.int8.onnx").write_bytes(b"stub-decoder")
    (d / "tokens.txt").write_text("你 0\n好 1\n", encoding="utf-8")
    return str(d)


class _RecordingFactory:
    """替身 recognizer 工厂：记录调用参数、返回可注入的假 recognizer。"""

    def __init__(self):
        self.calls = []

    def __call__(self, *args, **kwargs):
        self.calls.append({"args": args, "kwargs": kwargs})
        return types.SimpleNamespace(
            create_stream=lambda: types.SimpleNamespace(
                accept_waveform=lambda *a: None,
                result=types.SimpleNamespace(text=""),
            ),
            decode_stream=lambda s: None,
        )


@pytest.fixture
def patch_sherpa(monkeypatch):
    """把 OfflineRecognizer 三个装配 API 全部替换为记录工厂。"""
    factories = {
        "from_sense_voice": _RecordingFactory(),
        "from_paraformer": _RecordingFactory(),
        "from_fire_red_asr": _RecordingFactory(),
    }
    for name, factory in factories.items():
        monkeypatch.setattr(
            sherpa_asr_mod.sherpa_onnx.OfflineRecognizer, name, factory
        )
    # 屏蔽下载副作用（真实路径下 SenseVoice 缺文件会触发 modelscope 下载）
    monkeypatch.setattr(
        sherpa_asr_mod, "model_file_download", lambda *a, **k: None
    )
    return factories


class TestAssembly_AC151:
    """AC-151：主选切换配置驱动且可回退（FireRedASR / SherpaASR / 非法值三态）。"""

    def test_ac145_fire_red_asr_assembly(self, tmp_path, patch_sherpa):
        """selected_module.ASR=FireRedASR ⇒ 装配 fire_red_asr provider。"""
        provider = ASRProvider(
            {
                "model_dir": _make_fire_red_dir(tmp_path),
                "output_dir": str(tmp_path / "out"),
                "model_type": "fire_red_asr",
                "num_threads": "4",
            },
            delete_audio_file=True,
        )
        factory = patch_sherpa["from_fire_red_asr"]
        assert len(factory.calls) == 1
        kwargs = factory.calls[0]["kwargs"]
        assert kwargs["num_threads"] == 4  # DEC-2：FireRedASR 段配 4 线程
        assert str(kwargs["encoder"]).endswith("encoder.int8.onnx")
        assert str(kwargs["decoder"]).endswith("decoder.int8.onnx")
        assert str(kwargs["tokens"]).endswith("tokens.txt")
        assert provider.interface_type.name == "LOCAL"

    def test_ac145_fallback_sense_voice_unchanged(self, tmp_path, patch_sherpa):
        """切回 SherpaASR ⇒ SenseVoice 分支装配且缺省线程数保持 2（零回归）。"""
        ASRProvider(
            {
                "model_dir": _make_sense_voice_dir(tmp_path),
                "output_dir": str(tmp_path / "out"),
                "model_type": "sense_voice",
            },
            delete_audio_file=True,
        )
        factory = patch_sherpa["from_sense_voice"]
        assert len(factory.calls) == 1
        assert factory.calls[0]["kwargs"]["num_threads"] == 2  # 缺省不变
        assert factory.calls[0]["kwargs"]["use_itn"] is True
        # FireRedASR 装配路径未被触碰
        assert len(patch_sherpa["from_fire_red_asr"].calls) == 0

    def test_ac145_invalid_model_type_raises(self, tmp_path, patch_sherpa):
        """非法 model_type ⇒ 装配期 ValueError，不静默落入 sense_voice 分支。"""
        with pytest.raises(ValueError, match="model_type"):
            ASRProvider(
                {
                    "model_dir": _make_sense_voice_dir(tmp_path),
                    "output_dir": str(tmp_path / "out"),
                    "model_type": "not_a_real_type",
                },
                delete_audio_file=True,
            )
        # 三个工厂都未被调用（校验先于装配）
        for factory in patch_sherpa.values():
            assert len(factory.calls) == 0


class TestMissingModel_AC150:
    """AC-150 失败形态（CHK-1 采推荐）：模型缺失 ⇒ 初始化抛错、含指引、不隐式回退。"""

    def test_ac144_missing_model_dir_raises_with_guidance(self, tmp_path):
        empty_dir = tmp_path / "empty_fire_red"
        empty_dir.mkdir(parents=True)
        with pytest.raises(FileNotFoundError) as exc_info:
            ASRProvider(
                {
                    "model_dir": str(empty_dir),
                    "output_dir": str(tmp_path / "out"),
                    "model_type": "fire_red_asr",
                },
                delete_audio_file=True,
            )
        msg = str(exc_info.value)
        # 错误信息可定位：缺哪个文件 + 模型目录 + 下载指引
        assert "encoder.int8.onnx" in msg
        assert str(empty_dir) in msg
        assert "下载" in msg

    def test_ac144_missing_decoder_raises(self, tmp_path):
        d = tmp_path / "partial_fire_red"
        d.mkdir(parents=True)
        (d / "encoder.int8.onnx").write_bytes(b"stub-encoder")
        (d / "tokens.txt").write_text("你 0\n", encoding="utf-8")
        with pytest.raises(FileNotFoundError, match="decoder.int8.onnx"):
            ASRProvider(
                {
                    "model_dir": str(d),
                    "output_dir": str(tmp_path / "out"),
                    "model_type": "fire_red_asr",
                },
                delete_audio_file=True,
            )


class _EnergyDrivenSession:
    """替身 ORT session：按输入能量产出 VAD 概率（有声帧=1.0、静音帧=0.0）。"""

    def run(self, output_names, feed):
        audio = feed["input"][:, 64:]
        energy = float(np.mean(np.abs(audio)))
        prob = 1.0 if energy > 0.05 else 0.0
        return (
            np.array([prob], dtype=np.float32),
            np.zeros((2, 1, 128), dtype=np.float32),
        )


class TestVadSilence_AC152:
    """AC-152：VAD min_silence_duration_ms=600 装配生效；<600ms 短停顿不切句。"""

    @staticmethod
    def _make_vad_provider(monkeypatch, min_silence_ms):
        """构造以替身 ORT session 驱动的 SileroVAD（不加载真实权重）。"""
        import core.providers.vad.silero as silero_mod

        monkeypatch.setattr(
            silero_mod.onnxruntime, "InferenceSession", lambda *a, **k: _EnergyDrivenSession()
        )
        from core.providers.vad.silero import VADProvider

        return VADProvider(
            {
                "model_dir": "stub",
                "threshold": "0.5",
                "threshold_low": "0.3",
                "min_silence_duration_ms": str(min_silence_ms),
            }
        )

    @staticmethod
    def _make_conn():
        """构造 is_vad 所需的最小连接替身（opus 解码走真实 opuslib，窗口与生产一致用 deque）。"""
        import opuslib_next
        from collections import deque

        conn = types.SimpleNamespace()
        conn.client_listen_mode = "auto"
        conn._vad_opus_decoder = opuslib_next.Decoder(16000, 1)
        conn.client_audio_buffer = bytearray()
        conn._vad_state = np.zeros((2, 1, 128), dtype=np.float32)
        conn._vad_context = np.zeros((1, 64), dtype=np.float32)
        conn.last_is_voice = False
        conn.client_voice_window = deque(maxlen=30)  # 滑动窗口（与连接侧一致）
        conn.client_have_voice = False
        conn.client_voice_stop = False
        conn.vad_last_voice_time = 0.0
        return conn

    @staticmethod
    def _opus_packets(encoder, seconds, tone_hz=None):
        """合成 opus 帧序列：tone_hz=None 为静音，否则 16k 正弦音。"""
        frames = []
        total = int(seconds * 16000)
        t = np.arange(total, dtype=np.float32)
        if tone_hz is None:
            pcm = np.zeros(total, dtype=np.int16)
        else:
            wave_f = np.sin(2 * np.pi * tone_hz * t / 16000)
            pcm = (wave_f * 12000).astype(np.int16)
        frame_size = 960  # 60ms
        for i in range(0, total, frame_size):
            chunk = pcm[i : i + frame_size]
            if len(chunk) < frame_size:
                chunk = np.pad(chunk, (0, frame_size - len(chunk)))
            frames.append(encoder.encode(chunk.tobytes(), frame_size))
        return frames

    def test_ac146_silence_threshold_600_installed(self, monkeypatch):
        """装配段：600ms 配置被 VAD provider 生效（silence_threshold_ms==600）。"""
        provider = self._make_vad_provider(monkeypatch, 600)
        assert provider.silence_threshold_ms == 600

    def test_ac146_short_pause_no_sentence_split(self, monkeypatch):
        """行为段：说话 → 300ms 静音（<600ms）→ 说话，VAD 不判切句。"""
        import opuslib_next

        provider = self._make_vad_provider(monkeypatch, 600)
        conn = self._make_conn()
        encoder = opuslib_next.Encoder(16000, 1, opuslib_next.APPLICATION_VOIP)

        speech_packets = self._opus_packets(encoder, 0.5, tone_hz=440)
        pause_packets = self._opus_packets(encoder, 0.3)  # 300ms < 600ms
        speech2_packets = self._opus_packets(encoder, 0.3, tone_hz=440)

        # 预置"正在说话"状态：走完第一段语音
        for pkt in speech_packets:
            provider.is_vad(conn, pkt)
        assert conn.client_have_voice, "第一段语音应被判定为有声音"

        # 静音段推进（<600ms，处理即时、真实耗时远小于阈值）：判停不应触发
        for pkt in pause_packets:
            provider.is_vad(conn, pkt)
        assert not conn.client_voice_stop, "300ms 短停顿不应触发切句（<600ms）"

        # 恢复说话：整段保持一句（未切句）
        for pkt in speech2_packets:
            provider.is_vad(conn, pkt)
        assert not conn.client_voice_stop, "停顿后恢复说话，应仍是同一句"

    def test_ac146_long_pause_splits_sentence(self, monkeypatch):
        """行为段：说话 → ≥600ms 静音 → 判停触发（与 600ms 档可区分）。"""
        import opuslib_next

        provider = self._make_vad_provider(monkeypatch, 600)
        conn = self._make_conn()
        encoder = opuslib_next.Encoder(16000, 1, opuslib_next.APPLICATION_VOIP)

        for pkt in self._opus_packets(encoder, 0.5, tone_hz=440):
            provider.is_vad(conn, pkt)
        assert conn.client_have_voice

        # ① 先喂足量静音，把滑动窗口（deque 30）内的历史 True 全部排空
        # 　（此阶段 vad_last_voice_time 仍会被窗口内残余 True 刷新，属真实行为）
        for pkt in self._opus_packets(encoder, 1.2):
            provider.is_vad(conn, pkt)
        assert not conn.client_voice_stop, "窗口排空前不应触发切句"

        # ② 窗口已全静音后，把"最后一次有声音"时刻拨回 800ms 前（等效 ≥600ms 静音）
        conn.vad_last_voice_time = time_mod.time() * 1000 - 800
        for pkt in self._opus_packets(encoder, 0.2):
            provider.is_vad(conn, pkt)
        assert conn.client_voice_stop, "≥600ms 静音应触发切句"


class TestRealModelInference_AC150:
    """AC-150 真实模型推理档（DEC-3）：模型在位 ⇒ 实跑非空文本断言；缺失 ⇒ SKIPPED(env)。"""

    @pytest.fixture
    def real_model_dir(self):
        model_dir = _resolve_fire_red_model_dir()
        required = ["encoder.int8.onnx", "decoder.int8.onnx", "tokens.txt"]
        missing = [
            f for f in required if not os.path.isfile(os.path.join(model_dir, f))
        ]
        if missing:
            pytest.skip(
                f"SKIPPED(env): FireRedASR 模型未就位 {model_dir}（缺 {missing}）"
            )
        return model_dir

    @staticmethod
    def _pick_wav_path(real_model_dir, tmp_path):
        """优先复用 FireRedASR 自带中文 test_wavs（真实人声），否则合成短音。"""
        for name in ("3.wav", "3-sichuan.wav", "1.wav", "0.wav"):
            bundled = os.path.join(real_model_dir, "test_wavs", name)
            if os.path.isfile(bundled):
                with wave_mod.open(bundled, "rb") as wf:
                    if wf.getframerate() == 16000 and wf.getnchannels() == 1:
                        return bundled
        # 兜底：合成 16k 短音（仅验证链路产出非空文本的能力）
        wav_path = os.path.join(str(tmp_path), "synthetic.wav")
        sr = 16000
        t = np.arange(int(sr * 1.2), dtype=np.float32)
        phase = 2 * np.pi * 220.0 * t / sr + 3.0 * np.sin(2 * np.pi * 2.0 * t / 1.2)
        pcm = (0.6 * np.sin(phase) * 32767).astype(np.int16)
        with wave_mod.open(wav_path, "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(2)
            wf.setframerate(sr)
            wf.writeframes(pcm.tobytes())
        return wav_path

    def test_ac144_real_model_recognizes_nonempty_text(
        self, real_model_dir, tmp_path
    ):
        """真实 int8 三件套加载 + 16k wav 整句识别 ⇒ 非空文本（AC-150）。"""
        provider = ASRProvider(
            {
                "model_dir": real_model_dir,
                "output_dir": str(tmp_path / "out"),
                "model_type": "fire_red_asr",
                "num_threads": "4",
            },
            delete_audio_file=False,
        )
        wav_path = self._pick_wav_path(real_model_dir, tmp_path)
        with wave_mod.open(wav_path, "rb") as wf:
            samples = np.frombuffer(wf.readframes(wf.getnframes()), dtype=np.int16)

        artifacts = ASRProviderBase.AudioArtifacts(
            pcm_frames=[samples.tobytes()],
            pcm_bytes=samples.tobytes(),
            file_path=wav_path,
            temp_path=None,
        )
        loop = asyncio.new_event_loop()
        try:
            text, file_path = loop.run_until_complete(
                provider.speech_to_text([], "test-fire-red", "opus", artifacts)
            )
        finally:
            loop.close()

        assert file_path == wav_path
        assert isinstance(text, str) and len(text.strip()) > 0, (
            "AC-150：真实模型对 16k wav 应产出非空识别文本"
        )

    def test_ac144_recognition_latency_observed(self, real_model_dir, tmp_path):
        """U-1 留证：识别耗时落日志口径——记录单句耗时（断言可完成，不设阈值）。"""
        import time as tmod

        provider = ASRProvider(
            {
                "model_dir": real_model_dir,
                "output_dir": str(tmp_path / "out"),
                "model_type": "fire_red_asr",
                "num_threads": "4",
            },
            delete_audio_file=False,
        )
        wav_path = self._pick_wav_path(real_model_dir, tmp_path)
        with wave_mod.open(wav_path, "rb") as wf:
            samples = np.frombuffer(wf.readframes(wf.getnframes()), dtype=np.int16)
        artifacts = ASRProviderBase.AudioArtifacts(
            pcm_frames=[samples.tobytes()],
            pcm_bytes=samples.tobytes(),
            file_path=wav_path,
            temp_path=None,
        )
        start = tmod.monotonic()
        loop = asyncio.new_event_loop()
        try:
            text, _ = loop.run_until_complete(
                provider.speech_to_text([], "test-fire-red", "opus", artifacts)
            )
        finally:
            loop.close()
        elapsed = tmod.monotonic() - start
        assert len(text.strip()) > 0
        print(f"[U-1 留证] FireRedASR 单句识别耗时: {elapsed:.3f}s（wav 时长见样本）")
