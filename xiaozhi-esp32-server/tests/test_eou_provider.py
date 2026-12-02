# -*- coding: utf-8 -*-
"""EOU Provider 加载与降级（20261113_asr-eot T-07，AC-92 前置）。

覆盖：
  · AC-92（加载段）：模型文件缺失 / 配置错误 ⇒ 工厂返回 None、不抛异常、
    告警日志可观测、不影响调用方（服务启动续行）；
  · 工厂装配：type 动态装配（模块文件名小写，同 vad「type: silero」范式）、
    未知 type 报 ValueError（配置错误）；
  · FireRedChatEOU 接口：predict(text)->float 契约（tokenizer、ORT 输入构造、
    概率返回）。onnxruntime 为重依赖本体，按工程 L1 纪律以替身 session 承接
    （真实权重推理为运行级条件项，模型文件由用户离线分发，本档不加载真实权重）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import os
import sys

import numpy as np
import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

from core.utils.eou import create_instance  # noqa: E402

VOCAB_TEXT = "[PAD]\n[UNK]\n[CLS]\n[SEP]\n你\n好\n呀\n，\n。\n今\n天\n天\n气\n不\n错\n"


class _FakeInput:
    def __init__(self, name):
        self.name = name


class _FakeSession:
    """替身 ORT session：记录 feed、恒返 0.7 概率。"""

    def __init__(self, model_path, providers=None, sess_options=None):
        self.model_path = model_path
        self.feed = None

    def get_inputs(self):
        return [_FakeInput("input_ids"), _FakeInput("attention_mask")]

    def get_outputs(self):
        return [_FakeInput("eou_prob")]

    def run(self, output_names, feed):
        self.feed = feed
        return [np.array([0.7], dtype=np.float32)]


@pytest.fixture
def fake_ort_session(monkeypatch):
    created = []

    def factory(model_path, providers=None, sess_options=None):
        s = _FakeSession(model_path, providers, sess_options)
        created.append(s)
        return s

    import core.providers.eou.fire_red_chat as fr

    monkeypatch.setattr(fr.onnxruntime, "InferenceSession", factory)
    return created


def _make_model_dir(tmp_path):
    model_dir = tmp_path / "stub_eou"
    model_dir.mkdir(parents=True)
    (model_dir / "chinese_best_model_q8.onnx").write_bytes(b"stub-onnx-payload")
    (model_dir / "vocab.txt").write_text(VOCAB_TEXT, encoding="utf-8")
    return model_dir


class TestFactoryDegradation:
    """AC-92：EOU 语义判定组件加载失败 ⇒ 降级为不可用、可观测、不中断。"""

    def test_missing_model_dir_returns_none(self, tmp_path):
        """模型目录不存在 ⇒ 返回 None 且不抛异常。"""
        cfg = {"model_dir": str(tmp_path / "no_such_eou_model"), "eou_threshold": "0.5"}
        assert create_instance("fire_red_chat", cfg) is None

    def test_missing_weight_file_returns_none(self, tmp_path):
        """目录存在但缺权重文件 ⇒ 返回 None 且不抛异常。"""
        model_dir = tmp_path / "vocab_only"
        model_dir.mkdir()
        (model_dir / "vocab.txt").write_text(VOCAB_TEXT, encoding="utf-8")
        cfg = {"model_dir": str(model_dir), "eou_threshold": "0.5"}
        assert create_instance("fire_red_chat", cfg) is None

    def test_missing_vocab_returns_none(self, tmp_path):
        """目录存在但缺词表 ⇒ 返回 None 且不抛异常。"""
        model_dir = tmp_path / "weight_only"
        model_dir.mkdir()
        (model_dir / "chinese_best_model_q8.onnx").write_bytes(b"stub")
        cfg = {"model_dir": str(model_dir)}
        assert create_instance("fire_red_chat", cfg) is None

    def test_unknown_type_raises_valueerror(self):
        """未知 type 属配置错误（与 vad/asr 工厂同口径）：ValueError。"""
        with pytest.raises(ValueError):
            create_instance("NoSuchEOUProvider", {})


class TestProviderContract:
    """FireRedChatEOU 接口契约（替身 session 验证加载与推理通路）。"""

    def test_load_and_predict_contract(self, tmp_path, fake_ort_session):
        model_dir = _make_model_dir(tmp_path)
        cfg = {"model_dir": str(model_dir), "eou_threshold": "0.5", "max_tokens": "128"}
        provider = create_instance("fire_red_chat", cfg)
        assert provider is not None
        prob = provider.predict("今天天气不错")
        assert isinstance(prob, float)
        assert 0.0 <= prob <= 1.0
        # ORT 输入构造：input_ids/attention_mask 形状与 dtype
        feed = fake_ort_session[0].feed
        assert set(feed) >= {"input_ids", "attention_mask"}
        assert feed["input_ids"].dtype == np.int64
        assert feed["input_ids"].shape[0] == 1
        assert feed["attention_mask"].shape == feed["input_ids"].shape
        # [CLS] 起始、[SEP] 收尾（vocab: CLS=2, SEP=3）
        assert feed["input_ids"][0][0].item() == 2
        assert feed["input_ids"][0][-1].item() == 3

    def test_max_tokens_truncation(self, tmp_path, fake_ort_session):
        model_dir = _make_model_dir(tmp_path)
        cfg = {"model_dir": str(model_dir), "max_tokens": "6"}
        provider = create_instance("fire_red_chat", cfg)
        provider.predict("今天天气不错" * 50)
        ids = fake_ort_session[0].feed["input_ids"][0]
        assert len(ids) <= 6

    def test_predict_inference_error_raises_for_caller_fallback(self, tmp_path, monkeypatch):
        """推理异常向上抛（由判停协调器捕获转回退），provider 不吞异常造假。"""
        model_dir = _make_model_dir(tmp_path)

        class _BrokenSession(_FakeSession):
            def run(self, output_names, feed):
                raise RuntimeError("stub inference failure")

        import core.providers.eou.fire_red_chat as fr

        monkeypatch.setattr(
            fr.onnxruntime, "InferenceSession",
            lambda path, providers=None, sess_options=None: _BrokenSession(path),
        )
        cfg = {"model_dir": str(model_dir), "eou_threshold": "0.5"}
        provider = create_instance("fire_red_chat", cfg)
        with pytest.raises(RuntimeError):
            provider.predict("今天天气不错")

    def test_empty_text_raises(self, tmp_path, fake_ort_session):
        """空文本非法输入：抛异常交协调器（不得静默返回伪概率）。"""
        model_dir = _make_model_dir(tmp_path)
        cfg = {"model_dir": str(model_dir)}
        provider = create_instance("fire_red_chat", cfg)
        with pytest.raises(ValueError):
            provider.predict("")

    def test_two_class_logits_softmax_eou_index(self, tmp_path, monkeypatch):
        """两类 logits 输出：softmax 取「说完」类（默认 index=1，实测类序留痕）。"""
        import numpy as np

        model_dir = _make_model_dir(tmp_path)

        class _LogitsSession(_FakeSession):
            def run(self, output_names, feed):
                return [np.array([-1.1370195, 1.0999624], dtype=np.float32)]

        import core.providers.eou.fire_red_chat as fr

        monkeypatch.setattr(
            fr.onnxruntime, "InferenceSession",
            lambda path, providers=None, sess_options=None: _LogitsSession(path),
        )
        cfg = {"model_dir": str(model_dir), "eou_threshold": "0.5"}
        provider = create_instance("fire_red_chat", cfg)
        prob = provider.predict("完整句")
        import math

        expected = 1.0 / (1.0 + math.exp(-(1.0999624 - (-1.1370195))))
        assert prob == pytest.approx(expected, rel=1e-4)

        # 未完句极性（实测留痕：logits [+4.20, −4.34] ⇒ 概率≈0）
        class _NotDoneSession(_LogitsSession):
            def run(self, output_names, feed):
                return [np.array([4.203299, -4.344191], dtype=np.float32)]

        monkeypatch.setattr(
            fr.onnxruntime, "InferenceSession",
            lambda path, providers=None, sess_options=None: _NotDoneSession(path),
        )
        provider2 = create_instance("fire_red_chat", cfg)
        assert provider2.predict("未完句") < 0.01
