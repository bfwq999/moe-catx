# -*- coding: utf-8 -*-
"""S2S provider（实时语音对话）单测 + 集成测试。

规范（AGENTS.md 单测规范）：外部依赖（DashScope 实时 WS）全部 stub，不真连；
不监听任何端口；只测纯逻辑与装配路径。测试名带 AC/IT 号可 grep 定位。
"""
import asyncio
import base64
import json
import queue

import numpy as np
import pytest
import yaml

from core.utils.s2s import create_instance
from core.utils.modules_initialize import initialize_s2s
from core.providers.s2s.qwen_audio_realtime import (
    S2SProvider,
    resample_pcm16,
)
from core.providers.tts.dto.dto import SentenceType


# ---------- 测试替身 ----------


class StubLogger:
    """loguru 风格 stub：bind 链式返回自身，日志方法 no-op。"""

    def bind(self, *args, **kwargs):
        return self

    def info(self, *args, **kwargs):
        pass

    def warning(self, *args, **kwargs):
        pass

    def error(self, *args, **kwargs):
        pass

    def debug(self, *args, **kwargs):
        pass


class FakeTTS:
    def __init__(self):
        self.tts_audio_queue = queue.Queue()


class FakeWebsocket:
    """设备 WebSocket 替身：记录下发帧（供 barge-in tts stop 断言）。"""

    def __init__(self):
        self.sent = []

    async def send(self, message):
        self.sent.append(message)


class FakeEventStream:
    """模型 WS 事件流替身：_receive_loop 可直接 async for 消费预设事件。"""

    def __init__(self, events):
        self._events = [json.dumps(e) for e in events]

    async def _gen(self):
        for raw in self._events:
            yield raw

    def __aiter__(self):
        return self._gen()


class FakeConn:
    """最小连接替身：仅承载 provider 与打断链路依赖的属性。"""

    def __init__(self, sample_rate=16000, audio_format="opus"):
        self.sample_rate = sample_rate
        self.audio_format = audio_format
        self.tts = FakeTTS()
        self.loop = asyncio.new_event_loop()
        self.stop_event = asyncio.Event()
        self.websocket = FakeWebsocket()
        self.prompt = None  # 连接人设（AC-2）
        # 打断（handleAbortMessage）依赖
        self.logger = StubLogger()
        self.client_abort = False
        self.session_id = "test-session"
        self.speak_status = True
        self.chat_music_pump = None
        # 分流（handleAudioMessage inactive 分支）依赖
        self.just_woken_up = False
        self.client_is_speaking = False
        self.last_activity_time = 0.0

    # 模拟 ConnectionHandler 的打断相关接口
    def mark_user_interaction(self):
        pass

    def clear_queues(self):
        while not self.tts.tts_audio_queue.empty():
            self.tts.tts_audio_queue.get_nowait()

    def clearSpeakStatus(self):
        self.speak_status = False

    def close_loop(self):
        self.loop.close()


class SpyS2S:
    """分流 spy：记录 feed_audio 调用。"""

    def __init__(self, active=True):
        self.active = active
        self.fed = []

    def feed_audio(self, conn, audio):
        self.fed.append(audio)


class SpyVad:
    """VAD spy：记录 is_vad 调用。"""

    def __init__(self):
        self.calls = 0

    def is_vad(self, conn, audio):
        self.calls += 1
        return False


class SpyAsr:
    """ASR spy：记录 receive_audio 调用（分流后照旧走 ASR 链路的证据）。"""

    def __init__(self):
        self.received = []

    async def receive_audio(self, conn, audio, have_voice):
        self.received.append((audio, have_voice))


# ---------- 工厂与装配（AC-1 / AC-9 / AC-11） ----------


def test_create_instance_qwen_audio_realtime_AC1():
    """AC-1：type=qwen_audio_realtime 经工厂加载为 S2SProvider 实例。"""
    provider = create_instance("qwen_audio_realtime", {"api_key": "test"})
    assert isinstance(provider, S2SProvider)
    assert provider.active is False


def test_create_instance_removed_livetranslate_raises_AC9():
    """AC-9：旧同传 provider 已删除，工厂对其类型抛 ValueError。"""
    with pytest.raises(ValueError):
        create_instance("qwen_livetranslate", {"api_key": "test"})


def test_create_instance_unknown_type_raises_AC1():
    with pytest.raises(ValueError):
        create_instance("not_exist_type", {})


def test_initialize_s2s_disabled_when_empty_AC11():
    """AC-11：selected_module.S2S 为空串/缺失时不初始化（默认禁用）。"""
    assert initialize_s2s({"selected_module": {"S2S": ""}}) is None
    assert initialize_s2s({"selected_module": {}}) is None
    assert initialize_s2s({}) is None


def test_initialize_s2s_enabled_AC11():
    """AC-11：选中 QwenAudioRealtime 且配置齐全时装配成功。"""
    config = {
        "selected_module": {"S2S": "QwenAudioRealtime"},
        "S2S": {
            "QwenAudioRealtime": {
                "type": "qwen_audio_realtime",
                "api_key": "k",
                "voice": "Cherry",
            }
        },
    }
    provider = initialize_s2s(config)
    assert isinstance(provider, S2SProvider)
    assert provider.voice == "Cherry"


def test_initialize_s2s_missing_config_raises_AC11():
    """AC-11：选中模块但缺配置段时报错（显式失败，不静默）。"""
    with pytest.raises(ValueError):
        initialize_s2s({"selected_module": {"S2S": "QwenAudioRealtime"}})


# ---------- 纯逻辑（AC-2 / AC-3 / AC-10） ----------


def test_resample_pcm16_same_rate_passthrough():
    pcm = b"\x01\x02" * 100
    assert resample_pcm16(pcm, 24000, 24000) is pcm


def test_resample_pcm16_empty_passthrough():
    assert resample_pcm16(b"", 24000, 16000) == b""


def test_resample_pcm16_24k_to_16k():
    """24k→16k：输出样本数约为 2/3，且非全零。"""
    samples = np.sin(np.linspace(0, np.pi * 100, 2400)) * 10000
    pcm = samples.astype(np.int16).tobytes()
    out = resample_pcm16(pcm, 24000, 16000)
    out_samples = np.frombuffer(out, dtype=np.int16)
    assert len(out_samples) == 1600
    assert np.abs(out_samples.astype(np.int64)).max() > 0


def test_build_session_update_dialog_AC2():
    """AC-2：会话参数含 instructions/voice/双模态，不含 translation 字段。"""
    provider = S2SProvider(
        {"api_key": "k", "instructions": "你是小智", "voice": "Cherry"}
    )
    provider.conn = None  # 无连接人设 → 用配置 instructions 兜底
    update = provider._build_session_update()
    assert update["type"] == "session.update"
    session = update["session"]
    assert session["instructions"] == "你是小智"
    assert session["output_modalities"] == ["text", "audio"]
    assert session["voice"] == "Cherry"
    assert "translation" not in session


def test_build_session_update_prefers_conn_prompt_AC2():
    """AC-2：连接人设 conn.prompt 优先于配置 instructions 兜底。"""
    provider = S2SProvider({"api_key": "k", "instructions": "兜底人设"})
    conn = FakeConn()
    conn.prompt = "设备角色人设"
    provider.conn = conn
    session = provider._build_session_update()["session"]
    assert session["instructions"] == "设备角色人设"


def test_build_session_update_no_prompt_omits_instructions_AC2():
    """AC-2：连接人设与配置 instructions 皆空时不发 instructions 键。"""
    provider = S2SProvider({"api_key": "k", "instructions": ""})
    conn = FakeConn()
    conn.prompt = None
    provider.conn = conn
    session = provider._build_session_update()["session"]
    assert "instructions" not in session


def test_default_model_is_dialog_model_AC3():
    """AC-3：默认模型为实时语音对话模型（非同传模型）。"""
    provider = S2SProvider({"api_key": "k"})
    assert provider.model == "qwen-audio-3.1-realtime-plus"


def test_endpoint_url_with_and_without_workspace_AC3():
    """AC-3：端点 URL 携带 model 参数；workspace 子域与通用域名两形态。"""
    provider = S2SProvider(
        {"api_key": "k", "workspace_id": "ws-123", "region": "cn-beijing"}
    )
    assert (
        provider._endpoint_url()
        == "wss://ws-123.cn-beijing.maas.aliyuncs.com/api-ws/v1/realtime"
        "?model=qwen-audio-3.1-realtime-plus"
    )
    provider2 = S2SProvider({"api_key": "k", "workspace_id": ""})
    assert provider2._endpoint_url().startswith(
        "wss://dashscope.aliyuncs.com/api-ws/v1/realtime"
    )
    assert "model=qwen-audio-3.1-realtime-plus" in provider2._endpoint_url()


def test_config_yaml_s2s_section_AC10():
    """AC-10：config.yaml S2S 段为对话型配置，无 target_language，默认禁用。"""
    with open("config.yaml", "r", encoding="utf-8") as f:
        config = yaml.safe_load(f)
    assert config["selected_module"]["S2S"] == ""
    s2s = config["S2S"]["QwenAudioRealtime"]
    assert s2s["type"] == "qwen_audio_realtime"
    assert s2s["model"] == "qwen-audio-3.1-realtime-plus"
    assert "target_language" not in s2s


def test_api_key_fallback_env(monkeypatch):
    monkeypatch.setenv("DASHSCOPE_API_KEY", "env-key")
    provider = S2SProvider({"api_key": ""})
    assert provider.api_key == "env-key"


def test_connect_backoff_retry_then_stop_AC8(monkeypatch):
    """AC-8：连接异常被捕获、按退避重试（sleep 间隔非零）、stop_event 置位后退出循环。

    websockets.connect stub 首次抛异常；异常处理里记录重连间隔后置 stop_event，
    验证循环退出（重连路径存在且不失控）。
    """
    import core.providers.s2s.qwen_audio_realtime as mod

    sleeps = []

    async def fake_sleep(seconds):
        sleeps.append(seconds)
        provider.conn.stop_event.set()  # 第二轮循环前叫停（模拟外部停止）

    class BoomCtx:
        async def __aenter__(self):
            raise RuntimeError("boom")

        async def __aexit__(self, *args):
            return False

    def fake_connect(*args, **kwargs):
        return BoomCtx()

    conn = FakeConn()
    try:
        provider = S2SProvider({"api_key": "k"})
        provider.conn = conn
        provider._uplink = asyncio.Queue(maxsize=10)
        provider._tasks = []
        monkeypatch.setattr(mod.websockets, "connect", fake_connect)
        monkeypatch.setattr(mod.asyncio, "sleep", fake_sleep)

        conn.loop.run_until_complete(provider._connect_and_run())

        assert provider.active is False  # 断开后置非激活
        assert sleeps and sleeps[0] > 0  # 退避间隔非零（1s 起步）
    finally:
        conn.close_loop()


# ---------- 下行音频（真 opus 编码，无网络）（AC-4） ----------


def _feed_audio_delta(provider):
    """200ms 24k 正弦 PCM 作为回复语音分片喂入，并冲刷编码器尾部。"""
    samples = (
        np.sin(np.linspace(0, np.pi * 50, 2400 * 5)) * 8000
    ).astype(np.int16)
    delta_b64 = base64.b64encode(samples.tobytes()).decode("ascii")
    provider._handle_audio_delta(delta_b64)
    provider._encoder.encode_pcm_to_opus_stream(b"", True, provider._push_opus_frame)


def test_handle_audio_delta_pushes_opus_frames_AC4():
    """AC-4：语音回复 delta → 重采样+opus 编码 → tts_audio_queue 出 FIRST/MIDDLE 帧。"""
    conn = FakeConn(sample_rate=16000)
    try:
        provider = S2SProvider({"api_key": "k"})
        provider.conn = conn
        from core.utils.opus_encoder_utils import OpusEncoderUtils

        provider._encoder = OpusEncoderUtils(16000, 1, 60)
        provider._opus_started = False

        _feed_audio_delta(provider)

        items = []
        while not conn.tts.tts_audio_queue.empty():
            items.append(conn.tts.tts_audio_queue.get_nowait())

        types = [it[0] for it in items]
        assert types[0] == SentenceType.FIRST
        assert SentenceType.MIDDLE in types
        middle = [it for it in items if it[0] == SentenceType.MIDDLE]
        assert all(len(it[1]) > 0 for it in middle)
        assert all(it[3] is None for it in items)  # 无文本帧
    finally:
        conn.close_loop()


# ---------- 集成测试（IT-1~IT-3，跨单元：分流/下发流控/打断） ----------


def test_it1_audio_routed_to_s2s_when_active_IT1():
    """IT-1（IP-1）：S2S 激活时设备音频直送 feed_audio、不进 VAD。"""
    import core.handle.receiveAudioHandle as rah

    conn = FakeConn()
    spy_s2s = SpyS2S(active=True)
    spy_vad = SpyVad()
    conn.s2s = spy_s2s
    conn.vad = spy_vad

    audio = b"\x00" * 100
    try:
        conn.loop.run_until_complete(rah.handleAudioMessage(conn, audio))
    finally:
        conn.close_loop()

    assert len(spy_s2s.fed) == 1
    assert spy_s2s.fed[0] is audio
    assert spy_vad.calls == 0  # 激活时不进 VAD


def test_it1_audio_goes_vad_when_s2s_inactive_IT1():
    """IT-1（IP-1）：S2S 未激活时帧走既有 VAD→ASR 链路（分流守卫）。"""
    import core.handle.receiveAudioHandle as rah

    conn = FakeConn()
    spy_s2s = SpyS2S(active=False)
    spy_vad = SpyVad()
    spy_asr = SpyAsr()
    conn.s2s = spy_s2s
    conn.vad = spy_vad
    conn.asr = spy_asr

    conn.loop.run_until_complete(rah.handleAudioMessage(conn, b"\x00" * 100))
    conn.close_loop()

    assert len(spy_s2s.fed) == 0  # 未激活不投递 S2S
    assert spy_vad.calls == 1  # 走 VAD
    assert len(spy_asr.received) == 1  # 照旧进 ASR 链路


def test_it2_response_done_pushes_last_frame_IT2():
    """IT-2（IP-2）：语音回复 delta → FIRST/MIDDLE；response.done → LAST 收敛。"""
    conn = FakeConn(sample_rate=16000)
    try:
        provider = S2SProvider({"api_key": "k"})
        provider.conn = conn
        from core.utils.opus_encoder_utils import OpusEncoderUtils

        provider._encoder = OpusEncoderUtils(16000, 1, 60)
        provider._opus_started = False

        _feed_audio_delta(provider)
        conn.loop.run_until_complete(
            provider._receive_loop(FakeEventStream([{"type": "response.done"}]))
        )

        items = []
        while not conn.tts.tts_audio_queue.empty():
            items.append(conn.tts.tts_audio_queue.get_nowait())

        types = [it[0] for it in items]
        assert types[0] == SentenceType.FIRST
        assert SentenceType.MIDDLE in types
        assert types[-1] == SentenceType.LAST
        assert items[-1][1] is None  # LAST 帧无音频
    finally:
        conn.close_loop()


def test_it3_bargein_interrupts_playback_IT3():
    """IT-3（IP-3）：speech_started → 清播放队列 + tts stop 下发 + 说话态复位。"""
    conn = FakeConn(sample_rate=16000)
    try:
        provider = S2SProvider({"api_key": "k"})
        provider.conn = conn
        provider._opus_started = True  # 模拟正在播放一轮回复

        # 预置待播帧（模拟播放中）
        provider._push_tts_queue(SentenceType.MIDDLE, b"opus-packet", None)

        # 触发 barge-in（真实路径：receive 循环收 speech_started 事件）
        conn.loop.run_until_complete(
            provider._receive_loop(
                FakeEventStream([{"type": "input_audio_buffer.speech_started"}])
            )
        )

        # 队列被清空、tts stop 已下发、说话态复位
        assert conn.tts.tts_audio_queue.empty()
        assert any(
            json.loads(m).get("state") == "stop" for m in conn.websocket.sent
        )
        assert conn.speak_status is False
        assert provider._opus_started is False
    finally:
        conn.close_loop()


def test_it3_transcript_events_produce_no_text_IT3_AC7():
    """AC-7/IT-3：纯语音——回复文本与转写事件不产生任何文本下发。"""
    conn = FakeConn(sample_rate=16000)
    try:
        provider = S2SProvider({"api_key": "k"})
        provider.conn = conn

        conn.loop.run_until_complete(
            provider._receive_loop(
                FakeEventStream(
                    [
                        {"type": "response.audio_transcript.delta", "delta": "你好呀"},
                        {
                            "type": "conversation.item.input_audio_transcription.completed",
                            "transcript": "在吗",
                        },
                    ]
                )
            )
        )

        # 队列无文本帧、无 websocket 消息下发
        assert conn.tts.tts_audio_queue.empty()
        assert conn.websocket.sent == []
    finally:
        conn.close_loop()


def test_feed_audio_inactive_noop():
    """分流守卫补充：未激活时 feed_audio 不投递任何内容。"""
    conn = FakeConn()
    try:
        provider = S2SProvider({"api_key": "k"})
        provider.conn = conn
        provider.active = False
        provider.feed_audio(conn, b"\x00" * 100)  # 不应抛异常
    finally:
        conn.close_loop()
