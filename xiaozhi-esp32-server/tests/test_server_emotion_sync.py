# test_server_emotion_sync.py — 跨仓退役守护（20261116_standard-emotion-set，AC-113）。
#
# 契约换代：服务端 23 情绪名映射（EMOJI_MAP）与设备侧硬编码映射表
# server_emotion_map.h 已整体退役（server-api §1.2 兼容策略、AC-113）——
# 下发载荷语义 = 当前主题的表情形象名（LLM 符号 → 当前主题卡 → 形象名，
# 解析链见 server-api §1.11 / textUtils._resolve_emote_expr）。
# 本文件职责 = 跨仓退役互证（唯一职责，不与已绿下发用例重复堆叠）：
#   · AC113_3  设备侧旧映射头文件已删除（embedded2 main/digital_human/include/
#     无 server_emotion_map.h；跨仓相对路径直读，沿本文件原有路径解析方式）；
#   · AC113_4  设备侧 main/ 递归扫描退役符号零命中
#     （server_emotion_map / server_emotion_resolve / kServerEmotion；
#     排除其 test 目录与二进制资源）；
#   · AC113_5  服务端下发域 = 主题形象名（以跨仓 paopao 主题包卡表为当前主题，
#     经生产解析链 get_emotion 下发，载荷 emotion 落在主题声明的形象名域内）。
# 真源结构守护（AC-106/109，6 档权重表）归 tests/test_standard_emotion_truth.py；
# 解析链行为守护归 tests/test_send_emote.py / tests/test_emote_per_sentence.py。

import json
import re
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

# 设备侧路径（相对本 tests/ 目录：../../xiaozhi-esp32-embedded2/...，沿原解析方式）
_WORKSPACE_ROOT = Path(__file__).resolve().parent.parent.parent
_EMBEDDED2_ROOT = _WORKSPACE_ROOT / "xiaozhi-esp32-embedded2"
_HEADER = (
    _EMBEDDED2_ROOT
    / "main"
    / "digital_human"
    / "include"
    / "server_emotion_map.h"
)

# 退役符号（AC-113）：设备侧源码不得再出现
_RETIRED_SYMBOL_RE = re.compile(
    r"server_emotion_map|server_emotion_resolve|kServerEmotion"
)

# 跨仓主题包（scripts 仓资源工具链产物）：服务端下发域对拍来源
_PAOPAO_THEME = (
    _WORKSPACE_ROOT
    / "xiaozhi-esp32-scripts"
    / "make_human_assets"
    / "themes"
    / "paopao"
    / "theme.json"
)

# 扫描时跳过的二进制/资源后缀（不按文本搜索）
_BINARY_SUFFIXES = {
    ".bin", ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".webp",
    ".woff", ".woff2", ".ttf", ".otf", ".mp3", ".wav", ".ogg",
    ".zip", ".gz", ".7z", ".pdf", ".binp",
}

# 排除目录名（设备侧自身测试/夹具不属下发链路源码）
_EXCLUDED_DIRS = {"test", "tests", "testfixtures", "fixture", "fixtures"}


def test_AC113_3_device_emotion_header_retired():
    """设备侧旧映射头文件已删除（AC-113：设备侧硬编码表退役）。"""
    assert not _HEADER.exists(), (
        f"设备侧旧映射表 {_HEADER} 仍存在——AC-113 退役口径要求其删除"
    )


def test_AC113_4_device_main_scan_zero_hits():
    """embedded2 main/ 递归扫描退役符号零命中（排除其 test 目录与二进制）。"""
    assert _EMBEDDED2_ROOT.is_dir(), f"embedded2 工程目录不存在：{_EMBEDDED2_ROOT}"
    main_root = _EMBEDDED2_ROOT / "main"
    assert main_root.is_dir(), f"embedded2 main/ 不存在：{main_root}"
    hits = []
    for path in sorted(main_root.rglob("*")):
        if not path.is_file():
            continue
        if {p.lower() for p in path.parts} & _EXCLUDED_DIRS:
            continue
        if path.suffix.lower() in _BINARY_SUFFIXES:
            continue
        try:
            text = path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        if _RETIRED_SYMBOL_RE.search(text):
            hits.append(str(path.relative_to(main_root)))
    assert not hits, f"设备侧 main/ 仍残留退役符号（协议漂移）：{hits}"


@pytest.mark.asyncio
async def test_AC113_5_server_emote_payload_domain_is_theme_expr(monkeypatch):
    """服务端下发域 = 主题形象名（AC-113 退役互证的服务端侧证据）。

    以跨仓 paopao 主题包卡表（scripts 仓真源直读）为当前主题，经生产解析链
    get_emotion（符号 → 主题卡 → 形象名）下发：载荷 emotion 必落在该主题声明的
    形象名域内、且恰为该符号卡上的形象名——不再是退役 23 情绪名语义。
    """
    assert _PAOPAO_THEME.is_file(), f"跨仓主题包缺失：{_PAOPAO_THEME}"
    cards = json.loads(_PAOPAO_THEME.read_text(encoding="utf-8")).get("cards") or []
    assert cards, "paopao 主题包缺 cards 声明"

    from core.utils import device_theme
    from core.utils import textUtils

    monkeypatch.setattr(
        device_theme, "get_current_theme_cards",
        lambda conn: getattr(conn, "theme_cards", []),
    )
    conn = SimpleNamespace(
        session_id="retire-proof",
        logger=MagicMock(),
        websocket=SimpleNamespace(send=AsyncMock()),
        theme_cards=cards,
    )
    await textUtils.get_emotion(conn, "😆嗨")

    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["type"] == "emote"
    expr_domain = {card["expr"] for card in cards if card.get("expr")}
    assert payload["emotion"] in expr_domain, (
        f"下发载荷 {payload['emotion']!r} 不在主题形象名域 {sorted(expr_domain)} 内"
        "——疑似退役 23 情绪名语义回流"
    )
    expected = next(c["expr"] for c in cards if c.get("symbol") == "😆")
    assert payload["emotion"] == expected, (
        f"载荷应按当前主题卡解析（😆 → {expected}），实际 {payload['emotion']!r}"
    )
