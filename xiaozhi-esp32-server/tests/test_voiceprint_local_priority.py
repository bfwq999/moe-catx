import os
import sys
import types

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if ROOT not in sys.path:
    sys.path.insert(0, ROOT)

from core.utils import voiceprint_provider as vp


def _make_config(tmp_path, local_dir):
    return {
        "mode": "local",
        "speakers": ["test1,张三,程序员"],
        "similarity_threshold": 0.4,
        "local": {
            "model_id": "iic/speech_campplus_sv_zh-cn_16k-common",
            "local_model_dir": local_dir,
            "enroll_dir": str(tmp_path / "enroll"),
            "enroll_cache": str(tmp_path / "enroll_embeddings.json"),
            "per_client_isolation": False,
        },
    }


def _patch_snapshot_download(monkeypatch):
    """用假的 snapshot_download 替换，避免真实联网导入；被调用即报错"""
    fake = types.ModuleType("modelscope.hub.snapshot_download")
    calls = {"n": 0}

    def fake_snapshot_download(*args, **kwargs):
        calls["n"] += 1
        raise AssertionError("本地优先下不应调用 snapshot_download")

    fake.snapshot_download = fake_snapshot_download
    monkeypatch.setitem(sys.modules, "modelscope.hub.snapshot_download", fake)
    return calls


def test_local_priority_skips_snapshot_download(monkeypatch, tmp_path):
    """AC-1: 本地模型存在时，应跳过 modelscope 联网下载（不依赖真实权重文件）"""
    # 在临时 local_model_dir 放入一个非空假权重文件，模拟“本地已存在模型”
    save_dir = os.path.join(str(tmp_path), "models", "speech_campplus_sv_zh-cn_16k-common")
    os.makedirs(save_dir, exist_ok=True)
    local_pt = os.path.join(save_dir, "campplus_cn_common.bin")
    import torch

    torch.save({"fake": torch.zeros(1)}, local_pt)

    cfg = _make_config(tmp_path, str(tmp_path / "models"))
    provider = vp.LocalVoiceprintProvider(cfg, client_id="test_client")
    assert provider.enabled, "provider 应已启用（speakerlab 已安装、speakers 已配置）"

    calls = _patch_snapshot_download(monkeypatch)

    # 模型构建部分用假类，聚焦验证“本地优先跳过联网”分支（权重正确性由运行期保证）
    class FakeModel:
        def __init__(self, **kwargs):
            pass

        def load_state_dict(self, state):
            return None

        def to(self, device):
            return self

        def eval(self):
            return self

    monkeypatch.setattr(provider, "_dynamic_import", lambda *a, **k: FakeModel)

    provider._ensure_loaded()
    assert calls["n"] == 0, "本地模型已存在，不应触发联网下载"
    assert provider._model is not None, "本地权重应被加载（走本地优先分支）"


def test_missing_local_no_download_raises_error(monkeypatch, tmp_path):
    """AC-2: 本地模型缺失时，不联网下载(snapshot_download 调用次数=0)，直接抛清晰错误"""
    cfg = _make_config(tmp_path, str(tmp_path / "models_missing"))
    provider = vp.LocalVoiceprintProvider(cfg, client_id="test_client")
    assert provider.enabled

    calls = _patch_snapshot_download(monkeypatch)

    # 本地不存在 -> 不应调用 snapshot_download，且抛 FileNotFoundError 含缺失路径与获取指引
    with pytest.raises(FileNotFoundError) as exc:
        provider._ensure_loaded()
    assert calls["n"] == 0, "本地缺失时不应触发联网下载"
    msg = str(exc.value)
    assert "campplus_cn_common.bin" in msg, "错误应指明缺失的权重文件名"
    assert "未启用联网下载" in msg, "错误应明确说明不联网下载"
