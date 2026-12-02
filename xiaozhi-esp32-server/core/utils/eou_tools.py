"""EOU 判停链路中立工具（20261129_single-asr-turn-end T78）。

从 `core/providers/eou/incremental_asr.py`（CHK-3 删除）迁出判停仲裁器仍需要的
通用工具：单调时钟与评估节流器。与具体识别模型/识别器解耦，供 `turn_taking`
与 ASR base 复用。
"""
import time


def monotonic_ms() -> float:
    """单调毫秒时钟（判停时序统一时钟源，测试可注入替代）。"""
    return time.monotonic() * 1000.0


class EvaluationThrottle:
    """评估节流器（per-connection）：recheck_interval_ms 窗口内不重复评估。"""

    def __init__(self):
        self._last_run_ms = 0.0

    def due(self, now_ms: float, interval_ms: int) -> bool:
        if self._last_run_ms <= 0.0:
            return True
        return (now_ms - self._last_run_ms) >= interval_ms

    def mark(self, now_ms: float):
        self._last_run_ms = now_ms

    def reset(self):
        self._last_run_ms = 0.0
