# -*- coding: utf-8 -*-
"""共享切句能力单一真源（20261113_tts-stream T-17，AC-82 前置）。

被测对象：`core/utils/sentence_split.SentenceSplitter`——自 `tts/base.py`
`_get_segment_text` 原样提取（切句口径不变：首句标点集合 / 后续标点集合 /
标点剥离规则），供整句合成路径、流式路径的表情/字幕旁路与 F-14 表情扫描锚点
三条路径共用。

覆盖：
  · 行为零变更：对拍语料——首句按首逗号/顿号再分、后续按句尾标点切、
    剥离规则与处理游标推进与原实现语义逐句相等；
  · AC-82 机器锚点：同一段文本序列按不同投递粒度（逐字流式 vs 整句投递）
    切出的句序列**完全一致**（同一份切分规则被两条投递形态消费）；
  · raw 保留：`last_raw` 供表情扫描读原始句文本（20261113_refine-agent-expression
    既有锚点口径不回退）；
  · flush 语义：残段冲刷（等价原 `_process_remaining_text_stream` 口径）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import pytest

from core.utils.sentence_split import SentenceSplitter  # noqa: E402
from core.utils.textUtils import get_string_no_punctuation_or_emoji as STRIP  # noqa: E402

# 剥离口径 = 生产同源（标点+表情全剥离），不另造近似 lambda。


def feed_and_collect(splitter, texts, flush_at_end=False):
    out = []
    for t in texts:
        splitter.append(t)
    while True:
        seg = splitter.next_segment()
        if seg is None:
            break
        out.append(seg)
    if flush_at_end:
        seg = splitter.next_segment(flush=True)
        if seg:
            out.append(seg)
    return out


class TestZeroBehaviorChange:
    def test_first_sentence_splits_at_first_comma(self):
        """首句口径：句尾「！」前若存在更早的「，」last 出现点则在逗号处切（更早出声）。"""
        sp = SentenceSplitter(strip_fn=STRIP)
        sp.append("😆哈喽，你来啦！")
        segs = feed_and_collect(sp, [], flush_at_end=True)
        assert segs == ["哈喽", "你来啦"]

    def test_subsequent_sentences_by_terminal_punct(self):
        sp = SentenceSplitter(strip_fn=STRIP)
        segs = feed_and_collect(sp, ["今天天气不错。你想去哪儿玩？我有想法！"])
        # 剥离口径=原实现（仅去首尾标点/表情/空格；「？」不在剥离集、内部标点保留）
        assert segs == ["今天天气不错", "你想去哪儿玩？", "我有想法"]

    def test_first_comma_only_first_sentence(self):
        """首句切分后回到句尾标点口径（后续逗号不切）。"""
        sp = SentenceSplitter(strip_fn=STRIP)
        segs = feed_and_collect(sp, ["好，第一句。后面，逗号不切！"])
        # 切分点=各标点 rfind（最后一次出现）取最早：本例「。」(4) 早于「，」last (7)，
        # 故在「。」切；剥离仅去首尾（内部「，」保留）
        assert segs == ["好，第一句", "后面，逗号不切"]

    def test_no_punct_holds_until_flush(self):
        sp = SentenceSplitter(strip_fn=STRIP)
        assert feed_and_collect(sp, ["还没说完"]) == []
        assert feed_and_collect(sp, [], flush_at_end=True) == ["还没说完"]

    def test_raw_preserved_for_emote_scan(self):
        """last_raw 保留原始句文本（含表情/标点）——F-14 扫描锚点口径。"""
        sp = SentenceSplitter(strip_fn=STRIP)
        raws = []
        sp.append("😆哈喽，你来啦！")
        while True:
            seg = sp.next_segment()
            if seg is None:
                break
            raws.append(sp.last_raw)
        assert raws[0].startswith("😆哈喽，"), f"首段 raw 应含表情与逗号: {raws!r}"
        assert raws[1] == "你来啦！"

    def test_round_reset_restores_first_sentence_semantics(self):
        """轮复位：is_first 语义回到首句口径（原 FIRST 处理行为）。"""
        sp = SentenceSplitter(strip_fn=STRIP)
        feed_and_collect(sp, ["第一句。"])
        sp.reset()
        segs = feed_and_collect(sp, ["新，一轮。"], flush_at_end=True)
        assert segs == ["新", "一轮"]

    def test_strip_fn_identity_keeps_raw(self):
        """剥离函数可注入：恒等剥离时产物=原文（供对拍与特殊形态用）。"""
        sp = SentenceSplitter(strip_fn=lambda s: s)
        segs = feed_and_collect(sp, ["你好。"], flush_at_end=True)
        assert segs == ["你好。"]


class TestStreamingOfflineParity:
    """AC-82 机器锚点：两种投递粒度句序列完全一致。"""

    CORPUS = [
        "😆哈喽，你来啦！今天想聊点什么？",
        "我先说说今天的趣事。早上出门，看见一只猫在晒太阳，太可爱了！",
        "然后呢，我们去吃了好吃的。你觉得怎么样？",
    ]

    def _collect_streaming(self):
        """流式形态：逐字投递（LLM 增量 chunk 的极端粒度）。"""
        sp = SentenceSplitter(strip_fn=STRIP)
        out = []
        for text in self.CORPUS:
            for ch in text:
                sp.append(ch)
                while True:
                    seg = sp.next_segment()
                    if seg is None:
                        break
                    out.append(seg)
        return out

    def _collect_whole(self):
        """整句形态：整段一次投递。"""
        sp = SentenceSplitter(strip_fn=STRIP)
        out = []
        for text in self.CORPUS:
            sp.append(text)
            while True:
                seg = sp.next_segment()
                if seg is None:
                    break
                out.append(seg)
        sp2_last = sp.next_segment(flush=True)
        if sp2_last:
            out.append(sp2_last)
        return out

    def test_two_delivery_granularities_identical(self):
        streaming = self._collect_streaming()
        whole = self._collect_whole()
        assert streaming == whole, (
            f"两形态句序列必须完全一致（AC-82）\n streaming={streaming}\n whole={whole}"
        )
        assert streaming, "语料应切出非空句序列"

    def test_corpus_covers_first_and_subsequent(self):
        """语料覆盖首句/后续/表情/标点剥离全口径。"""
        segs = self._collect_whole()
        assert any("趣事" in s for s in segs)
        assert all("😆" not in s for s in segs), "剥离规则应去除表情"
