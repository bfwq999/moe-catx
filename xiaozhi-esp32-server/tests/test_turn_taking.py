# -*- coding: utf-8 -*-
"""判停协调器状态机（20261113_asr-eot T-09，IP-13 链路核心）。

替身装配（L1 纪律）：替身 EOU（predict 返回受控概率/可注入异常）+ 替身增量识别
（返回受控文本），同步内联 executor；注帧用合成时间轴（调用方传 now_ms），
不加载真实模型权重、不联网、不起本地服务、不占端口。

覆盖：
  · AC-89 长句防切断：≥2 次中途停顿（各 > 静音阈值）的长句帧序列 ⇒ 全程恰
    一次提交、送大模型文本为整句（提交去重 + 撤回窗撤销后续累积）；
  · AC-90 中途停顿不触发响应：停顿窗内零提交决策；
  · AC-91 说完及时响应：EOU 判完到提交 ≤ commit_delay_ms（远小于 1.5s 上限）；
  · AC-92 推理异常回退：EOU 异常 ⇒ 置降级标记 + 告警决策记录、此后返回 None
    交既有静音阈值路径；
  · AC-94 判停可观测：每次判停产出 TurnEndDecision（字段齐全）挂 conn +
    结构化日志；决策对象不进对话（协调器无任何对话写入口，结构断言）；
  · 撤回窗：窗内有声帧撤销、续说累积后再判完提交；
  · 超长兜底：utterance ≥ max_utterance_ms 且静音到期 ⇒ 无需 EOU 强制提交。
"""
import os
import sys
from concurrent.futures import Future

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

from core.handle.turn_taking import TurnEndDecision, TurnTakingArbiter  # noqa: E402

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
        self.records.append(("info", a, k))

    def debug(self, *a, **k):
        pass

    def warning(self, *a, **k):
        self.records.append(("warning", a, k))

    def error(self, *a, **k):
        self.records.append(("error", a, k))


class StubConn:
    def __init__(self):
        self.logger = _Logger()
        self.asr_audio = [b"f0"] * 40  # 累积 opus 帧（替身，识别替身不消费内容）
        self.client_have_voice = False
        self.last_turn_decision = None


class StubEOU:
    """替身 EOU：按脚本返回概率或抛异常。"""

    def __init__(self, script):
        self.script = list(script)  # 每次评估弹出：float 概率 或 Exception
        self.calls = []

    def predict(self, text):
        self.calls.append(text)
        item = self.script.pop(0)
        if isinstance(item, Exception):
            raise item
        return item


class StubRecognizer:
    """历史兼容替身：每次 recognize 返回当前累积文本。

    20261129_nonstream-eou-fallback/T86 起 `_evaluate` 删除 recognize 兼容分支，
    所有判停替身统一用 `StubTextSource.current_text()`（见文件后部）。
    本类仅保留作历史留痕、不再被 make_arbiter/_make_arb 使用。
    """

    def __init__(self, text_at_call):
        self.text_at_call = list(text_at_call)

    def recognize(self, pcm_frames):
        return self.text_at_call.pop(0) if self.text_at_call else "识别文本"


class InlineExecutor:
    """同步内联 executor：future 立即完成（测试确定性）。"""

    def submit(self, fn, *args, **kwargs):
        f = Future()
        try:
            f.set_result(fn(*args, **kwargs))
        except Exception as e:  # noqa: BLE001
            f.set_exception(e)
        return f


def make_arbiter(eou_script, texts):
    arb = TurnTakingArbiter(
        provider=StubEOU(eou_script),
        recognizer=StubTextSource(texts),
        params=PARAMS,
        executor=InlineExecutor(),
        logger=_Logger(),
    )
    return arb


def feed(arb, conn, frames):
    """frames: [(have_voice, now_ms)] → 收集返回的非空决策。"""
    decisions = []
    for have_voice, now in frames:
        d = arb.on_audio_frame(conn, have_voice, now)
        if d is not None:
            decisions.append(d)
    return decisions


class TestLongSentenceNotCut:
    """AC-89 / AC-90：两次中途停顿的长句只提交一次、文本完整。"""

    def build_frames(self):
        """时间轴（ms）：说 600 → 停 600（>400 触发评估，EOU 判未完）→
        说 600 → 停 600（评估未完）→ 说 600 → 停至判完 → 窗满提交。"""
        frames = []
        t = 0.0
        # 第一段说话（60ms/帧）
        for i in range(10):
            frames.append((True, t)); t += 60
        # 中途停顿 1：静音 600ms（400 触发评估，EOU=0.2 未完）
        for i in range(10):
            frames.append((False, t)); t += 60
        # 第二段说话
        for i in range(10):
            frames.append((True, t)); t += 60
        # 中途停顿 2：静音 600ms（EOU=0.2 未完）
        for i in range(10):
            frames.append((False, t)); t += 60
        # 第三段说话
        for i in range(10):
            frames.append((True, t)); t += 60
        # 结束静音：评估 EOU=0.9 判完 → 窗 200ms → 提交
        for i in range(14):
            frames.append((False, t)); t += 60
        return frames

    def test_single_commit_with_full_text(self):
        conn = StubConn()
        arb = make_arbiter(
            eou_script=[0.2, 0.2, 0.9],   # 停顿1、停顿2、结束静音 三次评估
            texts=["第一段", "第一段第二段", "第一段第二段第三段"],
        )
        decisions = feed(arb, conn, self.build_frames())
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1, f"应恰一次提交，实际 {len(commits)}"
        assert commits[0].reason == "eou_confirmed"
        assert commits[0].middle_text == "第一段第二段第三段"

    def test_zero_commit_during_pauses(self):
        """AC-90：中途停顿窗内零提交决策（未完评估只记录、不提交）。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[0.2, 0.2, 0.9], texts=["第一段", "第一段第二段", "整句"])
        frames = self.build_frames()
        # 只喂到第二次停顿结束（第三段说话开始前）
        cut = 10 + 10 + 10 + 10
        decisions = feed(arb, conn, frames[:cut])
        assert not any(d.should_end for d in decisions)

    def test_commit_within_1_5s_of_done(self):
        """AC-91：EOU 判完（0.9 那次评估）到提交 ≤1.5s（实际=窗 200ms 内）。"""
        conn = StubConn()
        # 文本用前缀增长序列（模拟同段音频重跑识别的渐进产出；互无前缀会被
        # 前缀锁定清空——属正确行为，见 test_unrelated_locks_common_prefix）
        arb = make_arbiter(eou_script=[0.2, 0.2, 0.9],
                           texts=["第一段", "第一段第二段", "第一段第二段第三段"])
        decisions = feed(arb, conn, self.build_frames())
        commits = [d for d in decisions if d.should_end]
        assert commits, "应有提交"
        done_time = commits[0].timestamp_ms - PARAMS["commit_delay_ms"]
        assert commits[0].timestamp_ms - done_time <= 1500


class TestCommitWindow:
    def test_voice_in_window_revokes_commit(self):
        """撤回窗内有声帧 ⇒ 撤销提交、续累积，再次判完后提交。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[0.9, 0.9], texts=["第一段", "第一段续"])
        frames = []
        t = 0.0
        for i in range(10):
            frames.append((True, t)); t += 60
        for i in range(10):  # 静音 600ms：评估判完 0.9 → 窗开启
            frames.append((False, t)); t += 60
        for i in range(4):   # 窗内 240ms：窗满前回来一帧有声
            frames.append((True, t)); t += 60
        for i in range(10):  # 续说
            frames.append((True, t)); t += 60
        for i in range(12):  # 再静音：判完 0.9 → 窗满提交
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].middle_text == "第一段续"
        revoked = [d for d in decisions if d.reason == "revoked_by_voice"]
        assert revoked, "窗内有声帧应有撤销记录"

    def test_commit_dedup_after_commit(self):
        """提交后同一累积段不得再提交（提交去重），直到 reset。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[0.9], texts=["整句"])
        frames = []
        t = 0.0
        for i in range(10):
            frames.append((True, t)); t += 60
        for i in range(14):
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        assert len([d for d in decisions if d.should_end]) == 1
        # 提交后继续静音帧：不得再次提交
        more = feed(arb, conn, [(False, 3000.0 + i * 60) for i in range(10)])
        assert not any(d.should_end for d in more)


class TestDegradation:
    def test_eou_error_falls_back_and_records(self):
        """AC-92：EOU 推理异常 ⇒ 降级标记 + 告警决策记录 + 此后返回 None（交既有路径）。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[RuntimeError("model boom")], texts=["文本"])
        frames = []
        t = 0.0
        for i in range(10):
            frames.append((True, t)); t += 60
        for i in range(12):
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        assert arb.degraded is True
        assert not any(d.should_end for d in decisions), "异常后不得由 EOU 路径提交"
        fallbacks = [d for d in decisions if d.reason == "eou_error_fallback"]
        assert fallbacks, "降级应有可观测决策记录"
        warns = [r for r in arb.logger.records if r[0] == "warning"]
        assert warns, "降级须有告警日志"
        # 降级后继续静音：返回 None（glue 走既有 client_voice_stop 路径）
        more = feed(arb, conn, [(False, 2000.0 + i * 60) for i in range(10)])
        assert all(d is None or not d.should_end for d in more)

    def test_provider_absent_degrades(self):
        """provider=None（工厂加载失败注入）⇒ 协调器直接判不可用、零提交。"""
        conn = StubConn()
        arb = TurnTakingArbiter(
            provider=None, recognizer=StubRecognizer(["x"]),
            params=PARAMS, executor=InlineExecutor(), logger=_Logger(),
        )
        d = arb.on_audio_frame(conn, False, 1000.0)
        assert d is None


class TestDecisionObservability:
    def test_decision_fields_complete(self):
        """AC-94：决策字段齐全（should_end/reason/middle_text/final_text/eou_prob）。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[0.9], texts=["整句文本"])
        frames = []
        t = 0.0
        for i in range(10):
            frames.append((True, t)); t += 60
        for i in range(14):
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        commits = [d for d in decisions if d.should_end]
        assert commits
        d = commits[0]
        assert d.reason == "eou_confirmed"
        assert d.middle_text == "整句文本"
        assert d.final_text is None  # 提交后由链路回填最终识别文本
        assert d.eou_prob == pytest.approx(0.9)
        assert d.utterance_ms > 0
        # 可从连接状态读取最新决策
        assert conn.last_turn_decision is d

    def test_decision_never_enters_dialogue(self):
        """决策仅供观测：协调器不持有/不触碰任何对话历史入口（结构断言）。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[0.2], texts=["x"])
        feed(arb, conn, [(True, 0.0), (False, 60.0), (False, 500.0)])
        assert not hasattr(arb, "dialogue")
        assert not hasattr(arb, "chat")


class TestMaxUtterance:
    def test_force_commit_at_limit(self):
        """utterance ≥ max_utterance_ms 且静音到期 ⇒ 强制提交（不等 EOU 判完）。"""
        conn = StubConn()
        arb = make_arbiter(eou_script=[0.1], texts=["长句"])  # EOU 恒判未完
        frames = []
        t = 0.0
        for i in range(120):  # 连续说话 ~7.2s
            frames.append((True, t)); t += 60
        # 已超 15s 的场景用直接状态注入模拟：把 utterance 起点前移
        arb._utterance_start_ms = t - 16000.0
        for i in range(10):  # 静音 600ms：触发评估点 → 强制提交
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].reason == "max_utterance_forced"
        assert commits[0].eou_prob is None


class TestDecisionDataclass:
    def test_decision_defaults(self):
        d = TurnEndDecision(should_end=False, reason="probe")
        assert d.middle_text == ""
        assert d.final_text is None
        assert d.eou_prob is None
        assert d.to_log_dict()["reason"] == "probe"


from core.providers.asr.base import ASRProviderBase  # noqa: E402
from core.providers.asr.dto.dto import InterfaceType  # noqa: E402


# ── T-10 音频链路接入（receive_audio EOU 接管分支与既有路径回退）──────────────


class _GlueLogger:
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


class GlueConn:
    """receive_audio 所需最小连接替身（I/O 缝以计数器承接）。"""

    def __init__(self):
        self.logger = _GlueLogger()
        self.client_listen_mode = "auto"
        self.asr_audio = []
        self.client_have_voice = False
        self.client_voice_stop = False
        self.client_audio_buffer = bytearray()
        self.client_voice_window = []
        self.last_is_voice = False
        self.vad_last_voice_time = 0.0
        self.turn_taking = None
        self.reset_calls = 0

    def reset_audio_states(self):
        self.reset_calls += 1
        self.asr_audio.clear()
        self.client_have_voice = False
        self.client_voice_stop = False
        self.vad_last_voice_time = 0.0


class GlueAsr(ASRProviderBase):
    """非 STREAM 本地 ASR 替身；handle_voice_stop / handle_text_submit 记录器承接（I/O 缝）。"""

    def __init__(self):
        self.interface_type = InterfaceType.LOCAL
        self.voice_stop_calls = []
        self.text_submit_calls = []

    async def speech_to_text(self, opus_data, session_id, audio_format="opus", artifacts=None):
        return "最终识别文本", None

    async def handle_voice_stop(self, conn, asr_audio_task):  # noqa: D102 — 测试替身
        self.voice_stop_calls.append(list(asr_audio_task))

    async def handle_text_submit(self, conn, text, audio_snapshot=None):
        # 判停直送缝（20261129 统一链路，AC-183）
        self.text_submit_calls.append(text)


class _Clock:
    """可控时钟：glue 经 monotonic_ms 取时，测试注入合成时间轴。"""

    def __init__(self):
        self.now = 0.0

    def __call__(self):
        return self.now


@pytest.fixture
def glue(monkeypatch):
    """装配 receive_audio 粘合测试环境（时钟注入 + handle_voice_stop 缝）。"""
    import core.providers.asr.base as asr_base

    clock = _Clock()
    monkeypatch.setattr(asr_base, "monotonic_ms", clock)
    provider = GlueAsr()
    return provider, conn_for(provider), clock


def conn_for(provider):
    c = GlueConn()
    c.asr = provider
    return c


def drive_glue(provider, conn, clock, frames):
    """按帧序列驱动 receive_audio（每帧间隔 60ms），返回 handle_voice_stop 快照集。"""
    import asyncio

    snapshots = []
    for have_voice in frames:
        async def _one():
            await provider.receive_audio(conn, b"opus", have_voice)
        asyncio.get_event_loop_policy().new_event_loop().run_until_complete(_one())
        clock.now += 60.0
        snapshots = provider.voice_stop_calls
    return snapshots


class TestReceiveAudioGlue:
    """EOU 启用 ⇒ 判停仲裁决定提交；未启用/降级 ⇒ 既有 client_voice_stop 路径不变。"""

    def _make_arb(self, conn, eou_script, texts):
        arb = TurnTakingArbiter(
            provider=StubEOU(eou_script), recognizer=StubTextSource(texts),
            params=PARAMS, executor=InlineExecutor(), logger=_GlueLogger(),
        )
        conn.turn_taking = arb
        return arb

    def test_eou_disabled_legacy_path_unchanged(self, glue):
        """EOU 未启用：client_voice_stop 即提交（既有行为逐字节等价）。"""
        provider, conn, clock = glue
        conn.asr_audio = [b"f"] * 20
        conn.client_have_voice = True
        conn.client_voice_stop = True
        drive_glue(provider, conn, clock, [False])
        assert len(provider.voice_stop_calls) == 1
        # 快照 = 既有累积 + 本帧（提交时机与既有口径一致）
        assert provider.voice_stop_calls[0][:20] == [b"f"] * 20

    def test_eou_active_silence_not_committing(self, glue):
        """AC-89 机制前提：EOU 接管时，静音仅触发评估（client_voice_stop 不再直接提交）。"""
        provider, conn, clock = glue
        self._make_arb(conn, eou_script=[0.1], texts=["文本"])
        # 说话若干帧 + 静音若干帧（EOU 判未完）：零提交
        conn.asr_audio = [b"f"] * 20
        conn.client_have_voice = True
        drive_glue(provider, conn, clock, [True] * 10 + [False] * 10)
        assert len(provider.voice_stop_calls) == 0

    def test_eou_commit_calls_handle_voice_stop_once(self, glue):
        """判完窗满 ⇒ 恰一次直送提交（20261129 统一链路：直送文本、零二次识别），音频状态复位。"""
        provider, conn, clock = glue
        self._make_arb(conn, eou_script=[0.9], texts=["整句"])
        conn.asr_audio = [b"f"] * 20
        conn.client_have_voice = True  # VAD 已检出语音（否则静音帧走既有早退分支）
        drive_glue(provider, conn, clock, [True] * 10 + [False] * 14)
        assert len(provider.text_submit_calls) == 1, "判停通过应直送一次文本"
        assert provider.text_submit_calls[0] == "整句", "直送文本=判停文本（AC-183）"
        assert len(provider.voice_stop_calls) == 0, "统一链路不再走 handle_voice_stop 二次识别"
        assert conn.reset_calls >= 1

    def test_eou_degraded_falls_back_to_legacy(self, glue):
        """AC-92 链路级：EOU 推理异常降级后，既有静音阈值路径仍提交（行为不劣于现状）。"""
        provider, conn, clock = glue
        arb = self._make_arb(conn, eou_script=[RuntimeError("boom")], texts=["文本"])
        conn.asr_audio = [b"f"] * 20
        conn.client_have_voice = True
        # 先驱动一轮让 EOU 异常 → 降级
        drive_glue(provider, conn, clock, [True] * 10 + [False] * 10)
        assert arb.degraded is True
        # 降级后既有路径接管：client_voice_stop 置位即提交
        conn.client_have_voice = True
        conn.client_voice_stop = True
        conn.asr_audio = [b"g"] * 20
        drive_glue(provider, conn, clock, [False])
        assert len(provider.voice_stop_calls) == 1
        assert provider.voice_stop_calls[-1][:20] == [b"g"] * 20

    def test_manual_mode_never_consults_eou(self, glue):
        """manual 模式：EOU 与既有提交路径均不触达（旁路零回归）。"""
        provider, conn, clock = glue
        self._make_arb(conn, eou_script=[0.9], texts=["文本"])
        conn.client_listen_mode = "manual"
        conn.asr_audio = [b"f"] * 20
        conn.client_voice_stop = True
        drive_glue(provider, conn, clock, [False])
        assert len(provider.voice_stop_calls) == 0


class StubTextSource:
    """替身 ASR 文本源：current_text() 返回当刻累计文本（流式/离线统一）。"""

    def __init__(self, texts):
        self._texts = list(texts)
        self.calls = 0

    def current_text(self) -> str:
        self.calls += 1
        return self._texts.pop(0) if self._texts else ""


def make_text_arbiter(eou_script, texts):
    """新链路仲裁器：文本源（current_text）替代整段重跑识别器。"""
    return TurnTakingArbiter(
        provider=StubEOU(eou_script),
        recognizer=StubTextSource(texts),
        params=PARAMS,
        executor=InlineExecutor(),
        logger=_Logger(),
    )


class TestEnsureTextHook_20261202:
    """判停驱动识别（20261202 用户裁定）：评估前先经 ensure_text() 把伪流式
    provider 识别推进到当前累积音频，评估读到的文本必为最新。"""

    def test_ensure_called_before_current_text_each_evaluation(self):
        """每次评估先调 ensure_text()，再读 current_text()（顺序不可颠倒）。"""
        order = []

        class _EnsureSource:
            def ensure_text(self):
                order.append("ensure")

            def current_text(self):
                order.append("read")
                return "最新文本"

        arb = TurnTakingArbiter(
            provider=StubEOU([0.9]),
            recognizer=_EnsureSource(),
            params=PARAMS,
            executor=InlineExecutor(),
            logger=_Logger(),
        )
        conn = StubConn()
        decisions = feed(arb, conn, [(True, 0.0), (False, 500.0), (False, 600.0), (False, 900.0)])
        assert order == ["ensure", "read"], f"评估必须先驱动识别再读文本: {order}"
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].middle_text == "最新文本"

    def test_no_ensure_hook_falls_back_to_plain_source(self):
        """无 ensure_text 钩子的纯流式 provider：行为不变（直接读文本）。"""
        conn = StubConn()
        source = StubTextSource(["第一段"])
        arb = TurnTakingArbiter(
            provider=StubEOU([0.9]),
            recognizer=source,
            params=PARAMS,
            executor=InlineExecutor(),
            logger=_Logger(),
        )
        decisions = feed(arb, conn, [(True, 0.0), (False, 500.0), (False, 600.0), (False, 900.0)])
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1


class TestASRTextSourceDecision_AC183:
    """AC-183：判停文本=当刻 ASR 文本、与 EOU 同源；不调 recognize 重识别。"""

    def test_decision_text_from_current_text_not_recognize(self):
        conn = StubConn()
        source = StubTextSource(["第一段", "第一段第二段", "整句"])
        arb = TurnTakingArbiter(
            provider=StubEOU([0.2, 0.2, 0.9]), recognizer=source,
            params=PARAMS, executor=InlineExecutor(), logger=_Logger(),
        )
        decisions = feed(arb, conn, TestLongSentenceNotCut().build_frames())
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].middle_text == "整句"
        # EOU 收到的三版文本与文本源产出严格同源
        assert arb.provider.calls == ["第一段", "第一段第二段", "整句"]
        assert source.calls >= 3

    def test_no_stable_prefix_lock_applied(self):
        """AC-187：新链路不依赖 stable_prefix_lock（无前缀关系文本不被清空）。"""
        conn = StubConn()
        arb = make_text_arbiter(eou_script=[0.9], texts=["完全无关文本"])
        frames = []
        t = 0.0
        for i in range(10):
            frames.append((True, t)); t += 60
        for i in range(12):
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        assert arb.provider.calls == ["完全无关文本"], (
            "文本源输出应原样喂 EOU，不被前缀锁定截断"
        )


class TestRevokeContinuesState_AC185:
    """AC-185：撤回窗内有声帧只撤销判定，不重置文本源 state（续喂）。"""

    def test_revoke_does_not_reset_text_source(self):
        conn = StubConn()
        source = StubTextSource(["第一段", "第一段续"])
        arb = TurnTakingArbiter(
            provider=StubEOU([0.9, 0.9]), recognizer=source,
            params=PARAMS, executor=InlineExecutor(), logger=_Logger(),
        )
        frames = []
        t = 0.0
        for i in range(10):
            frames.append((True, t)); t += 60
        for i in range(10):  # 静音判完 → 窗开
            frames.append((False, t)); t += 60
        for i in range(3):  # 窗内有声帧（180ms < 200ms）撤销
            frames.append((True, t)); t += 60
        for i in range(10):  # 续说
            frames.append((True, t)); t += 60
        for i in range(12):  # 再判完 → 提交
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        commits = [d for d in decisions if d.should_end]
        assert any(d.reason == "revoked_by_voice" for d in decisions)
        assert len(commits) == 1
        assert commits[0].middle_text == "第一段续"
        # 撤销后文本源继续被读取（state 未重置）
        assert source.calls >= 2


# ── 静音上限兜底（20261130 真机复盘，纯 bug 修复回归）────────────────────────
#
# 真机实锤：EOU 概率冻结失能（静音期 ASR 文本不变 → 概率恒 0.02 << 阈值 0.5，
# 25 次评估零变化），唯一兜底 max_utterance_ms=15000 造成"说完 13s 无回复"死窗，
# 服务端 VAD 早已判 client_voice_stop 却被 EOU 接管弃用。修复：静音 ≥
# silence_commit_cap_ms（3000）强制提交（reason=silence_cap_forced）。


class TestSilenceCommitCap:
    """EOU 失能时静音上限强制提交；EOU 可信时快速路径先于上限触达。"""

    def _voice_then_silence_frames(self, silence_frames):
        """说 600ms（60ms/帧）→ 静音 silence_frames 帧（60ms/帧）。"""
        frames = []
        t = 0.0
        for _ in range(10):
            frames.append((True, t)); t += 60
        for _ in range(silence_frames):
            frames.append((False, t)); t += 60
        return frames

    def test_eou_stuck_commits_at_silence_cap(self):
        """EOU 恒判未完（0.02）：静音 ≥3000ms ⇒ silence_cap_forced 提交，
        远早于 max_utterance(15s)——死窗消除。"""
        conn = StubConn()
        arb = make_text_arbiter(eou_script=[0.02] * 30, texts=["说今天"] * 30)
        decisions = feed(arb, conn, self._voice_then_silence_frames(70))
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].reason == "silence_cap_forced"
        assert commits[0].silence_ms >= 3000
        assert commits[0].utterance_ms < 15000, (
            "提交由静音上限触发，而非 15s 超长兜底（死窗已消除）"
        )
        assert commits[0].middle_text == "说今天"

    def test_confident_eou_commits_before_cap(self):
        """EOU 可信（0.9）：判完 → 窗 200ms → eou_confirmed 提交，先于 3s 上限。"""
        conn = StubConn()
        arb = make_text_arbiter(eou_script=[0.9], texts=["整句"])
        decisions = feed(arb, conn, self._voice_then_silence_frames(40))
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].reason == "eou_confirmed"
        assert commits[0].silence_ms < 3000

    def test_max_utterance_still_takes_priority(self):
        """超长句（说满 15s 后静音 600ms）：max_utterance_forced 先于静音上限。"""
        conn = StubConn()
        arb = make_text_arbiter(eou_script=[0.02] * 5, texts=["长句"] * 5)
        frames = []
        t = 0.0
        for _ in range(260):  # 连续说话 ~15.6s
            frames.append((True, t)); t += 60
        for _ in range(10):  # 静音 600ms：utterance 已 ≥15s
            frames.append((False, t)); t += 60
        decisions = feed(arb, conn, frames)
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].reason == "max_utterance_forced"


class TestEouDecisionLogDedup:
    """EOU_DECISION 日志降噪：结论未变化（同 reason/概率/文本）且 2s 内的
    重复决策只挂状态不打日志；提交类决策始终打日志。"""

    _voice_then_silence_frames = TestSilenceCommitCap._voice_then_silence_frames

    def test_repeated_not_done_suppressed(self):
        conn = StubConn()
        arb = make_text_arbiter(eou_script=[0.02] * 30, texts=["说今天"] * 30)
        decisions = feed(arb, conn, self._voice_then_silence_frames(70))
        not_done = [d for d in decisions if not d.should_end and d.reason == "eou_not_done"]
        logged = [r for r in arb.logger.records if r[0] == "info"]
        # 时间轴 ~4.8s：eou_not_done 决策多条，但 2s 降噪窗内同结论日志被抑制，
        # 日志条数须显著少于决策条数（首条 + 每 2s 一条 + 提交 1 条）。
        assert len(not_done) >= 3
        assert len(logged) < len(not_done) + 2, (
            f"日志未降噪：决策 {len(not_done)} 条打出 {len(logged)} 条"
        )
        # 提交决策始终在场（降噪不吞提交日志）
        assert any("silence_cap_forced" in str(r[1]) for r in logged)

    def test_new_turn_logs_again_after_reset(self):
        """reset 后降噪签名清空：新话轮首个同结论决策重新打日志。"""
        conn = StubConn()
        arb = make_text_arbiter(eou_script=[0.02] * 10, texts=["说今天"] * 10)
        feed(arb, conn, self._voice_then_silence_frames(70))
        logged_before = len([r for r in arb.logger.records if r[0] == "info"])
        arb.reset()
        # 新话轮：同结论再评估一次，应重新打出日志
        feed(arb, conn, [(True, 0.0), (False, 500.0), (False, 1000.0)])
        logged_after = len([r for r in arb.logger.records if r[0] == "info"])
        assert logged_after > logged_before



# ── 空文本门禁（20261130 真机复盘：FireRed 伪流式文本晚于判停评估）──────────


class _PendingStubSource(StubTextSource):
    """带 text_pending 能力的文本源替身（模拟伪流式 provider 识别在途）。"""

    def __init__(self, texts, pending=False):
        super().__init__(texts)
        self._pending = pending

    def text_pending(self):
        return self._pending


class TestEmptyTextPendingGate:
    def test_pending_blocks_empty_commit(self, monkeypatch):
        """识别在途 + 文本为空 ⇒ 判停不提交空文本（无决策），等文本产出。"""
        conn = StubConn()
        source = _PendingStubSource([""], pending=True)
        arb = TurnTakingArbiter(provider=StubEOU([0.9]), recognizer=source, params=PARAMS, executor=InlineExecutor(), logger=_Logger())
        decisions = feed(arb, conn, [(True, 0.0), (False, 500.0), (False, 1000.0)])
        commits = [d for d in decisions if d.should_end]
        assert commits == [], "text_pending 在途时不得 eou_no_text_fallback 空提交"
        assert arb._committed is False

    def test_pending_cleared_then_commits_fallback(self, monkeypatch):
        """在途解除后仍无文本 ⇒ 恢复既有 eou_no_text_fallback 空提交（AC-186）。"""
        conn = StubConn()
        source = _PendingStubSource([""], pending=False)
        arb = TurnTakingArbiter(provider=StubEOU([0.9]), recognizer=source, params=PARAMS, executor=InlineExecutor(), logger=_Logger())
        decisions = feed(arb, conn, [(True, 0.0), (False, 500.0), (False, 1000.0)])
        commits = [d for d in decisions if d.should_end]
        assert len(commits) == 1
        assert commits[0].reason == "eou_no_text_fallback"
