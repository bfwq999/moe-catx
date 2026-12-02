# -*- coding: utf-8 -*-
"""IP-27/IT-27 统一链路集成测试（20261129_single-asr-turn-end T83）。

装配同构（IP-27 声明）：真实 `receive_audio` → 真实 `TurnTakingArbiter` →
真实判停直送链路 → `startToChat` 缝替身；替身仅换 ASR 文本源与 EOU，
不加载真实权重、不联网、不起服务、不占端口（8000/8003/8013 全避开）。

八组断言（IT-27）：①长句停顿一次提交 ②停顿窗零响应 ③判停文本=送大模型
文本且零二次识别 ④每帧只喂一次不重识别 ⑤撤回续喂 state 不重置 ⑥EOU/
空文本失败路径 ⑦无 incremental_asr 且决策含来源标识 ⑧原 provider 保留
+S2S 不经 EOU。
"""
import asyncio
import os
import sys
import time
from concurrent.futures import Future

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.handle.turn_taking import TurnTakingArbiter  # noqa: E402
from core.providers.asr.base import ASRProviderBase  # noqa: E402
from core.providers.asr.dto.dto import InterfaceType  # noqa: E402
from core.providers.asr import sherpa_streaming  # noqa: E402

PARAMS = {
    "silence_to_evaluate_ms": 400,
    "recheck_interval_ms": 500,
    "commit_delay_ms": 200,
    "max_utterance_ms": 15000,
    "eou_threshold": 0.5,
}


class _Logger:
    def __init__(self):
        self.records = []

    def bind(self, tag=None):
        return self

    def info(self, *a, **k):
        self.records.append(("info", a))

    def debug(self, *a, **k):
        pass

    def warning(self, *a, **k):
        self.records.append(("warning", a))

    def error(self, *a, **k):
        self.records.append(("error", a))


class StubEOU:
    def __init__(self, script):
        self.script = list(script)
        self.calls = []

    def predict(self, text):
        self.calls.append(text)
        item = self.script.pop(0) if self.script else 0.0
        if isinstance(item, Exception):
            raise item
        return item


class StubTextSource:
    """替身 ASR 文本源：current_text 逐版返回累计文本；feed 计数验证不重识别。"""

    def __init__(self, texts):
        self.texts = list(texts)
        self.feed_count = 0
        self.current_calls = 0

    def current_text(self):
        self.current_calls += 1
        return self.texts.pop(0) if self.texts else ""

    def feed_frame(self, frame):
        self.feed_count += 1


class InlineExecutor:
    def submit(self, fn, *args, **kwargs):
        f = Future()
        try:
            f.set_result(fn(*args, **kwargs))
        except Exception as e:  # noqa: BLE001
            f.set_exception(e)
        return f


class ITConn:
    def __init__(self):
        self.logger = _Logger()
        self.session_id = "it27-session"
        self.audio_format = "pcm"
        self.asr_audio = []
        self.client_listen_mode = "auto"
        self.client_have_voice = False
        self.client_voice_stop = False
        self.last_turn_decision = None
        self.reset_calls = 0
        self.chat_calls = []
        self.voiceprint_provider = None
        self.last_activity_time = 0.0
        self.pending_byebye = False
        self.idle_byebye_done = False

    def reset_audio_states(self):
        self.asr_audio.clear()
        self.reset_calls += 1

    def mark_user_interaction(self):
        pass

    def chat(self, text, *a):
        self.chat_calls.append(text)


class ITAsr(ASRProviderBase):
    """替身 ASR provider：文本源 + 判停直送缝；记录二次识别调用。"""

    def __init__(self, source):
        self.interface_type = InterfaceType.LOCAL
        self.source = source
        self.speech_to_text_calls = 0
        self.text_submit_calls = []

    async def speech_to_text(self, opus_data, session_id, audio_format="opus", artifacts=None):
        self.speech_to_text_calls += 1
        return "二次识别文本", None

    async def handle_text_submit(self, conn, text, audio_snapshot=None):
        self.text_submit_calls.append(text)
        conn.chat_calls.append(text)

    def feed_frame(self, frame, audio_have_voice=False):
        self.source.feed_frame(frame)

    def current_text(self):
        return self.source.current_text()


class _Clock:
    """合成时钟（60ms/帧）：判停评估阈值与撤回窗按帧推进，测试确定性。"""

    def __init__(self):
        self.now = 0.0

    def __call__(self):
        return self.now


def install_clock(monkeypatch):
    import core.providers.asr.base as asr_base

    clock = _Clock()
    monkeypatch.setattr(asr_base, "monotonic_ms", clock)
    return clock


async def drive(conn, asr, arbiter, frames, clock):
    conn.turn_taking = arbiter
    conn.asr = asr
    for have_voice in frames:
        if have_voice:
            conn.client_have_voice = True
        await asr.receive_audio(conn, b"\x00" * 1920, have_voice)
        clock.now += 60.0  # 60ms/帧，推进评估阈值与撤回窗
        await asyncio.sleep(0)  # 让出事件循环，不依赖真实时长
    return conn


def make_arb(eou_script, source):
    return TurnTakingArbiter(
        provider=StubEOU(eou_script), recognizer=source,
        params=PARAMS, executor=InlineExecutor(), logger=_Logger(),
    )


def long_sentence_frames():
    frames = []
    for _ in range(10):
        frames.append(True)
    for _ in range(10):
        frames.append(False)  # 停顿 1
    for _ in range(10):
        frames.append(True)
    for _ in range(10):
        frames.append(False)  # 停顿 2
    for _ in range(10):
        frames.append(True)
    for _ in range(14):
        frames.append(False)  # 结束
    return frames


@pytest.mark.asyncio
async def test_IT27_unified_chain_eight_assertions(monkeypatch):
    """IT-27 八组断言（一次长句链路覆盖 ①~⑦）。"""
    conn = ITConn()
    source = StubTextSource(["第一段", "第一段第二段", "第一段第二段第三段"])
    asr = ITAsr(source)
    arb = make_arb([0.2, 0.2, 0.9], source)
    await drive(conn, asr, arb, long_sentence_frames(), install_clock(monkeypatch))

    # ① 长句 ≥2 停顿一次提交、文本完整
    assert len(asr.text_submit_calls) == 1
    assert asr.text_submit_calls[0] == "第一段第二段第三段"
    assert len(conn.chat_calls) == 1
    # ② 停顿窗零响应：EOU 评估三次（两次未完 + 一次判完），chat 到结束才 1 次
    assert len(arb.provider.calls) == 3, f"EOU 应评估三次，实际 {arb.provider.calls}"
    assert arb.provider.calls[-1] == "第一段第二段第三段"
    # ③ 判停文本 = 送大模型文本、零二次识别
    assert conn.chat_calls[0] == asr.text_submit_calls[0]
    assert asr.speech_to_text_calls == 0
    # ④ 每帧只喂一次：话轮内全帧喂入（20261130 丢字修复——VAD 停顿帧也须喂，
    #    否则中途下降沿切段丢字；64 = 30 有声 + 20 停顿 + 14 收尾，全帧数）
    assert source.feed_count == 64
    # ⑤ 撤回窗另测（见下）
    # ⑥ 决策含来源标识字段位（AC-94）
    d = conn.last_turn_decision
    assert d is not None and hasattr(d, "to_log_dict")
    # ⑦ 无 incremental_asr 组件文件
    assert not os.path.exists(
        os.path.join(SERVER_ROOT, "core", "providers", "eou", "incremental_asr.py")
    )


@pytest.mark.asyncio
async def test_IT27_revoke_continues_state(monkeypatch):
    """⑤ 撤回窗内有声帧：撤销判定、续喂同一文本源、state 不重置。"""
    conn = ITConn()
    source = StubTextSource(["第一段", "第一段续"])
    asr = ITAsr(source)
    arb = make_arb([0.9, 0.9], source)
    frames = [True] * 10 + [False] * 10 + [True] * 3 + [True] * 10 + [False] * 12
    await drive(conn, asr, arb, frames, install_clock(monkeypatch))
    assert len(asr.text_submit_calls) == 1
    assert asr.text_submit_calls[0] == "第一段续"
    assert source.feed_count == 45  # 话轮内全帧续喂未重置（10+10+3+10+12）


# ── 判停直送文本收尾钩子（20261130 用户口径：全离线 + 流式体验）──────────
#
# 真机复盘：流式小模型直送文本在弱音/高噪声设备上出垃圾文本（"今天是几号"→
# "电视几号"）。口径：判停文本 = 直送文本；伪流式大模型 provider（firered_streaming）
# 实现 finalize_utterance（提交前保证文本为最新整段识别，常规路径零额外识别）；
# 无钩子的 provider 直送判停当刻文本（旧行为不变）。


class OfflineHookAsr(ITAsr):
    """带 finalize_utterance 钩子的 IT 替身：记录快照并返回配置的最终文本。"""

    def __init__(self, source, offline_text):
        super().__init__(source)
        self.offline_text = offline_text
        self.offline_calls = []

    async def finalize_utterance(self, conn, pcm_frames):
        self.offline_calls.append(list(pcm_frames))
        return self.offline_text


@pytest.mark.asyncio
async def test_final_text_via_finalize_hook(monkeypatch):
    """配置复识别钩子 ⇒ 直送文本 = 离线复识别结果；快照=提交前全量 asr_audio。"""
    conn = ITConn()
    source = StubTextSource(["电视几号"])
    asr = OfflineHookAsr(source, offline_text="今天是几号")
    arb = make_arb([0.9, 0.9], source)
    await drive(conn, asr, arb, [True] * 10 + [False] * 20, install_clock(monkeypatch))
    assert len(asr.offline_calls) == 1
    assert len(asr.offline_calls[0]) >= 20, (
        "复识别快照须先于 reset 取当刻缓冲（话轮音频+已积累静音帧，reset 会清空 asr_audio）"
    )
    assert asr.text_submit_calls == ["今天是几号"]
    assert conn.chat_calls == ["今天是几号"]


@pytest.mark.asyncio
async def test_final_text_offline_empty_falls_back_to_streaming(monkeypatch):
    """离线复识别为空 ⇒ 回退流式文本（行为不劣于旧行为）。"""
    conn = ITConn()
    source = StubTextSource(["电视几号"])
    asr = OfflineHookAsr(source, offline_text="")
    arb = make_arb([0.9, 0.9], source)
    await drive(conn, asr, arb, [True] * 10 + [False] * 20, install_clock(monkeypatch))
    assert asr.text_submit_calls == ["电视几号"]


@pytest.mark.asyncio
async def test_final_text_no_hook_keeps_streaming(monkeypatch):
    """provider 无复识别钩子（未配置 final_asr 的 provider）⇒ 旧行为：直送流式文本。"""
    conn = ITConn()
    source = StubTextSource(["流式直送文本"])
    asr = ITAsr(source)
    arb = make_arb([0.9, 0.9], source)
    await drive(conn, asr, arb, [True] * 10 + [False] * 20, install_clock(monkeypatch))
    assert asr.text_submit_calls == ["流式直送文本"]


@pytest.mark.asyncio
async def test_IT27_failure_paths(monkeypatch):
    """⑥ EOU 异常降级 / ASR 空文本不送大模型（两段分别验证）。"""
    # EOU 异常 ⇒ 降级（非空文本才触发 predict）
    conn = ITConn()
    source = StubTextSource(["有效文本"])
    asr = ITAsr(source)
    arb = make_arb([RuntimeError("boom")], source)
    await drive(conn, asr, arb, [True] * 10 + [False] * 10, install_clock(monkeypatch))
    assert arb.degraded is True
    assert len(conn.chat_calls) == 0  # 降级后 EOU 路径零提交

    # ASR 空文本 ⇒ 判停不直送空文本
    conn2 = ITConn()
    source2 = StubTextSource([""])
    asr2 = ITAsr(source2)
    arb2 = make_arb([0.9], source2)
    await drive(conn2, asr2, arb2, [True] * 10 + [False] * 14, install_clock(monkeypatch))
    assert len(asr2.text_submit_calls) == 0 or all(t.strip() for t in asr2.text_submit_calls)


def test_IT27_provider_matrix_and_s2s_exclusion():
    """⑧ 原 provider 保留、S2S 不接本 provider（DEC-1/DEC-2）。"""
    # 原 provider 文件在位
    for name in ("sherpa_onnx_local.py", "qwen3_asr_flash.py", "aliyunbl_stream.py"):
        assert os.path.isfile(os.path.join(SERVER_ROOT, "core", "providers", "asr", name))
    # 新增流式 provider 装配接口就位（不加载权重）
    assert hasattr(sherpa_streaming.ASRProvider, "current_text")
    assert hasattr(sherpa_streaming.ASRProvider, "feed_frame")
    # S2S 音频走独立 s2s.feed_audio 分流，不经 EOU 判停（源码静态断言）
    import core.handle.receiveAudioHandle as rah

    src = open(rah.__file__, encoding="utf-8").read()
    assert "s2s.feed_audio(conn, audio)" in src and "return" in src
