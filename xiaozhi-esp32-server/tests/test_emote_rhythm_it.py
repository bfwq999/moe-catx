# -*- coding: utf-8 -*-
"""IT-11 提示词渲染 ↔ 分句 ↔ 情绪下发 ↔ 设备消费（20261113_refine-agent-expression；
解析口径换代 20261116_standard-emotion-set AC-107/108/113）。

装配同构（IP-11 声明）：
  · 生产模板渲染（真实 `PromptManager.build_enhanced_prompt`，不以读模板文件关键词
    或内存桩替代渲染产物）；
  · 生产分句入口（真实 `TTSProviderBase.tts_text_priority_thread` +
    `_get_segment_text` 分句、`send_emote_for_sentence` 扫描下发——分句产物不桩）；
  · 替身只换三缝：LLM 输出（测试注入带表情的句文本）、语音合成（`to_tts_stream`
    记录产句，不真合成音频——I/O 缝）、当前主题卡表（monkeypatch
    `device_theme.get_current_theme_cards` → 内存卡表，§1.12 判定缝；不读写
    data/xiaozhi 索引与运行库）；跨仓退役守护由既有 `test_emote_name_sync.py` /
    `test_server_emotion_sync.py` 承担；
  · 不起本地服务、不监听端口、不联网。

IP-11 断言 8 组：
  ① 渲染产物无冲突指令对、含禁默认 smile 指引与主动性触发、语言硬约束（AC-70）
  ② 两阶段占位符契约 + emoji_enabled 两分支（清单段按主题卡注入渲染）（AC-71）
  ③ 表情清单段经 {{expression_list}} 按主题卡渲染、逐行对拍
    （AC-107；旧「恰 23 条内联清单」契约已随 EMOJI_MAP 退役被 AC-107 取代）
  ④ 首句表情缺失 ⇒ 轮末兜底 🙂 按主题卡解析下发（AC-73）
  ⑤ 三句三种表情 ⇒ 下发 3 次、次序与句序一致、按主题卡解析的形象名一一对应（AC-74/75/108）
  ⑥ 相邻同表情只下发一次（去重键=形象名）、整轮无表情恰一次兜底（AC-75）
  ⑦ 交 TTS 文本零表情（AC-76）
  ⑧ 工具 say 轮次 / emoji_enabled=false 零多余下发；无主题 conn 零下发
    （AC-107/108）；旧设备缺省 features ⇒ 正常扫描（AC-77）
"""
import asyncio
import json
import os
import re
import threading

import pytest

SERVER_ROOT = __file__.rsplit("/tests/", 1)[0]

from core.utils import device_theme  # noqa: E402
from core.utils.prompt_manager import PromptManager  # noqa: E402
from core.utils import textUtils  # noqa: E402
from core.utils.expression_catalog import render_expression_list  # noqa: E402
from core.providers.tts.base import TTSProviderBase  # noqa: E402
from core.providers.tts.dto.dto import (  # noqa: E402
    TTSMessageDTO,
    ContentType,
    SentenceType,
)

# IT-11 主题卡表（AC-108 解析输入；expr=形象名，语义名刻意避开退役 23 名）
IT11_CARDS = [
    {"symbol": "🙂", "expr": "it11_smile", "name": "it11微笑", "desc": "IT-11 兜底卡"},
    {"symbol": "😆", "expr": "it11_laugh", "name": "it11大笑", "desc": "IT-11 大笑卡"},
    {"symbol": "😔", "expr": "it11_sad", "name": "it11低落", "desc": "IT-11 低落卡"},
    {"symbol": "😍", "expr": "it11_love", "name": "it11爱慕", "desc": "IT-11 爱慕卡"},
]


@pytest.fixture
def patch_theme_cards(monkeypatch):
    """device_theme.get_current_theme_cards → conn.theme_cards（§1.12 判定替身）。"""
    monkeypatch.setattr(
        device_theme, "get_current_theme_cards",
        lambda conn: getattr(conn, "theme_cards", []),
    )


# ── 装配替身（仅合成缝 + 下行缝）──────────────────────────────────────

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


class IT11Conn:
    def __init__(self, features=None, config=None, round_id="r1", cards=None):
        self.logger = _Logger()
        self.websocket = _WS()
        self.session_id = "it11"
        self.sentence_id = round_id
        self.features = features
        self.config = config or {}
        self.stop_event = threading.Event()
        self.client_abort = False
        self._emote_round_is_chat = True
        self._emote_scan_state = None
        self.theme_cards = cards if cards is not None else list(IT11_CARDS)

    def emotes(self):
        out = []
        for msg in self.websocket.frames:
            data = json.loads(msg)
            if data.get("type") == "emote":
                out.append(data["emotion"])
        return out


class IT11TTS(TTSProviderBase):
    """生产分句线程 + 合成缝替身（to_tts_stream 记录产句，不真出音频）。"""

    def __init__(self, conn):
        self.conn = conn
        from core.utils.sentence_split import SentenceSplitter
        from core.utils.textUtils import get_string_no_punctuation_or_emoji

        # 与生产基线同口径：共享切句单一真源（T-17 提取后基类委托此实例）
        self._splitter = SentenceSplitter(strip_fn=get_string_no_punctuation_or_emoji)
        self.tts_text_queue = __import__("queue").Queue()
        self.tts_audio_queue = __import__("queue").Queue()
        self.tts_text_buff = []
        self.processed_chars = 0
        self.current_sentence_id = None
        self.is_first_sentence = True
        self.tts_stop_request = False
        self.tts_audio_first_sentence = True
        # 与生产 __init__ 同口径（base.py L82-101）
        self.punctuations = ("。", "？", "?", "！", "!", "；", ";", "：")
        self.first_sentence_punctuations = ("，", "~", "、", ",", "。", "？", "?", "！", "!", "；", ";", "：")
        self._last_segment_raw = ""
        self.spoken_segments = []  # 合成缝记录：交 TTS 的文本（AC-76 断言对象）
        self.thread = None

    def start(self):
        self.thread = threading.Thread(
            target=self.tts_text_priority_thread, daemon=True
        )
        self.thread.start()

    def stop(self):
        self.conn.stop_event.set()
        if self.thread:
            self.thread.join(timeout=3)

    def to_tts_stream(self, text, opus_handler=None):  # 合成缝替身：记录产句
        self.spoken_segments.append(text)

    async def text_to_speak(self, text, output_file):  # 抽象缝占位
        return b""


def feed(tts, conn, round_id, sentences, final=True, emote_scan=True):
    tts.tts_text_queue.put(
        TTSMessageDTO(sentence_id=round_id, sentence_type=SentenceType.FIRST,
                      content_type=ContentType.ACTION)
    )
    for s in sentences:
        tts.tts_text_queue.put(
            TTSMessageDTO(sentence_id=round_id, sentence_type=SentenceType.MIDDLE,
                          content_type=ContentType.TEXT, content_detail=s,
                          emote_scan=emote_scan)
        )
    tts.tts_text_queue.put(
        TTSMessageDTO(sentence_id=round_id, sentence_type=SentenceType.LAST,
                      content_type=ContentType.ACTION, emote_scan=emote_scan)
    )


async def run_round(conn, sentences, features=None, config=None, round_id="r1",
                    emote_scan=True, cards=None):
    conn2 = conn or IT11Conn(features=features, config=config, round_id=round_id,
                             cards=cards)
    conn2.loop = asyncio.get_running_loop()  # 生产：ConnectionHandler.loop
    tts = IT11TTS(conn2)
    tts.start()
    feed(tts, conn2, round_id, sentences, emote_scan=emote_scan)
    # 完成判定：队列排空 + 留扫描/兜底协程收尾（不按 emotes 提前退出）
    for _ in range(100):
        await asyncio.sleep(0.05)
        if tts.tts_text_queue.empty():
            break
    await asyncio.sleep(0.5)
    tts.stop()
    return conn2, tts


# ── 断言①②③：渲染产物（真实渲染器）────────────────────────────────

class TestIP11RenderProduct:
    def test_assert1_no_conflict_and_new_guidance(self):
        """断言①（AC-70）：渲染产物无冲突指令对、含禁默认 smile + 主动性 + 语言硬约束。"""
        pm = PromptManager({}, None)
        pm.context_data = ""
        with open(os.path.join(SERVER_ROOT, "data/roles/豆豆.md"),
                  encoding="utf-8") as f:
            role_prompt = f.read()
        rendered = pm.build_enhanced_prompt(role_prompt, "dev-it11", None, emoji_enabled=True)
        assert "先回应人，再回应事" in rendered
        assert "Never default to 🙂" in rendered
        assert "Turn-level initiative" in rendered
        m = re.search(r"<output_language_directive>(.*?)</output_language_directive>", rendered, re.S)
        assert m and re.search(r"\bMUST\b", m.group(1))

    def test_assert2_placeholders_and_branches(self):
        """断言②（AC-71）：占位符契约与两分支（清单段按主题卡注入渲染，AC-107）。"""
        pm = PromptManager({}, None)
        pm.context_data = "CTX123"
        expr_list = render_expression_list(IT11_CARDS)
        on = pm.build_enhanced_prompt("测试角色", "d", None, emoji_enabled=True,
                                      expression_list=expr_list)
        off = pm.build_enhanced_prompt("测试角色", "d", None, emoji_enabled=False,
                                       expression_list=expr_list)
        assert "{{current_time}}" in on and "<memory>" in on
        assert "CTX123" in on and "{{base_prompt}}" not in on
        assert "{{expression_list}}" not in on, "占位符应被渲染消费"
        # 真分支渲染注入的主题卡清单；假分支不渲染任何清单内容（AC-71/AC-107）
        for card in IT11_CARDS:
            assert f"{card['symbol']} {card['name']} — {card['desc']}" in on
            assert card["name"] not in off
        assert "[Available expressions" not in off

    def test_assert3_list_segment_from_theme_cards(self):
        """断言③（AC-107）：清单段经 {{expression_list}} 按主题卡渲染、逐行对拍
        （旧「恰 23 条内联清单」契约已随 EMOJI_MAP 退役被 AC-107 取代）。"""
        pm = PromptManager({}, None)
        pm.context_data = ""
        expr_list = render_expression_list(IT11_CARDS)
        rendered = pm.build_enhanced_prompt("测试角色", "d", None, emoji_enabled=True,
                                            expression_list=expr_list)
        entries, in_block = [], False
        for line in rendered.splitlines():
            s = line.strip()
            if s.startswith("[Available expressions"):
                in_block = True
                continue
            if not in_block:
                continue
            if s.startswith("["):
                break
            if s:
                entries.append(s)
        expected = [ln.strip() for ln in expr_list.splitlines() if ln.strip()]
        assert entries == expected, "清单段应逐行等于主题卡清单渲染文本"
        assert len(entries) == len(IT11_CARDS)


# ── 断言④~⑧：生产分句链路（真实线程 + 真实扫描）──────────────────────


class TestIP11EmoteChain:
    @pytest.mark.asyncio
    async def test_assert5_three_sentences_three_emotions(self, patch_theme_cards):
        """断言⑤（AC-74/75/108）：三句三表情 ⇒ 3 次、次序一致、按主题卡解析的
        形象名一一对应；另有主题卡 conn 对拍。"""
        conn, tts = await run_round(None, ["😆哈喽，你来啦！", "😔听起来今天不容易。", "😍哇，那太棒了！"])
        assert conn.emotes() == ["it11_laugh", "it11_sad", "it11_love"]
        assert len(set(conn.emotes())) >= 2
        assert set(conn.emotes()) != {"it11_smile"}
        # 分句产物非空且零表情（首句按既有首逗号口径再分句，分句数 ≥ 句数）
        assert len(tts.spoken_segments) >= 3

    @pytest.mark.asyncio
    async def test_assert5b_no_theme_conn_zero_send(self, patch_theme_cards):
        """断言⑤b（AC-107/108）：无主题 conn（卡表空）⇒ 退役语义下不下发——
        符号在扫描集（真源兜底）但主题卡解析 None，静默忽略零发送。"""
        conn, _ = await run_round(
            None, ["😆哈喽，你来啦！", "😔听起来今天不容易。", "😍哇，那太棒了！"],
            round_id="r0", cards=[],
        )
        assert conn.emotes() == []

    @pytest.mark.asyncio
    async def test_assert4_missing_first_emoji_fallback_theme_expr(
            self, patch_theme_cards):
        """断言④（AC-73）：首轮句无表情 ⇒ 轮末兜底 🙂 按主题卡解析下发
        （IT11_CARDS 🙂→it11_smile；旧「兜底 smile 固定名」语义已退役）。"""
        conn, tts = await run_round(None, ["今天天气不错。", "你想聊点什么？"])
        assert conn.emotes() == ["it11_smile"]

    @pytest.mark.asyncio
    async def test_assert6_consecutive_same_emotion_once(self, patch_theme_cards):
        """断言⑥（AC-75）：相邻同表情只下发一次（去重键=解析出的形象名）。"""
        conn, tts = await run_round(None, ["🙂在呢，怎么了？", "🙂慢慢说，我听着。"])
        assert conn.emotes() == ["it11_smile"]

    @pytest.mark.asyncio
    async def test_assert7_tts_text_zero_emoji(self, patch_theme_cards):
        """断言⑦（AC-76）：交 TTS 的文本零表情。"""
        conn, tts = await run_round(None, ["😆哈喽！", "😔不容易。"])
        for seg in tts.spoken_segments:
            for ch in seg:
                assert not textUtils.is_emoji(ch), f"TTS 文本含表情: {seg!r}"

    @pytest.mark.asyncio
    async def test_assert8_boundaries_zero_extra_send(self, patch_theme_cards):
        """断言⑧（AC-77）：工具 say 轮（emote_scan=False）/ emoji 关闭 ⇒ 零下发；
        旧设备缺省 features ⇒ 正常扫描（按主题卡解析，AC-108）。"""
        # 工具 say 轮次：DTO 标记不扫描
        conn, _ = await run_round(None, ["😆工具说的这句话"], emote_scan=False)
        assert conn.emotes() == []
        # emoji_enabled=false
        conn2, _ = await run_round(
            IT11Conn(features={"emoji": False}, round_id="r2"),
            ["😆你好呀"], round_id="r2",
        )
        assert conn2.emotes() == []
        # 旧设备缺省 features（None）⇒ 正常扫描（不退化；下发主题卡形象名）
        conn3, _ = await run_round(
            IT11Conn(features=None, round_id="r3"), ["😆你好呀"], round_id="r3"
        )
        assert conn3.emotes() == ["it11_laugh"]

    @pytest.mark.asyncio
    async def test_ac64_68_derived_replay(self):
        """AC-64~68 派生用例复跑入口（既有 test_wake_interaction_memory 全绿即守护）。"""
        # 实际复跑由验证命令执行；此处断言唤醒链路文件存在且含 AC 号用例（防静默丢失）
        import os

        path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                            "tests", "test_wake_interaction_memory.py")
        assert os.path.isfile(path)
        src = open(path, encoding="utf-8").read()
        for ac in ("AC-64", "AC-65", "AC-66", "AC-67", "AC-68"):
            assert ac in src, f"唤醒链路用例缺 {ac} 号守护"
