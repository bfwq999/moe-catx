# -*- coding: utf-8 -*-
"""小智角色音色解析（20261115_xiaozhi-role F-20，AC-112~114）。

各 TTS provider 通过类属性 ``VOICE_MAP`` 声明「性别 × 年龄档 → 音色配置覆盖」：

    VOICE_MAP = {
        "male":   {"infant": {"voice": "..."}, ..., "senior": {"voice": "..."}},
        "female": {...},
    }

槽位缺省（未声明 / 值为空）＝该 provider 使用其配置默认音色，回退不抛错
（契约真源：specs/specs/xiaozhi-service/specify/data-model.md §7.3、
server-api.md §1.12；gender/age_tier 枚举与 data-model §7.1 / data/roles.json 校验同口径）。
"""

TAG = __name__

# 性别与年龄档枚举（与 data/roles.json 校验、data-model §7.1 一致）
GENDERS = ("male", "female")
AGE_TIERS = ("infant", "child", "teen", "youth", "middle", "senior")


def resolve_voice(voice_map, gender, age_tier):
    """按（性别, 年龄档）解析 provider 音色配置覆盖。

    Args:
        voice_map: provider 类属性 ``VOICE_MAP``（可为 None / {}）。
        gender: 'male' | 'female'。
        age_tier: 六档之一（infant/child/teen/youth/middle/senior）。

    Returns:
        dict | None: 命中时返回该槽位的配置覆盖（浅拷贝，调用方可安全合并进
        provider config）；未绑定角色 / 枚举越界 / 槽位缺省 / provider 无清单
        一律返回 None（＝沿用 provider 默认音色，AC-114 回退口径）。
    """
    if not voice_map or gender not in GENDERS or age_tier not in AGE_TIERS:
        return None
    entry = voice_map.get(gender)
    if not isinstance(entry, dict):
        return None
    override = entry.get(age_tier)
    if not isinstance(override, dict) or not override:
        return None
    return dict(override)
