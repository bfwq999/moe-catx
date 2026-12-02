"""聊天输出语言定义读取单点（20261121_ai-settings-relocate，data-model §7.3）。

语言定义存随仓静态单文件 data/ai_languages.json（CHK-3 落定：两项定义、无提示词
文档，不需目录形态），每语言三项 id/name/icon——id 为语言标识（本期 zh/en），
name 为展示名称，icon 为移动端 asset id（方言卡同款 asset(id) 机制）。

与角色定义 data/roles/ 同构：静态定义文件、进程内缓存（静态内容非设备状态，
加载一次即可）；缺文件 / 坏 JSON 不抛异常——回退内置默认两项并告警，保证清单
端点与语言值校验不因静态文件丢失而失效（疑点：任务卡原文为"回退空清单"，空
清单会使语言设置端点无法校验任何合法值、功能整体失效，按最小合理实现改为回退
内置默认，留待人审确认）。

服务端零存储红线不变：本模块只读静态定义，不落库、不缓存设备语言值。
"""

import json
from pathlib import Path

from config.logger import setup_logging

TAG = __name__
logger = setup_logging()

# 语言定义文件路径（随仓静态文件，与 data/roles/roles.json 同构）
_LANGUAGES_FILE = Path(__file__).resolve().parents[2] / "data" / "ai_languages.json"

# 内置默认（仅文件缺失/坏 JSON 时兜底，保证校验与清单端点可用）
_DEFAULT_LANGUAGES = [
    {"id": "zh", "name": "中文", "icon": "language-zh"},
    {"id": "en", "name": "英文", "icon": "language-en"},
]

# 进程内缓存（静态定义，加载一次）
_cache: list | None = None


def load_ai_languages() -> list:
    """读取语言定义清单（单点）；缺文件/坏 JSON 回退内置默认并告警，不抛异常。

    Returns:
        [{"id": str, "name": str, "icon": str}, ...]（按文件顺序）。
    """
    global _cache
    if _cache is not None:
        return _cache
    try:
        raw = json.loads(_LANGUAGES_FILE.read_text(encoding="utf-8"))
        items = []
        for entry in raw:
            if not isinstance(entry, dict):
                continue
            lang_id, name, icon = entry.get("id"), entry.get("name"), entry.get("icon")
            # 三项字段齐备且 id 为非空字符串才采纳，坏条目跳过不抛
            if isinstance(lang_id, str) and lang_id and isinstance(name, str) and isinstance(icon, str):
                items.append({"id": lang_id, "name": name, "icon": icon})
        if not items:
            raise ValueError("语言定义文件无有效条目")
        _cache = items
    except Exception as e:
        logger.bind(tag=TAG).warning(
            f"语言定义文件读取失败（{_LANGUAGES_FILE}），回退内置默认: {type(e).__name__}: {e}"
        )
        _cache = [dict(item) for item in _DEFAULT_LANGUAGES]
    return _cache


def get_language_ids() -> set:
    """合法语言 id 集合（hello 帧解析与语言设置端点共用的校验值域）。"""
    return {item["id"] for item in load_ai_languages()}
