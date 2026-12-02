# -*- coding: utf-8 -*-
"""按播报分句同步下发表情（20261113_refine-agent-expression T-14，AC-73~77 单元档；
解析口径换代 20261116_standard-emotion-set AC-108/113）。

被测对象：
  · `textUtils.send_emote_for_sentence`：分句锚点扫描——逐句文本扫表情符号
    （主题卡 symbol ∪ 真源兜底符号）、按当前主题卡解析为形象名、经既有 send_emote
    下发、同形象连续不重复（去重键=形象名）、相邻下发最小间隔（配置驱动）、
    features.emoji=false 不下发；
  · `textUtils.finish_round_emote`：整轮无表情 ⇒ 默认符号 🙂 走同一主题解析
    （卡有 🙂 → 发其形象名；无卡 → 不发送不崩溃，AC-108）；
  · DTO 来源标记：`TTSMessageDTO.emote_scan`——LLM 流式文本默认 True、
    `tts_one_sentence`（工具 say 文本）与 speak_txt 的 LAST 为 False（工具轮次不扫）；
  · AC-76：交 TTS 文本零表情（分句锚点既有剥离函数断言）。

替身口径：device_theme.get_current_theme_cards → conn.theme_cards（内存双主题卡表，
不读写 data/xiaozhi 索引与运行库）；卡解析仍走真源文件直读（不打桩）。
端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import asyncio
import time

import pytest

from core.utils import device_theme  # noqa: E402
from core.utils import textUtils  # noqa: E402
from core.providers.tts.base import TTSProviderBase  # noqa: E402
from core.providers.tts.dto.dto import (  # noqa: E402
    TTSMessageDTO,
    ContentType,
    SentenceType,
)

# 双主题卡表（AC-108：同符号随主题解析为不同形象名；expr=形象名）
ALPHA_CARDS = [
    {"symbol": "🙂", "expr": "alpha_smile", "name": "微笑", "desc": "alpha 微笑卡"},
    {"symbol": "😆", "expr": "alpha_cheer", "name": "大笑", "desc": "alpha 大笑卡"},
    {"symbol": "😔", "expr": "alpha_sad", "name": "低落", "desc": "alpha 低落卡"},
    {"symbol": "😍", "expr": "alpha_love", "name": "爱慕", "desc": "alpha 爱慕卡"},
    {"symbol": "😲", "expr": "alpha_surprise", "name": "惊讶", "desc": "alpha 惊讶卡"},
    {"symbol": "😂", "expr": "alpha_tearsjoy", "name": "笑泪", "desc": "alpha 笑泪卡"},
    {"symbol": "😅", "expr": "alpha_cheer", "name": "憨笑", "desc": "与 😆 同形象（去重键=形象名夹具）"},
]
BETA_CARDS = [
    {"symbol": "🙂", "expr": "beta_smile", "name": "微笑", "desc": "beta 微笑卡"},
    {"symbol": "😆", "expr": "beta_cheer", "name": "欢呼", "desc": "beta 欢呼卡"},
    {"symbol": "😔", "expr": "beta_sad", "name": "沮丧", "desc": "beta 沮丧卡"},
    {"symbol": "😴", "expr": "beta_sleepy", "name": "打盹", "desc": "beta 独有（alpha 无此卡）"},
]


class _Logger:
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


class _WS:
    def __init__(self):
        self.frames = []

    async def send(self, msg):
        self.frames.append(msg)


class StubConn:
    def __init__(self, features=None, config=None, cards=None):
        self.logger = _Logger()
        self.websocket = _WS()
        self.session_id = "t14-session"
        self.sentence_id = "round-1"
        self.features = features
        self.config = config or {}
        self._emote_scan_state = None
        self._emote_round_is_chat = True  # 默认模拟聊天轮（生产由 chat 轮起点置位）
        self.theme_cards = cards if cards is not None else ALPHA_CARDS


@pytest.fixture(autouse=True)
def _theme_cards_lookup(monkeypatch):
    """device_theme.get_current_theme_cards → conn.theme_cards（§1.12 判定替身）。"""
    monkeypatch.setattr(
        device_theme, "get_current_theme_cards",
        lambda conn: getattr(conn, "theme_cards", []),
    )


def emote_frames(conn):
    import json

    out = []
    for msg in conn.websocket.frames:
        data = json.loads(msg)
        if data.get("type") == "emote":
            out.append(data["emotion"])
    return out


def sent_of(conn, text):
    return asyncio.run(textUtils.send_emote_for_sentence(conn, text))


# ── AC-74 语义沿用 + AC-108 换代：分句扫描按当前主题卡解析 ─────────────────


class TestPerSentenceSync:
    def test_AC108_8_same_symbol_different_expr_per_theme(self):
        """AC-108：同符号随主题解析为不同形象名（alpha/beta 两主题对照）。"""
        alpha = StubConn(cards=ALPHA_CARDS)
        assert sent_of(alpha, "😆哈喽，你来啦！") == 1
        beta = StubConn(cards=BETA_CARDS)
        assert sent_of(beta, "😆哈喽，你来啦！") == 1
        assert emote_frames(alpha) == ["alpha_cheer"]
        assert emote_frames(beta) == ["beta_cheer"]

    def test_AC108_8_multi_symbol_in_text_order(self):
        """同句内多符号：按出现次序解析并逐一经主题卡下发。"""
        conn = StubConn(cards=ALPHA_CARDS)
        sent_of(conn, "😲你居然全答对了😂")
        assert emote_frames(conn) == ["alpha_surprise", "alpha_tearsjoy"]

    def test_AC108_8_unknown_symbol_skipped(self):
        """主题外符号忽略（alpha 无 😴 卡）：跳过不发送，不阻断句内后续符号。"""
        conn = StubConn(cards=ALPHA_CARDS)
        assert sent_of(conn, "😴困了…不过😆听到你来我精神了") == 1
        assert emote_frames(conn) == ["alpha_cheer"]

    def test_AC108_8_fallback_symbol_out_of_theme_not_sent(self):
        """符号仅在真源兜底集而主题无卡 → 解析 None → 不发送（静默）。"""
        conn = StubConn(cards=ALPHA_CARDS)
        assert sent_of(conn, "📢广播一下") == 0  # 📢 在真源 symbol_fallback，alpha 卡表无
        assert emote_frames(conn) == []

    def test_one_face_per_turn_boundary_respects_round(self):
        """轮切换后上一轮形象不延续去重（每轮开头表情保兜底语义）。"""
        conn = StubConn(cards=ALPHA_CARDS)
        sent_of(conn, "🙂在呢")           # round-1
        conn.sentence_id = "round-2"      # 新一轮
        assert sent_of(conn, "🙂在呢") == 1  # 跨轮不沿用去重
        assert emote_frames(conn) == ["alpha_smile", "alpha_smile"]


# ── AC-75 去抖语义（去重键=形象名）+ 轮末 🙂 主题解析兜底 ──────────────────


class TestDedupeAndFallback:
    def test_AC113_2_dedupe_key_is_expr_name(self):
        """去重键由情绪名改为解析出的形象名：同形象跨句不重复发送。"""
        conn = StubConn(cards=ALPHA_CARDS)
        sent_of(conn, "🙂在呢，怎么了？")
        assert sent_of(conn, "🙂慢慢说，我听着。") == 0
        assert emote_frames(conn) == ["alpha_smile"]

    def test_AC113_2_dedupe_across_symbols_sharing_expr(self):
        """不同符号解析出同形象（😅/😆 → alpha_cheer）→ 同形象不重复发送。"""
        conn = StubConn(cards=ALPHA_CARDS)
        assert sent_of(conn, "😅有点尴尬") == 1
        assert sent_of(conn, "😆哈哈逗死我了") == 0
        assert emote_frames(conn) == ["alpha_cheer"]

    def test_AC108_8_round_fallback_resolves_theme_expr(self):
        """整轮无符号 ⇒ 轮末 🙂 按主题卡解析下发其形象名，恰一次（重复调用不重发）。"""
        conn = StubConn(cards=ALPHA_CARDS)
        sent_of(conn, "今天天气不错。")
        sent_of(conn, "你想聊点什么？")
        assert emote_frames(conn) == []
        asyncio.run(textUtils.finish_round_emote(conn))
        assert emote_frames(conn) == ["alpha_smile"]
        # 重复调用不重复下发（恰一次）
        asyncio.run(textUtils.finish_round_emote(conn))
        assert emote_frames(conn) == ["alpha_smile"]

    def test_AC108_8_round_fallback_no_card_not_sent(self):
        """主题无 🙂 卡 / 无主题 → 轮末解析 None → 不发送、不崩溃（AC-108）。"""
        no_smile_cards = [c for c in ALPHA_CARDS if c["symbol"] != "🙂"]
        conn = StubConn(cards=no_smile_cards)
        sent_of(conn, "今天天气不错。")
        asyncio.run(textUtils.finish_round_emote(conn))  # 不抛
        assert emote_frames(conn) == []
        # 无主题（空卡表）同口径
        conn2 = StubConn(cards=[])
        sent_of(conn2, "今天天气不错。")
        asyncio.run(textUtils.finish_round_emote(conn2))  # 不抛
        assert emote_frames(conn2) == []

    def test_fallback_not_fired_when_emoji_sent(self):
        conn = StubConn(cards=ALPHA_CARDS)
        sent_of(conn, "😆来了来了！")
        asyncio.run(textUtils.finish_round_emote(conn))
        assert emote_frames(conn) == ["alpha_cheer"]


# ── AC-77：三类边界（emoji 关闭 / 旧设备缺省 / 工具轮次标记）────────────────


class TestBoundaries:
    def test_emoji_disabled_no_send(self):
        """features.emoji=false ⇒ 不下发（语义零变更，全静默）。"""
        conn = StubConn(features={"emoji": False}, cards=ALPHA_CARDS)
        assert sent_of(conn, "😆你好呀") == 0
        asyncio.run(textUtils.finish_round_emote(conn))
        assert emote_frames(conn) == []

    def test_legacy_device_default_features_scan_on(self):
        """旧设备缺省 features（None）⇒ 默认开启（与既有行为一致）。"""
        conn = StubConn(features=None, cards=ALPHA_CARDS)
        assert sent_of(conn, "😆你好呀") == 1
        assert emote_frames(conn) == ["alpha_cheer"]

    def test_min_send_interval_config_driven(self):
        """相邻下发最小间隔（配置驱动；默认 0 不启用，语义零变更）。"""
        conn = StubConn(config={"emoji_min_send_interval_ms": 10000},
                        cards=ALPHA_CARDS)
        sent_of(conn, "😆第一句")
        assert sent_of(conn, "😔第二句") == 0, "间隔内不同形象也应被节流"
        assert emote_frames(conn) == ["alpha_cheer"]
        # 间隔耗尽后恢复
        state = conn._emote_scan_state
        state["last_sent_ms"] = (time.monotonic() * 1000) - 10001
        assert sent_of(conn, "😔第三句") == 1
        assert emote_frames(conn) == ["alpha_cheer", "alpha_sad"]

    def test_tool_say_rounds_marked_no_scan(self):
        """工具 say 文本经 tts_one_sentence ⇒ DTO 标记 emote_scan=False（工具轮次不扫）。"""
        provider = _MinimalTTS()
        conn = StubConn(cards=ALPHA_CARDS)
        provider.conn = conn
        provider.tts_one_sentence(conn, ContentType.TEXT, content_detail="好的，开始播放音乐。")
        dtos = []
        while not provider.tts_text_queue.empty():
            dtos.append(provider.tts_text_queue.get_nowait())
        for dto in dtos:
            assert dto.emote_scan is False, "tts_one_sentence 产出的 DTO 应标记不扫描"


class _MinimalTTS(TTSProviderBase):
    """仅承载 tts_one_sentence 逻辑的最小 TTS 替身。"""

    def __init__(self):
        import queue as _queue

        self.tts_text_queue = _queue.Queue()
        self.conn = None

    async def text_to_speak(self, text, output_file):
        return b""


# ── AC-76：交 TTS 文本零表情（分句锚点剥离函数）────────────────────────────


class TestStripForTTS:
    def test_segment_strip_removes_emoji(self):
        stripped = textUtils.get_string_no_punctuation_or_emoji("🙂今天天气不错。")
        assert "🙂" not in stripped
        for ch in stripped:
            assert not textUtils.is_emoji(ch)

    def test_chat_llm_text_dtos_default_scan_on(self):
        """LLM 流式文本 DTO 默认 emote_scan=True（聊天轮扫描口径）。"""
        dto = TTSMessageDTO(
            sentence_id="r1", sentence_type=SentenceType.MIDDLE,
            content_type=ContentType.TEXT, content_detail="😆嗨",
        )
        assert dto.emote_scan is True
