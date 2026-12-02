"""共享切句能力单一真源（20261113_tts-stream T-17，design §3.4）。

自 `core/providers/tts/base.py` 的 `_get_segment_text` 原样提取，切句口径不变
（首句标点集合 / 后续标点集合 / 标点剥离规则）。三条消费路径（design §3.4 冻结）：
  ① 整句合成路径（Kokoro 离线回退，行为零变更）；
  ② 流式路径的表情/字幕旁路（Piper 流式 provider，T-18/T-19 消费）；
  ③ F-14 的表情扫描锚点（refine-agent-expression，`last_raw` 读原始句文本）。

流式形态与整句形态投递同一份切分规则，句序列逐句相等（AC-82 对拍锚点见
tests/test_sentence_split.py）。
"""

from typing import Callable, List, Optional


class SentenceSplitter:
    """有状态切句器：增量 append 文本、逐句产出剥离后的播报句。

    - 首句口径更细（首逗号/顿号即切，更早出声）；首句产出后回到句尾标点口径；
    - `next_segment(flush=True)` 冲刷残段（等价原 `_process_remaining_text_stream`
      口径：剩余文本一次性剥离产出）；
    - `last_raw` 保留最近一次产出句的原始文本（含表情/标点），供表情扫描锚点
      与字幕/上报侧消费。
    """

    # 与原实现一致的标点集合（口径冻结，改动须走新一轮需求）
    PUNCTUATIONS = ("。", "？", "?", "！", "!", "；", ";", "：")
    FIRST_PUNCTUATIONS = (
        "，", "~", "、", ",", "。",
        "？", "?", "！", "!", "；", ";", "：",
    )

    def __init__(self, strip_fn: Callable[[str], str]):
        self.strip_fn = strip_fn
        self._buffer: List[str] = []
        self._processed_chars = 0
        self._first_sentence = True
        self.last_raw = ""

    def reset(self):
        """新一轮复位（等价原 FIRST 消息处理行为）。"""
        self._buffer.clear()
        self._processed_chars = 0
        self._first_sentence = True
        self.last_raw = ""

    def append(self, text: str):
        if text:
            self._buffer.append(text)

    def next_segment(self, flush: bool = False) -> Optional[str]:
        """产出下一个播报句（已剥离）；无完整句且未 flush 时返回 None。"""
        full_text = "".join(self._buffer)
        current_text = full_text[self._processed_chars:]
        punct_set = self.FIRST_PUNCTUATIONS if self._first_sentence else self.PUNCTUATIONS
        last_punct_pos = -1
        for punct in punct_set:
            pos = current_text.rfind(punct)
            if (pos != -1 and last_punct_pos == -1) or (
                pos != -1 and pos < last_punct_pos
            ):
                last_punct_pos = pos

        if last_punct_pos != -1:
            segment_raw = current_text[: last_punct_pos + 1]
            self.last_raw = segment_raw
            segment = self.strip_fn(segment_raw)
            self._processed_chars += len(segment_raw)
            if self._first_sentence:
                self._first_sentence = False
            return segment
        if flush and current_text:
            # 残段冲刷：剩余文本一次性剥离产出（与主分支同口径，表情不进 TTS 文本）
            self.last_raw = current_text
            segment = self.strip_fn(current_text)
            self._processed_chars += len(full_text)
            self._first_sentence = True
            return segment
        return None

    def flush(self) -> Optional[str]:
        """冲刷残段（语义糖，等价 next_segment(flush=True)）。"""
        return self.next_segment(flush=True)
