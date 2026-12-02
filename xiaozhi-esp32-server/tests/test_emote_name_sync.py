# -*- coding: utf-8 -*-
"""表情清单契约测试（20261116_standard-emotion-set 换代口径，AC-107/108/113）。

原「模板内联清单 ↔ 设备 emote.json ↔ EMOJI_MAP」三方互证随 EMOJI_MAP 退役升格：
  · LLM 表情清单不再模板内联——经 {{expression_list}} 占位符按当前主题卡清单
    动态注入（server-api §1.11，AC-107）；
  · 下发载荷语义 = 当前主题表情形象名（server-api §1.2，AC-108）；
  · 旧 23 情绪名清单/映射退役（AC-113）。

本文件守护：
  · AC113_6  模板含 {{expression_list}} 占位符、无 23 旧名内联清单行；
  · AC113_7  渲染产物表情清单段由主题卡清单驱动（monkeypatch device_theme 卡表
    → 生产解析点 → render_expression_list → build_enhanced_prompt，逐行对拍）；
  · AC108_8  轮末 🙂 兜底解析语义：paopao 卡表 🙂→HAPPY（取代旧「缺省 smile
    注册」断言——缺省语义已退役为「兜底符号走同一主题解析」）。

跨仓退役互证（设备侧头文件删除 / main 零残留 / 下发域对拍）归
tests/test_server_emotion_sync.py；真源结构守护归 tests/test_standard_emotion_truth.py；
渲染产物细则归 tests/test_agent_prompt_render.py（本文件不重复堆叠）。
"""
import json
import re
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

from core.utils import device_theme  # noqa: E402
from core.utils import textUtils  # noqa: E402
from core.utils.expression_catalog import render_expression_list  # noqa: E402
from core.utils.prompt_manager import PromptManager  # noqa: E402

SERVER_ROOT = Path(__file__).resolve().parents[1]
TEMPLATE_FILE = SERVER_ROOT / "agent-base-prompt.txt"

# 跨仓 paopao 主题包卡表（scripts 仓真源直读；🙂→HAPPY 等，AC-108 解析输入）
PAOPAO_THEME = (
    SERVER_ROOT.parent
    / "xiaozhi-esp32-scripts"
    / "make_human_assets"
    / "themes"
    / "paopao"
    / "theme.json"
)

# 旧 23 情绪名（AC-113 退役枚举：模板不得再含其「- 符号 旧名 — 描述」内联清单行）
OLD_23_NAMES = [
    "neutral", "smile", "laughing", "tearsjoy", "sad", "angry", "crying",
    "adoring", "shy", "surprised", "shocked", "thinking", "wink", "cool",
    "relieved", "craving", "kiss", "smirk", "sleepy", "playful", "eyeroll",
    "music", "voice",
]

# 「- 符号 旧名 — 描述」形态的写死清单行守护正则
_HARDCODED_ROW_RE = re.compile(
    r"^\s*-\s*\S+\s+(?:%s)\s+—" % "|".join(OLD_23_NAMES)
)


def _paopao_cards():
    data = json.loads(PAOPAO_THEME.read_text(encoding="utf-8"))
    cards = data.get("cards") or []
    assert cards, f"paopao 主题包缺 cards 声明：{PAOPAO_THEME}"
    return cards


def _extract_list_block(rendered):
    """提取渲染产物表情清单段（[Available expressions ...] 与下一个 [ 段之间的非空行）。"""
    lines, in_block = [], False
    for line in rendered.splitlines():
        stripped = line.strip()
        if stripped.startswith("[Available expressions"):
            in_block = True
            continue
        if not in_block:
            continue
        if stripped.startswith("["):
            break
        if stripped:
            lines.append(stripped)
    return lines


def test_AC113_6_template_has_expression_list_placeholder():
    """模板含 {{expression_list}} 占位符、无 23 旧名内联清单行（AC-113/AC-107）。"""
    template = TEMPLATE_FILE.read_text(encoding="utf-8")
    assert "{{expression_list}}" in template, "模板应含表情清单占位符"
    rows = [ln for ln in template.splitlines() if _HARDCODED_ROW_RE.match(ln)]
    assert rows == [], f"模板不得再含退役 23 名内联清单行：{rows[:3]}"


def test_AC113_7_rendered_list_driven_by_theme_cards(monkeypatch):
    """渲染产物表情清单段由主题卡清单驱动（AC-107）。

    monkeypatch device_theme 卡表（§1.12 唯一判定点的替身缝）→ 经生产解析点
    get_current_theme_cards + render_expression_list → 生产渲染入口
    build_enhanced_prompt：清单段逐行 = paopao 卡清单渲染文本。
    """
    paopao_cards = _paopao_cards()
    monkeypatch.setattr(
        device_theme, "get_current_theme_cards",
        lambda conn: getattr(conn, "theme_cards", []),
    )
    cards = device_theme.get_current_theme_cards(
        SimpleNamespace(theme_cards=paopao_cards)
    )
    expr_list = render_expression_list(cards)

    pm = PromptManager({}, None)
    rendered = pm.build_enhanced_prompt(
        "测试角色", "dev-namesync", None,
        emoji_enabled=True, expression_list=expr_list,
    )
    assert "{{expression_list}}" not in rendered, "占位符应被渲染消费"

    lines = _extract_list_block(rendered)
    expected = [ln.strip() for ln in expr_list.splitlines() if ln.strip()]
    assert lines == expected, "清单段应逐行等于主题卡清单渲染文本"
    assert len(lines) == len(paopao_cards), (
        f"清单段行数应与卡数一致：{len(lines)} != {len(paopao_cards)}"
    )
    for card in paopao_cards:
        row = f"{card['symbol']} {card['name']} — {card['desc']}"
        assert row in rendered, f"渲染产物缺卡清单行：{row}"


@pytest.mark.asyncio
async def test_AC108_8_round_end_fallback_paopao_theme_expr(monkeypatch):
    """轮末 🙂 兜底解析语义（AC-108，取代旧「缺省 smile 注册」断言）。

    paopao 卡表 🙂→HAPPY：整轮无表情时 finish_round_emote 把默认符号 🙂 按
    当前主题卡解析为形象名下发（恰一次），不再发退役旧名 smile。
    """
    monkeypatch.setattr(
        device_theme, "get_current_theme_cards",
        lambda conn: getattr(conn, "theme_cards", []),
    )
    conn = SimpleNamespace(
        session_id="fallback-proof",
        logger=MagicMock(),
        websocket=SimpleNamespace(send=AsyncMock()),
        theme_cards=_paopao_cards(),
        _emote_round_is_chat=True,
        _emote_scan_state={
            "round_id": "r1", "last_emotion": None, "last_sent_ms": 0.0,
            "sent_this_round": 0, "scanned_any": True,
        },
    )
    await textUtils.finish_round_emote(conn)

    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload == {
        "type": "emote",
        "emotion": "HAPPY",
        "session_id": "fallback-proof",
    }
