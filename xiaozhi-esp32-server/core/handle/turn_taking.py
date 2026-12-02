"""话轮结束判停协调器（20261113_asr-eot T-09 → 20261129_single-asr-turn-end T78 → 20261202_judge-driven-asr）。

三阈值判停架构（20261202 用户裁定）：
  ① 静音 ≥ silence_to_evaluate_ms（默认 400ms）⇒ 判停评估：先经 ensure_text()
     把伪流式 provider 识别推进到当前累积音频（判停线程内同步），再以最新文本
     喂 EOU 语义模型判说完与否（概率 ≥ eou_threshold=0.5）；没说完继续听；
  ② 判完开「可撤回提交窗」（commit_delay_ms=200），窗内任一声帧撤销、续累积；
  ③ EOU 一直不过 ⇒ 静音 ≥ silence_commit_cap_ms（3000）强制提交；
     utterance ≥ max_utterance_ms（15000）另有超长句兜底。

20261129 统一链路：**仅适用具备流式文本输出能力（`current_text()`）的 provider**
（本地流式 / 云端流式）；`recognizer` 接口 `current_text()` 返回当刻累计文本。
不再整段重跑识别、不再 stable_prefix_lock（AC-182/183/184/187）；判停通过的
文本即送大模型的同一份（不二次解码）。20261129 纠偏（AC-189）：非流式 provider
（无 `current_text()`，如 qwen3_asr_flash / sherpa_onnx_local）不装配本仲裁器、
退化既有 VAD 静音阈值上传；旧 `recognize(pcm)` 兼容分支已删除（对只有
`speech_to_text` 的 provider 必然抛 AttributeError，实测触发 EOU_FALLBACK）。

约束（design §3.18 / 冻结口径）：
  - EOU 推理跑判停专用单线程（进程级共享、串行），不阻塞事件循环；
  - EOU 推理异常 ⇒ 连接级降级标记 + 告警日志，此后返回 None 交既有静音阈值
    路径（AC-92，行为不劣于现状）；
  - 判停决策 TurnEndDecision 只挂 conn + 结构化日志供观测（AC-94），
    **不进对话**（本模块不触碰任何对话历史/大模型入口）；
  - 提交去重：同一累积段只产出一次提交决策，commit 后须由调用方 reset()。
"""

import threading
from concurrent.futures import Future, ThreadPoolExecutor
from dataclasses import dataclass, field
from typing import List, Optional, Tuple

from config.logger import setup_logging
from core.utils.eou_tools import EvaluationThrottle, monotonic_ms

TAG = __name__
logger = setup_logging()

DEFAULT_PARAMS = {
    "silence_to_evaluate_ms": 400,
    "recheck_interval_ms": 500,
    "commit_delay_ms": 200,
    "max_utterance_ms": 15000,
    "eou_threshold": 0.5,
    # 静音上限兜底（20261130 真机复盘）：EOU 概率冻结失能时（静音期 ASR 文本不变
    # → 概率恒低于阈值、永不进提交窗），既有唯一兜底 max_utterance_ms=15000 造成
    # "说完 13s 无回复"死窗；静音超此上限即强制提交，衔接服务端 VAD 判停口径。
    "silence_commit_cap_ms": 3000,
}


def should_attach_eou(asr) -> bool:
    """EOU 文本判停装配门禁（AC-189，2026-11-29 纠偏）。

    唯一判据是 ASR provider 是否暴露 ``current_text()`` 流式文本源：
    具备则装配文本判停（本地流式 / 云端流式），不具备则退化既有 VAD
    静音阈值上传链路、零 EOU 介入（非流式 provider 无增量文本，旧
    ``recognize([])`` 兼容分支对其必然抛 AttributeError）。
    """
    return callable(getattr(asr, "current_text", None))

# 判停专用单线程（进程级共享；单连接串行由单 worker 天然保证）
_EOU_JUDGE_EXECUTOR: Optional[ThreadPoolExecutor] = None
_EXECUTOR_LOCK = threading.Lock()


def get_eou_judge_executor() -> ThreadPoolExecutor:
    global _EOU_JUDGE_EXECUTOR
    with _EXECUTOR_LOCK:
        if _EOU_JUDGE_EXECUTOR is None:
            _EOU_JUDGE_EXECUTOR = ThreadPoolExecutor(
                max_workers=1, thread_name_prefix="eou-judge"
            )
        return _EOU_JUDGE_EXECUTOR


@dataclass
class TurnEndDecision:
    """判停结构化决策（AC-94）：仅供观测与后续消费、不进对话。"""

    should_end: bool
    reason: str
    middle_text: str = ""
    final_text: Optional[str] = None  # 提交后由链路回填最终识别文本
    eou_prob: Optional[float] = None
    silence_ms: float = 0.0
    utterance_ms: float = 0.0
    timestamp_ms: float = field(default_factory=monotonic_ms)

    def to_log_dict(self) -> dict:
        return {
            "should_end": self.should_end,
            "reason": self.reason,
            "middle_text": self.middle_text,
            "final_text": self.final_text,
            "eou_prob": self.eou_prob,
            "silence_ms": round(self.silence_ms, 1),
            "utterance_ms": round(self.utterance_ms, 1),
            "timestamp_ms": round(self.timestamp_ms, 1),
        }


class TurnTakingArbiter:
    """单连接判停状态机：idle → speaking →(静音评估)→ 窗 → 提交 → idle。

    事件循环内 on_audio_frame() 快速推进状态（非阻塞）；推理经判停专用线程
    异步执行，后续帧轮询消费 future 结果。
    """

    def __init__(self, provider, recognizer, params=None, executor=None, logger=None):
        self.provider = provider
        self.recognizer = recognizer
        self.params = {**DEFAULT_PARAMS, **(params or {})}
        self.executor = executor or get_eou_judge_executor()
        self.logger = logger or setup_logging()
        # 连接级降态：provider/recognizer 缺席或推理异常后置真，交既有路径
        self.degraded = provider is None or recognizer is None
        self._committed = False
        self._utterance_start_ms: Optional[float] = None
        self._last_voice_ms: Optional[float] = None
        self._prev_middle = ""
        self._eval_future: Optional[Future] = None
        self._throttle = EvaluationThrottle()
        self._window_open_ms: Optional[float] = None
        self._window_prob: Optional[float] = None
        # EOU_DECISION 日志降噪（20261130 真机复盘）：EOU 失能时 eou_not_done
        # 每 500ms 刷同一条；结论未变化且 2s 内的重复决策只挂状态不打日志。
        self._log_dedup_window_ms = 2000
        self._last_log_sig: Optional[tuple] = None
        self._last_log_ms = 0.0

    # ── 事件入口（事件循环内调用，非阻塞）───────────────────────────────

    def on_audio_frame(self, conn, have_voice: bool, now_ms: float):
        """推进一帧；产出提交决策时返回 TurnEndDecision(should_end=True)，否则 None。"""
        if self.degraded:
            return None  # EOU 不可用：交既有静音阈值路径（AC-92）

        if have_voice:
            return self._on_voice(conn, now_ms)
        return self._on_silence(conn, now_ms)

    def reset(self):
        """新一轮话轮复位（提交后由调用方调用；commit 后有声帧亦自动复位）。"""
        self._committed = False
        self._utterance_start_ms = None
        self._last_voice_ms = None
        self._prev_middle = ""
        self._eval_future = None
        self._window_open_ms = None
        self._window_prob = None
        self._throttle.reset()
        self._last_log_sig = None  # 新话轮重新起算日志降噪

    # ── 内部状态转移 ────────────────────────────────────────────────

    def _on_voice(self, conn, now_ms: float):
        if self._committed:
            self.reset()  # 上一段已提交：新话轮
        if self._window_open_ms is not None:
            # 撤回窗内有声帧：撤销提交、续累积（不变量：不切走用户正说的话）
            decision = self._record(conn, TurnEndDecision(
                should_end=False, reason="revoked_by_voice",
                middle_text=self._prev_middle,
                silence_ms=max(0.0, now_ms - (self._last_voice_ms or now_ms)),
                utterance_ms=self._utterance_ms(now_ms),
                timestamp_ms=now_ms,
            ))
            self._window_open_ms = None
            self._window_prob = None
            self._eval_future = None  # 在途评估结果对续说已过期，弃用
            if self._utterance_start_ms is None:
                self._utterance_start_ms = now_ms
            self._last_voice_ms = now_ms
            return decision
        if self._utterance_start_ms is None:
            self._utterance_start_ms = now_ms
        self._last_voice_ms = now_ms
        return None

    def _on_silence(self, conn, now_ms: float) -> Optional[TurnEndDecision]:
        if self._committed or self._last_voice_ms is None:
            return None
        silence_ms = now_ms - self._last_voice_ms
        if silence_ms < self.params["silence_to_evaluate_ms"]:
            return None  # 说话尾帧，尚不触发评估
        utterance_ms = self._utterance_ms(now_ms)

        # 超长句兜底：utterance ≥ max_utterance_ms 且静音到期 ⇒ 强制提交（不等 EOU）
        if utterance_ms >= self.params["max_utterance_ms"]:
            return self._commit(
                conn, reason="max_utterance_forced", eou_prob=None,
                silence_ms=silence_ms, utterance_ms=utterance_ms, now_ms=now_ms,
            )

        # 静音上限兜底（20261130 真机复盘）：EOU 可信时上面的评估/提交窗路径
        # （~1.3s 内）先于此触达；EOU 失能（概率恒低于阈值）时按静音上限强制
        # 提交，恢复既有 VAD 判停的响应性、消除 13s 死窗。
        if silence_ms >= self.params["silence_commit_cap_ms"]:
            return self._commit(
                conn, reason="silence_cap_forced", eou_prob=self._window_prob,
                silence_ms=silence_ms, utterance_ms=utterance_ms, now_ms=now_ms,
            )

        if self._window_open_ms is not None:
            elapsed = now_ms - self._window_open_ms
            if elapsed >= self.params["commit_delay_ms"]:
                return self._commit(
                    conn, reason="eou_confirmed", eou_prob=self._window_prob,
                    silence_ms=silence_ms, utterance_ms=utterance_ms, now_ms=now_ms,
                )
            return None  # 窗内等待

        return self._drive_evaluation(conn, now_ms, silence_ms, utterance_ms)

    def _drive_evaluation(self, conn, now_ms, silence_ms, utterance_ms):
        """评估阶段：消费在途结果或按节流提交新一轮评估（EOU + 增量识别）。"""
        if self._eval_future is not None:
            if not self._eval_future.done():
                return None
            try:
                middle, raw_empty, prob = self._eval_future.result()
            except Exception as e:  # noqa: BLE001 — AC-92：推理异常 ⇒ 降级回退
                self._eval_future = None
                self.degraded = True
                self.logger.bind(tag="EOU_FALLBACK").warning(
                    f"EOU 推理异常，判停回退既有静音阈值路径: {type(e).__name__}: {e}"
                )
                return self._record(conn, TurnEndDecision(
                    should_end=False, reason="eou_error_fallback",
                    middle_text=self._prev_middle,
                    eou_prob=None,
                    silence_ms=silence_ms, utterance_ms=utterance_ms,
                    timestamp_ms=now_ms,
                ))
            self._eval_future = None
            self._prev_middle = middle
            if raw_empty and not middle:
                # 判停驱动识别后（20261202），评估读到的文本必为最新：空文本 =
                # 该话轮确实无可识别内容（VAD 误触/纯噪声）。保留 text_pending
                # 门禁兼容仍在途产出的纯流式 provider；否则交回既有语义——
                # 提交后由文本长度门自然丢弃（行为≈现状）。
                text_pending = getattr(self.recognizer, "text_pending", None)
                if text_pending is not None and text_pending():
                    return None
                return self._commit(
                    conn, reason="eou_no_text_fallback", eou_prob=None,
                    silence_ms=silence_ms, utterance_ms=utterance_ms, now_ms=now_ms,
                )
            if prob >= self.params["eou_threshold"]:
                self._window_open_ms = now_ms
                self._window_prob = prob
                return self._record(conn, TurnEndDecision(
                    should_end=False, reason="eou_done_window_open",
                    middle_text=middle, eou_prob=prob,
                    silence_ms=silence_ms, utterance_ms=utterance_ms,
                    timestamp_ms=now_ms,
                ))
            return self._record(conn, TurnEndDecision(
                should_end=False, reason="eou_not_done",
                middle_text=middle, eou_prob=prob,
                silence_ms=silence_ms, utterance_ms=utterance_ms,
                timestamp_ms=now_ms,
            ))

        if self._throttle.due(now_ms, self.params["recheck_interval_ms"]):
            self._eval_future = self.executor.submit(self._evaluate)
            self._throttle.mark(now_ms)
        return None

    # ── 判停专用线程内执行 ──────────────────────────────────────────

    def _evaluate(self) -> Tuple[str, bool, float]:
        """判停驱动识别 + ASR 文本源当刻文本 → EOU 概率（判停线程内串行）。

        20261202 用户裁定架构：评估前先经 `ensure_text()` 钩子把伪流式 provider
        的识别推进到当前累积音频（同步、判停线程内、解码串行锁），评估读到的
        文本必是最新——不再存在"判停早于文本产出"的竞态。纯流式 provider
        （无 ensure_text 钩子）文本天然实时，直接读。
        具备 `current_text()` 的 provider 文本直接喂 EOU、不做前缀锁定（AC-182/
        183/187）。非流式 provider 由装配门禁 `should_attach_eou` 拦截、不进入
        本仲裁器；旧 `recognize(pcm)` 兼容分支已删除（AC-189，2026-11-29 纠偏）。
        异常向上抛交降级。
        """
        ensure = getattr(self.recognizer, "ensure_text", None)
        if ensure is not None:
            ensure()
        raw = self.recognizer.current_text() or ""
        prob = self.provider.predict(raw) if raw else 0.0
        return raw, (not raw), prob

    # ── 提交与记录 ────────────────────────────────────────────────

    def _commit(self, conn, reason, eou_prob, silence_ms, utterance_ms, now_ms):
        decision = TurnEndDecision(
            should_end=True, reason=reason,
            middle_text=self._prev_middle, eou_prob=eou_prob,
            silence_ms=silence_ms, utterance_ms=utterance_ms, timestamp_ms=now_ms,
        )
        self._record(conn, decision)
        self._committed = True  # 提交去重：同一累积段只提交一次，reset 后开启新话轮
        self._eval_future = None
        self._window_open_ms = None
        self._window_prob = None
        return decision

    def _record(self, conn, decision: TurnEndDecision) -> TurnEndDecision:
        """AC-94：决策挂连接状态 + 结构化日志；不进对话（本模块无对话写入口）。

        20261130 真机复盘降噪：EOU 概率冻结失能时 eou_not_done 每 500ms 重复同一条，
        结论未变化（同 reason/概率/文本）且 2s 内的重复决策只挂状态不打日志；
        提交类决策（should_end=True）始终打日志。
        """
        try:
            conn.last_turn_decision = decision
        except Exception:  # noqa: BLE001 — 观测挂载失败不影响判停
            pass
        sig = (
            decision.should_end,
            decision.reason,
            None if decision.eou_prob is None else round(decision.eou_prob, 3),
            decision.middle_text,
        )
        now = monotonic_ms()
        if (
            decision.should_end
            or sig != self._last_log_sig
            or (now - self._last_log_ms) >= self._log_dedup_window_ms
        ):
            self.logger.bind(tag="EOU_DECISION").info(
                f"turn_end_decision={decision.to_log_dict()}"
            )
            self._last_log_sig = sig
            self._last_log_ms = now
        return decision

    def _utterance_ms(self, now_ms: float) -> float:
        if self._utterance_start_ms is None:
            return 0.0
        return max(0.0, now_ms - self._utterance_start_ms)
