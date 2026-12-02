import os
import sys
import types

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if ROOT not in sys.path:
    sys.path.insert(0, ROOT)

from core.providers.asr.base import ASRProviderBase
from core.utils import voiceprint_provider as vp


def _make_config(tmp_path):
    return {
        "mode": "local",
        "speakers": ["test1,张三,程序员"],
        "similarity_threshold": 0.4,
        "local": {
            "model_id": "iic/speech_campplus_sv_zh-cn_16k-common",
            "local_model_dir": str(tmp_path / "models"),
            "enroll_dir": str(tmp_path / "enroll"),
            "enroll_cache": str(tmp_path / "enroll_embeddings.json"),
            "per_client_isolation": False,
        },
    }


class _FakeASR(ASRProviderBase):
    """仅用于覆盖输入准备逻辑，不触发任何真实识别"""

    async def speech_to_text(self, *args, **kwargs):
        return "", None


def test_local_provider_warms_up_on_init(monkeypatch, tmp_path):
    """回归：连接建立时后台预热模型，修复首次识别才加载导致的多秒延迟"""
    calls = []
    monkeypatch.setattr(
        vp.LocalVoiceprintProvider,
        "_ensure_loaded",
        lambda self: calls.append("loaded"),
    )

    provider = vp.LocalVoiceprintProvider(_make_config(tmp_path), client_id="warmup_test")
    assert provider.enabled
    assert provider._warmup_thread is not None

    # 预热线程在构造时已启动，等待其执行完加载入口
    provider._warmup_thread.join(timeout=2)
    assert calls == ["loaded"], "构造后应主动触发一次模型加载，而非等到首次识别"


def test_prepare_voiceprint_input_local_uses_raw_pcm(monkeypatch):
    """回归：本地声纹直接复用 ASR 已解码 PCM，不再做 WAV 封装"""
    asr = _FakeASR()
    pcm = b"\x01\x02" * 960
    spy = []
    monkeypatch.setattr(
        asr, "_pcm_to_wav", lambda data: spy.append(data) or b"RIFFfake"
    )

    local = types.SimpleNamespace(accepts_pcm=True)
    result = asr.prepare_voiceprint_input(local, pcm)

    assert result is pcm, "应返回原始 PCM 对象"
    assert spy == [], "本地模式不应调用 _pcm_to_wav"


def test_prepare_voiceprint_input_http_keeps_wav(monkeypatch):
    """兼容：远程 HTTP 模式仍封装 WAV，保持 multipart 上传格式不变"""
    asr = _FakeASR()
    pcm = b"\x01\x02" * 960
    wav = b"RIFFfakewav"
    monkeypatch.setattr(asr, "_pcm_to_wav", lambda data: wav)

    remote = types.SimpleNamespace(accepts_pcm=False)
    assert asr.prepare_voiceprint_input(remote, pcm) is wav
    assert asr.prepare_voiceprint_input(None, pcm) is None
    assert asr.prepare_voiceprint_input(remote, b"") is None


def test_extract_embedding_raw_pcm_skips_wav_decode(monkeypatch, tmp_path):
    """回归：裸 PCM 直接构造张量，跳过 WAV 封装与 torchaudio 解码开销"""
    import torch

    monkeypatch.setattr(vp.LocalVoiceprintProvider, "_ensure_loaded", lambda self: None)
    provider = vp.LocalVoiceprintProvider(_make_config(tmp_path), client_id="pcm_test")

    calls = []

    def forbidden_load(*args, **kwargs):
        calls.append("load")
        raise AssertionError("裸 PCM 不应走 torchaudio.load")

    monkeypatch.setitem(
        sys.modules, "torchaudio", types.SimpleNamespace(load=forbidden_load)
    )
    fake_feat = torch.zeros(1, 80, 100)
    provider._fbank = lambda wav: fake_feat
    provider._model = lambda feat: torch.arange(4, dtype=torch.float32)
    provider._device = torch.device("cpu")

    pcm = b"\x00\x00" * 1600
    emb = provider._extract_embedding(pcm)

    assert emb == [0.0, 1.0, 2.0, 3.0]
    assert calls == [], "裸 PCM 路径不应调用 torchaudio.load"


def test_extract_embedding_wav_keeps_torchaudio(monkeypatch, tmp_path):
    """兼容：WAV 输入（注册文件等）仍由 torchaudio 解码"""
    import torch

    monkeypatch.setattr(vp.LocalVoiceprintProvider, "_ensure_loaded", lambda self: None)
    provider = vp.LocalVoiceprintProvider(_make_config(tmp_path), client_id="wav_test")

    calls = []

    def fake_load(*args, **kwargs):
        calls.append("load")
        return torch.zeros(1, 16000), 16000

    monkeypatch.setitem(sys.modules, "torchaudio", types.SimpleNamespace(load=fake_load))
    provider._fbank = lambda wav: torch.zeros(1, 80, 100)
    provider._model = lambda feat: torch.arange(4, dtype=torch.float32)
    provider._device = torch.device("cpu")

    emb = provider._extract_embedding(b"RIFF" + b"\x00" * 36)

    assert emb == [0.0, 1.0, 2.0, 3.0]
    assert calls == ["load"], "WAV 输入仍应交给 torchaudio 解码"
