# -*- coding: utf-8 -*-
"""表情目录工具层：跨仓真源直读 + 符号兜底 + 主题卡解析 + 清单渲染。

真源唯一来源（CHK-5）：跨仓共享文件
    xiaozhi-esp32-scripts/make_human_assets/data/standard_emotions.json
（标准表情权重表 emotions + 遗留符号兜底表 symbol_fallback）。
本模块不得内置任何标准表情副本——权重 / 符号兜底一律经
`load_standard_emotions()` 直读真源文件取得。

为后续接线任务（提示词渲染 / 下发解析 / 主题判定）提供唯一实现：
    - load_standard_emotions()  直读真源 → {"emotions": {...}, "symbol_fallback": {...}}
    - resolve_theme_symbol()    主题卡表中按符号解析 → (expr 名, standard 名)
    - resolve_standard()        单卡 → standard 名（卡标注 > 符号兜底 > calm，CHK-3 裁定）
    - render_expression_list()  渲染「{symbol} {name} — {desc}」清单段
    - get_theme_cards()         主题索引条目安全取 cards
"""
import json
import os
from pathlib import Path

# 真源文件路径：环境变量优先，缺省 = 仓库工作区相对路径
# （core/utils/expression_catalog.py → parents[0]=core/utils, [1]=core,
#   [2]=server 根, [3]=工作区根）
STANDARD_EMOTIONS_ENV = "XIAOZHI_STANDARD_EMOTIONS_PATH"
_TRUTH_RELATIVE = (
    Path("xiaozhi-esp32-scripts")
    / "make_human_assets"
    / "data"
    / "standard_emotions.json"
)

# 中性兜底：卡上无 standard 标注且符号不在真源 symbol_fallback 时使用（CHK-3 裁定）
NEUTRAL_STANDARD = "calm"


def _truth_path():
    """解析真源文件路径：环境变量 XIAOZHI_STANDARD_EMOTIONS_PATH 优先，缺省工作区相对路径。"""
    env_path = os.environ.get(STANDARD_EMOTIONS_ENV)
    if env_path:
        return Path(env_path)
    workspace_root = Path(__file__).resolve().parents[3]
    return workspace_root / _TRUTH_RELATIVE


def load_standard_emotions():
    """直读跨仓真源文件，返回 {"emotions": {...}, "symbol_fallback": {...}}。

    每次调用重新读文件（文件小，保证测试直读真实性与进程外修改可见性）。

    文件缺失 / JSON 损坏 / 结构缺键 → 抛明确异常（异常信息含真源路径，fail-fast），
    不做静默降级、不返回内置副本。
    """
    path = _truth_path()
    if not path.is_file():
        raise FileNotFoundError(
            f"标准表情真源文件不存在: {path}"
            f"（可经环境变量 {STANDARD_EMOTIONS_ENV} 指定其它路径）"
        )
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (json.JSONDecodeError, UnicodeDecodeError) as exc:
        raise ValueError(f"标准表情真源文件不是合法 JSON: {path}: {exc}") from exc
    if not isinstance(data, dict):
        raise ValueError(f"标准表情真源文件顶层必须是 JSON 对象: {path}")

    emotions = data.get("emotions")
    symbol_fallback = data.get("symbol_fallback")
    if not isinstance(emotions, dict) or not emotions:
        raise ValueError(f"标准表情真源缺键或类型错误（emotions）: {path}")
    if not isinstance(symbol_fallback, dict):
        raise ValueError(f"标准表情真源缺键或类型错误（symbol_fallback）: {path}")
    return {"emotions": emotions, "symbol_fallback": symbol_fallback}


def resolve_standard(card):
    """单卡 → standard 名（str）。

    解析顺序（CHK-3 裁定）：卡上 `standard` 标注
    > 真源 `symbol_fallback[symbol]` > `"calm"`（中性兜底）。
    """
    if not isinstance(card, dict):
        return NEUTRAL_STANDARD
    explicit = card.get("standard")
    if explicit:
        return str(explicit)
    symbol = card.get("symbol")
    if symbol:
        fallback = load_standard_emotions()["symbol_fallback"].get(symbol)
        if fallback:
            return fallback
    return NEUTRAL_STANDARD


def resolve_theme_symbol(cards, symbol):
    """在主题卡表 cards 中找 `symbol` 完全匹配的卡。

    命中 → 返回 `(expr_name, standard_name)` 二元组（standard 经
    `resolve_standard` 同序解析）；未命中 → 返回 `None`（不抛错）。
    """
    for card in cards or []:
        if isinstance(card, dict) and card.get("symbol") == symbol:
            return card.get("expr"), resolve_standard(card)
    return None


def render_expression_list(cards):
    """逐卡渲染「`{symbol} {name} — {desc}`」行（单空格分隔、em dash 前后单空格）。

    行间以 `\\n` 连接；cards 为空 / None → 返回 `""`（空段可判定）。
    不追加首尾装饰——装饰由模板占位符位置承载。
    """
    if not cards:
        return ""
    lines = [
        f"{card.get('symbol', '')} {card.get('name', '')} — {card.get('desc', '')}"
        if isinstance(card, dict)
        else ""
        for card in cards
    ]
    return "\n".join(lines)


def get_theme_cards(theme_entry):
    """从主题索引条目（dict）安全取 `cards`。

    条目非 dict / 缺 `cards` 键 / `cards` 非 list → 返回空列表。
    """
    if not isinstance(theme_entry, dict):
        return []
    cards = theme_entry.get("cards")
    return cards if isinstance(cards, list) else []
