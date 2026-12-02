"""Qwen 系列 ASR 音频上传与通道分支回归测试。

缺陷背景：旧 DashScope MultiModalConversation 实现传裸路径（被 SDK 转成 oss://）
或 data URI 均报 UNSUPPORTED_FORMAT(format is empty)——qwen-audio 系列要求显式
parameters.format，qwen3 系列在 DashScope 通道传 data URI 服务端判不出格式。
修复后：统一 WAV 字节 Data URI 上传；qwen-audio-* 走 DashScope（format/sample_rate
必填，output.text 累积取值），其余（qwen3-*）走 OpenAI 兼容通道（asr_options，
delta 增量追加）。
"""

import base64
import wave
from types import SimpleNamespace

import core.providers.asr.qwen3_asr_flash as provider_module
from core.providers.asr.base import ASRProviderBase
from core.providers.asr.qwen3_asr_flash import (
    ASRProvider,
    build_audio_data_uri,
    is_qwen_audio_asr,
)


class _FakeCompletions:
    """替身：捕获 create 参数并返回增量文本块（OpenAI 兼容通道）。"""

    def __init__(self, captured, chunks):
        self.captured = captured
        self.chunks = chunks

    def create(self, **kwargs):
        self.captured.update(kwargs)
        return [
            SimpleNamespace(
                choices=[SimpleNamespace(delta=SimpleNamespace(content=content))]
            )
            for content in self.chunks
        ]


def _write_wav(tmp_path, pcm: bytes) -> str:
    path = tmp_path / "sample.wav"
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(16000)
        wf.writeframes(pcm)
    return str(path)


def _make_artifacts(temp_path: str) -> ASRProviderBase.AudioArtifacts:
    return ASRProviderBase.AudioArtifacts(
        pcm_frames=[], pcm_bytes=b"", file_path=None, temp_path=temp_path
    )


def _patch_openai_client(monkeypatch, captured, chunks):
    completions = _FakeCompletions(captured, chunks)

    class FakeClient:
        def __init__(self, **kwargs):
            captured["client_kwargs"] = kwargs
            self.chat = SimpleNamespace(completions=completions)

    monkeypatch.setattr(provider_module, "OpenAI", FakeClient)


class TestQwenAsrAudioPayload:
    """把"音频以带 MIME 字节上传 + 按模型分支通道"这一契约锁进测试。"""

    def test_data_uri_can_be_decoded_back_to_original_wav(self, tmp_path):
        """纯函数读取真实 WAV 字节，Data URI 可无损还原且 MIME 为 audio/wav。"""
        path = _write_wav(tmp_path, b"\x01\x00\x02\x00\x03\x00\x04\x00")
        with open(path, "rb") as f:
            original = f.read()

        data_uri = build_audio_data_uri(path)

        assert data_uri.startswith("data:audio/wav;base64,")
        assert base64.b64decode(data_uri.split(",", 1)[1]) == original

    def test_data_uri_is_neither_bare_path_nor_oss_url(self, tmp_path):
        """旧实现的两种形态（裸路径、SDK 转换后的 oss://）都必须被排除。"""
        path = _write_wav(tmp_path, b"\x00\x00" * 8)

        data_uri = build_audio_data_uri(path)

        assert data_uri != path
        assert not data_uri.startswith("oss://")
        assert not data_uri.startswith("/")
        assert "audio/wav" in data_uri

    def test_is_qwen_audio_asr_branching(self):
        """模型名分支判断：qwen-audio-* 走 DashScope，qwen3-* 走 OpenAI 兼容。"""
        assert is_qwen_audio_asr("qwen-audio-3.1-asr-flash")
        assert is_qwen_audio_asr("qwen-audio-3.0-asr-flash")
        assert not is_qwen_audio_asr("qwen3-asr-flash")
        assert not is_qwen_audio_asr("")

    async def test_openai_branch_sends_input_audio_data_uri(
        self, tmp_path, monkeypatch
    ):
        """qwen3 系列：走 input_audio.data 的 WAV Data URI 并拼接增量文本。"""
        captured = {}
        _patch_openai_client(monkeypatch, captured, ["你", "好", None])
        path = _write_wav(tmp_path, b"\x01\x00" * 16)

        provider = ASRProvider(
            {
                "api_key": "test-key",
                "model_name": "qwen3-asr-flash",
                "output_dir": str(tmp_path / "out"),
                "context": "这是上下文",
            },
            delete_audio_file=True,
        )

        text, _ = await provider.speech_to_text(
            [], "test-session", "opus", _make_artifacts(path)
        )

        assert captured["model"] == "qwen3-asr-flash"
        assert captured["client_kwargs"]["base_url"].endswith("/compatible-mode/v1")
        messages = captured["messages"]
        assert messages[0] == {"role": "system", "content": "这是上下文"}
        audio_part = messages[1]["content"][0]
        assert audio_part["type"] == "input_audio"
        audio = audio_part["input_audio"]["data"]
        assert audio.startswith("data:audio/wav;base64,")
        assert base64.b64decode(audio.split(",", 1)[1])
        assert "asr_options" in captured["extra_body"]
        assert text == "你好"

    async def test_qwen_audio_branch_uses_dashscope_with_required_format(
        self, tmp_path, monkeypatch
    ):
        """qwen-audio 系列：DashScope 通道必须带 format/sample_rate，响应取累积 output.text。"""
        captured = {}

        def fake_call(**kwargs):
            captured.update(kwargs)
            return [
                {"output": {"text": "部分"}},
                {"output": {"text": "完整句子"}},
                {"output": {"text": ""}},
            ]

        monkeypatch.setattr("dashscope.MultiModalConversation.call", fake_call)
        path = _write_wav(tmp_path, b"\x01\x00" * 16)

        provider = ASRProvider(
            {
                "api_key": "test-key",
                "model_name": "qwen-audio-3.1-asr-flash",
                "output_dir": str(tmp_path / "out"),
                "context": "这是上下文",
            },
            delete_audio_file=True,
        )

        text, _ = await provider.speech_to_text(
            [], "test-session", "opus", _make_artifacts(path)
        )

        assert captured["model"] == "qwen-audio-3.1-asr-flash"
        assert captured["format"] == "wav"
        assert captured["sample_rate"] == "16000"
        messages = captured["messages"]
        assert messages[0]["content"][0] == {"type": "input_text", "text": "这是上下文"}
        audio_part = messages[1]["content"][0]
        assert audio_part["type"] == "input_audio"
        assert audio_part["input_audio"]["data"].startswith("data:audio/wav;base64,")
        # output.text 为累积文本：取最后一个非空值，尾部空块不清空结果
        assert text == "完整句子"
