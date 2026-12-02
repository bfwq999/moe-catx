# -*- coding: utf-8 -*-
"""T-30 单元测试：角色段生成纯函数（20261115_xiaozhi-role，AC-117/120/121）。

build_persona_prompt 渲染产物断言（dict 与 ORM 两种输入形态）。
运行：cd xiaozhi-esp32-server && pytest tests/test_role_prompt.py -v
"""
import os
import sys

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.utils.role_persona import (
    AGE_TIER_STYLES,
    PERSONALITY_TRAITS,
    build_persona_prompt,
)


def _role(**overrides):
    """完整角色 dict（AC-117 全字段输入）。"""
    base = {
        "name": "小雨",
        "gender": "female",
        "age_tier": "youth",
        "personality_tags": "温柔,暖心",
        "persona_note": "喜欢在聊天结尾说一句加油的话",
    }
    base.update(overrides)
    return base


# ---------------------------------------------------------------------------
# AC-117：角色段含性别称呼 / 年龄档锚点 / 性格行为化 / 补充描述
# ---------------------------------------------------------------------------
class TestBuildPersonaPrompt_AC117:
    def test_AC_117_full_role_product(self):
        """全字段角色：身份句（名字+性别+年龄锚点）+ 性格句 + 补充描述三段。"""
        persona = build_persona_prompt(_role())
        # 名字与性别称呼
        assert "你的名字叫「小雨」" in persona
        assert "女性" in persona
        # 年龄档锚点原文融入
        assert AGE_TIER_STYLES["youth"] in persona
        # 性格标签行为化（原文标签词不直接出现，出现行为化描述）
        assert PERSONALITY_TRAITS["温柔"] in persona
        assert PERSONALITY_TRAITS["暖心"] in persona
        assert "温柔" != persona and "温柔," not in persona
        # persona_note 原样融入
        assert "喜欢在聊天结尾说一句加油的话" in persona

    @pytest.mark.parametrize("tier", list(AGE_TIER_STYLES.keys()))
    def test_AC_117_all_age_tier_anchors(self, tier):
        """六档年龄锚点逐档融入角色段。"""
        persona = build_persona_prompt(_role(age_tier=tier))
        assert AGE_TIER_STYLES[tier] in persona

    @pytest.mark.parametrize("tag", list(PERSONALITY_TRAITS.keys()))
    def test_AC_117_all_personality_traits(self, tag):
        """八枚预置标签逐枚行为化融入。"""
        persona = build_persona_prompt(_role(personality_tags=tag))
        assert PERSONALITY_TRAITS[tag] in persona

    def test_AC_117_persona_note_multi_line(self):
        """persona_note 原样融入（含多行文本不被改写）。"""
        note = "第一行补充\n第二行补充"
        persona = build_persona_prompt(_role(persona_note=note))
        assert note in persona

    def test_AC_117_orm_like_input(self):
        """ORM 形态输入（属性访问）与 dict 形态产物一致。"""
        class _FakeRole:
            name = "小雨"
            gender = "female"
            age_tier = "youth"
            personality_tags = "温柔"
            persona_note = "备注"

        assert build_persona_prompt(_FakeRole()) == build_persona_prompt(
            _role(personality_tags="温柔", persona_note="备注")
        )


# ---------------------------------------------------------------------------
# AC-120：未知/空标签安全忽略（降级生成不抛错）
# ---------------------------------------------------------------------------
class TestBuildPersonaPrompt_AC120:
    def test_AC_120_unknown_tags_ignored(self):
        """未知标签（含意外注入词）安全忽略，不出现在产物中。"""
        persona = build_persona_prompt(
            _role(personality_tags="温柔,淘气包,{{evil}}, ")
        )
        assert PERSONALITY_TRAITS["温柔"] in persona
        assert "淘气包" not in persona
        assert "{{evil}}" not in persona

    def test_AC_120_empty_tags_ok(self):
        """空标签串：角色段仍生成身份句与补充描述。"""
        persona = build_persona_prompt(_role(personality_tags=""))
        assert "小雨" in persona
        assert "喜欢在聊天结尾说一句加油的话" in persona

    def test_AC_120_missing_fields_degrade(self):
        """字段缺失逐级降级：仅名字也可生成；全空返回兜底身份句。"""
        only_name = build_persona_prompt({"name": "豆豆"})
        assert "豆豆" in only_name
        assert only_name.strip()
        empty = build_persona_prompt({})
        assert empty.strip()  # 兜底身份句非空

    def test_AC_120_unknown_enum_values_ignored(self):
        """gender/age_tier 越界值安全忽略（不产出错误称呼/锚点）。"""
        persona = build_persona_prompt(_role(gender="robot", age_tier="adult"))
        assert "男性" not in persona and "女性" not in persona
        for style in AGE_TIER_STYLES.values():
            assert style not in persona
