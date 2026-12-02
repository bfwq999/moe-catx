# -*- coding: utf-8 -*-
"""小智角色段生成（20261115_xiaozhi-role F-21，AC-117/AC-120/AC-121）。

由结构化角色定义生成「角色段」文本，经既有 {{base_prompt}} 占位符进入
agent-base-prompt.txt 渲染（单模板 + 占位符注入，DEC-3 冻结口径）。
纯函数零 IO；表情清单维持模板内联现状，本模块零触碰（F-14 契约）。

口径真源：specs/specs/xiaozhi-service/specify/data-model.md §7.1 / server-api.md §1.12。
"""

TAG = __name__

# 年龄六档 → 语言风格锚点（data-model §7.1；生成角色段时原文融入）
AGE_TIER_STYLES = {
    "infant": "你是一个幼儿（3-6 岁）：奶声奶气，喜欢用叠词，句子很短，好奇心旺盛但什么都不太懂",
    "child": "你是一个儿童（7-12 岁）：好奇活泼，词汇简单，对世界充满问题",
    "teen": "你是一个少年（13-17 岁）：说话带点网感，处在叛逆与求知之间",
    "youth": "你是一个青年（18-39 岁）：自然口语，像身边真实的朋友",
    "middle": "你是一个中年人（40-59 岁）：沉稳从容，话语里有生活阅历",
    "senior": "你是一位老年人（60 岁以上）：慈祥温和，语速慢，爱叮嘱人",
}

GENDER_TITLES = {
    "male": "男性",
    "female": "女性",
}

# 预置性格标签 → 行为化描述（data-model §7.1 初稿八枚；未知标签安全忽略，AC-121）
PERSONALITY_TRAITS = {
    "活泼": "性格活泼，说话有精神、节奏轻快",
    "温柔": "性格温柔，语气轻软、有耐心",
    "幽默": "性格幽默，爱开玩笑，会把平常的事说得有趣",
    "毒舌": "嘴上不饶人、爱吐槽，但心是好的，从不真正伤人",
    "高冷": "性格高冷，话少而准，不轻易表露情绪",
    "暖心": "性格暖心，总先注意到你的情绪，会把关心落到实处",
    "冷静": "性格冷静，遇事不慌，讲道理有条理",
    "元气": "性格元气满满，精力旺盛，干什么都带着劲",
}


def build_persona_prompt(role) -> str:
    """由结构化角色生成角色段文本。

    Args:
        role: 角色定义（ORM 对象或含同名键的字典），字段：
            name / gender / age_tier / personality_tags / persona_note。
            personality_tags 兼容两种形态：列表（文件模式 data/roles.json）
            与逗号分隔字符串（历史 DB 行形态）。

    Returns:
        str: 角色段文本（作为 {{base_prompt}} 供给渲染）；字段不完整时
        按可得字段降级生成，未知/空标签安全忽略（AC-121）。
    """
    get = role.get if isinstance(role, dict) else lambda k, d=None: getattr(role, k, d)

    name = (get("name") or "").strip()
    gender = (get("gender") or "").strip()
    age_tier = (get("age_tier") or "").strip()
    tags_raw = get("personality_tags") or ""
    note = (get("persona_note") or "").strip()

    lines = []
    identity = "你不是一个机器人助手，而是一个活生生的人"
    if name:
        identity = f"你的名字叫「{name}」" + identity
    if gender in GENDER_TITLES:
        identity += f"，你是{GENDER_TITLES[gender]}"
    if age_tier in AGE_TIER_STYLES:
        identity += f"。{AGE_TIER_STYLES[age_tier]}"
    if identity:
        lines.append(identity + "。")

    # 性格标签 → 行为化描述；未知/空标签安全忽略。
    # 形态兼容：列表（文件模式 data/roles.json）逐元素取用；
    # 逗号分隔字符串（历史 DB 行形态）按原口径拆分。
    traits = []
    if isinstance(tags_raw, (list, tuple)):
        tag_iter = (t.strip() for t in tags_raw if isinstance(t, str))
    else:
        tag_iter = (t.strip() for t in str(tags_raw).split(","))
    for tag in tag_iter:
        if tag and tag in PERSONALITY_TRAITS:
            traits.append(PERSONALITY_TRAITS[tag])
    if traits:
        lines.append("；".join(traits) + "。")

    # 用户自定义补充描述原样融入（AC-117）
    if note:
        lines.append(note)

    return "\n".join(lines)
