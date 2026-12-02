# -*- coding: utf-8 -*-
"""表情目录工具层单测（T38-4，AC-106/107/108/109）。

被测对象 = `core.utils.expression_catalog`（纯工具层，为后续接线任务
提供唯一实现：真源直读 / 符号兜底 / 主题卡解析 / 清单渲染）。

覆盖：
  · AC-106：跨仓真源文件可直读（emotions 6 键 / symbol_fallback 23 键）、
    env 路径覆盖生效、23 个遗留符号兜底映射抽核；
  · AC-107：清单渲染逐卡成行、空卡表渲染空段、主题条目安全取 cards；
  · AC-108：主题卡符号解析（卡标注优先 / 真源兜底 / 未知符号 None / 同符号
    双主题解析出不同 expr）；
  · AC-109：全卡 standard 解析均落六档、兜底链（卡标注 > 符号兜底 > calm）。

数据纪律：卡表用内置 Python list 夹具（卡是数据输入、允许 mock）；标准表情
真源禁止 mock —— 真源相关用例直读跨仓共享文件
`xiaozhi-esp32-scripts/make_human_assets/data/standard_emotions.json`，
env 覆盖用例只写 tmp_path 临时副本。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网、不触碰 data/xiaozhi.db。
"""
import json

import pytest

from core.utils.expression_catalog import (
    get_theme_cards,
    load_standard_emotions,
    render_expression_list,
    resolve_standard,
    resolve_theme_symbol,
)

# 六档标准表情集合（真源 emotions 的键集合）
SIX_STANDARDS = {"love", "joy", "surprise", "calm", "sad", "angry"}

# 23 个遗留符号 → standard 兜底映射（与跨仓真源同源抽核，AC-106）
LEGACY_FALLBACK = {
    "😶": "calm", "🤔": "calm", "📢": "calm", "😴": "calm",
    "😔": "sad", "😭": "sad", "🙄": "sad",
    "😠": "angry",
    "😍": "love", "😘": "love", "🤤": "love", "😳": "love",
    "😲": "surprise", "😱": "surprise",
    "🙂": "joy", "😆": "joy", "😂": "joy", "😎": "joy",
    "😌": "joy", "😉": "joy", "😜": "joy", "😏": "joy",
    "🎵": "joy",
}

# 全卡夹具：23 符号逐张成卡（无 standard 标注，走真源兜底链）
ALL_CARDS = [
    {"symbol": sym, "name": f"card_{idx}", "desc": "x", "expr": "EXPR_A"}
    for idx, sym in enumerate(sorted(LEGACY_FALLBACK))
]


# ---------------------------------------------------------------------------
# AC-106 真源直读
# ---------------------------------------------------------------------------
def test_AC106_1_truth_file_readable_from_server(monkeypatch):
    """不设 env 直读真源成功：emotions 恰 6 键 int ∈[-5,+4] 且值精确；fallback 23 键。"""
    monkeypatch.delenv("XIAOZHI_STANDARD_EMOTIONS_PATH", raising=False)
    data = load_standard_emotions()
    assert set(data.keys()) == {"emotions", "symbol_fallback"}

    emotions = data["emotions"]
    assert emotions == {
        "love": 4, "joy": 3, "surprise": 1, "calm": 0, "sad": -4, "angry": -5,
    }
    assert len(emotions) == 6
    assert all(isinstance(v, int) for v in emotions.values())
    assert all(-5 <= v <= 4 for v in emotions.values())

    fallback = data["symbol_fallback"]
    assert len(fallback) == 23
    assert all(name in emotions for name in fallback.values())


def test_AC106_2_env_override_respected(tmp_path, monkeypatch):
    """设 XIAOZHI_STANDARD_EMOTIONS_PATH 指向 tmp 副本 → 读到改动值；env 用后还原。"""
    # 先取真源原值，做只改一份权重的副本
    original = load_standard_emotions()
    assert original["emotions"]["love"] == 4
    modified = dict(original["emotions"])
    modified["love"] = 2
    payload = {
        "version": 1,
        "emotions": modified,
        "symbol_fallback": original["symbol_fallback"],
    }
    override = tmp_path / "standard_emotions.json"
    override.write_text(json.dumps(payload, ensure_ascii=False), encoding="utf-8")

    monkeypatch.setenv("XIAOZHI_STANDARD_EMOTIONS_PATH", str(override))
    got = load_standard_emotions()
    assert got["emotions"]["love"] == 2
    assert got["emotions"]["joy"] == 3  # 其余权重不受影响
    assert got["symbol_fallback"] == original["symbol_fallback"]

    # env 清理（monkeypatch 自动还原，显式删除后回归真源直读，双保险）
    monkeypatch.delenv("XIAOZHI_STANDARD_EMOTIONS_PATH")
    assert load_standard_emotions()["emotions"]["love"] == 4


def test_AC106_3_fallback_covers_legacy_symbols(monkeypatch):
    """真 23 符号兜底映射抽核：逐一在 symbol_fallback 中且值正确。"""
    monkeypatch.delenv("XIAOZHI_STANDARD_EMOTIONS_PATH", raising=False)
    fallback = load_standard_emotions()["symbol_fallback"]
    assert len(fallback) == 23
    for symbol, standard in LEGACY_FALLBACK.items():
        assert symbol in fallback, f"真源 symbol_fallback 缺符号: {symbol}"
        assert fallback[symbol] == standard, (
            f"符号 {symbol} 兜底应为 {standard}，实际 {fallback[symbol]}"
        )


# ---------------------------------------------------------------------------
# AC-107 清单渲染 / 主题条目取卡
# ---------------------------------------------------------------------------
def test_AC107_1_render_lists_cards_each_item():
    """渲染逐行等于 f"{symbol} {name} — {desc}"，行数 = 卡数。"""
    cards = [
        {"symbol": "🙂", "name": "smile", "desc": "开心微笑"},
        {"symbol": "😆", "name": "laughing", "desc": "哈哈大笑"},
        {"symbol": "😔", "name": "sad", "desc": "有点低落"},
    ]
    rendered = render_expression_list(cards)
    assert rendered == "🙂 smile — 开心微笑\n😆 laughing — 哈哈大笑\n😔 sad — 有点低落"
    lines = rendered.split("\n")
    assert len(lines) == len(cards)
    for line, card in zip(lines, cards):
        assert line == f"{card['symbol']} {card['name']} — {card['desc']}"


def test_AC107_2_render_empty_cards_empty_segment():
    """cards 为空 / None → 返回空段 ""。"""
    assert render_expression_list([]) == ""
    assert render_expression_list(None) == ""


def test_AC107_3_get_theme_cards_safe():
    """主题条目缺 cards 键 / cards 非 list / 条目非 dict → 空列表；正常条目原样返回。"""
    assert get_theme_cards({}) == []
    assert get_theme_cards({"cards": "not-a-list"}) == []
    assert get_theme_cards({"cards": 123}) == []
    assert get_theme_cards(None) == []
    cards = [{"symbol": "🙂", "name": "smile", "desc": "x", "expr": "HAPPY"}]
    assert get_theme_cards({"name": "快乐主题", "cards": cards}) == cards


# ---------------------------------------------------------------------------
# AC-108 主题卡符号解析
# ---------------------------------------------------------------------------
def test_AC108_1_resolve_symbol_to_expr():
    """🙂 → (HAPPY, "joy")（卡标注优先）；😆 无标注卡用真源 symbol_fallback 兜底。"""
    cards = [
        {"symbol": "🙂", "name": "smile", "desc": "微笑", "expr": "HAPPY", "standard": "joy"},
        {"symbol": "😆", "name": "laughing", "desc": "x", "expr": "HAPPY"},  # 无标注 → 真源兜底
    ]
    assert resolve_theme_symbol(cards, "🙂") == ("HAPPY", "joy")
    assert resolve_theme_symbol(cards, "😆") == ("HAPPY", "joy")


def test_AC108_2_unknown_symbol_returns_none():
    """主题外符号 → None（不抛错）；空卡表同样 None。"""
    cards = [{"symbol": "🙂", "name": "smile", "desc": "x", "expr": "HAPPY"}]
    assert resolve_theme_symbol(cards, "🤖") is None
    assert resolve_theme_symbol(cards, "") is None
    assert resolve_theme_symbol([], "🙂") is None
    assert resolve_theme_symbol(None, "🙂") is None


def test_AC108_3_same_symbol_dual_theme_differs():
    """同符号 🙂 在两套主题卡下解析出不同 expr 名。"""
    cards_a = [{"symbol": "🙂", "name": "smile", "desc": "x", "expr": "HAPPY"}]
    cards_b = [{"symbol": "🙂", "name": "smile", "desc": "x", "expr": "JOY_FACE"}]
    resolved_a = resolve_theme_symbol(cards_a, "🙂")
    resolved_b = resolve_theme_symbol(cards_b, "🙂")
    assert resolved_a == ("HAPPY", "joy")
    assert resolved_b == ("JOY_FACE", "joy")
    assert resolved_a[0] != resolved_b[0]


# ---------------------------------------------------------------------------
# AC-109 standard 兜底链
# ---------------------------------------------------------------------------
def test_AC109_1_every_card_resolves_unique_standard():
    """全卡逐张 resolve_standard ∈ 六档集合；显式标注优先于符号兜底。"""
    for card in ALL_CARDS:
        resolved = resolve_standard(card)
        assert resolved in SIX_STANDARDS, (
            f"卡 {card['symbol']} 解析出六档之外的 standard: {resolved}"
        )
    # 显式标注优先于兜底：😆 符号真源兜底为 joy，但卡标注 sad → sad
    annotated = {"symbol": "😆", "name": "laughing", "desc": "x", "expr": "HAPPY", "standard": "sad"}
    assert resolve_standard(annotated) == "sad"
    assert resolve_standard({"symbol": "😆", "name": "laughing", "desc": "x", "expr": "HAPPY"}) == "joy"


def test_AC109_2_standard_fallback_chain():
    """卡无标注 + 符号在 symbol_fallback → 兜底值；符号不在兜底 → "calm"。"""
    # 符号在真源 symbol_fallback（😆 → joy）
    assert resolve_standard(
        {"symbol": "😆", "name": "laughing", "desc": "x", "expr": "HAPPY"}
    ) == "joy"
    # 符号不在真源 symbol_fallback（🤖 不在 23 键中）→ 中性兜底 calm
    assert resolve_standard(
        {"symbol": "🤖", "name": "robot", "desc": "x", "expr": "NEUTRAL"}
    ) == "calm"
    # 无 symbol 键的卡同样落中性兜底
    assert resolve_standard({"name": "no_symbol", "desc": "x", "expr": "NEUTRAL"}) == "calm"


# ---------------------------------------------------------------------------
# 补充维度（产出 1 fail-fast 契约，非 AC 清单内）：真源缺失/损坏/缺键 → 明确异常含路径
# ---------------------------------------------------------------------------
def test_fail_fast_missing_or_corrupt_truth_file(tmp_path, monkeypatch):
    """真源文件缺失 / JSON 损坏 / 结构缺键 → 抛明确异常且异常信息含真源路径。"""
    # 文件缺失
    missing = tmp_path / "no_such.json"
    monkeypatch.setenv("XIAOZHI_STANDARD_EMOTIONS_PATH", str(missing))
    with pytest.raises(FileNotFoundError) as exc_info:
        load_standard_emotions()
    assert str(missing) in str(exc_info.value)

    # JSON 损坏
    corrupt = tmp_path / "corrupt.json"
    corrupt.write_text("{not json", encoding="utf-8")
    monkeypatch.setenv("XIAOZHI_STANDARD_EMOTIONS_PATH", str(corrupt))
    with pytest.raises(ValueError) as exc_info:
        load_standard_emotions()
    assert str(corrupt) in str(exc_info.value)

    # 结构缺键（有 emotions 缺 symbol_fallback）
    broken = tmp_path / "broken.json"
    broken.write_text(json.dumps({"version": 1, "emotions": {"calm": 0}}), encoding="utf-8")
    monkeypatch.setenv("XIAOZHI_STANDARD_EMOTIONS_PATH", str(broken))
    with pytest.raises(ValueError) as exc_info:
        load_standard_emotions()
    assert str(broken) in str(exc_info.value)
