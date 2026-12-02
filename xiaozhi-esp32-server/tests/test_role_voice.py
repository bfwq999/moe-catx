# -*- coding: utf-8 -*-
"""T-30 单元测试：角色音色解析（20261115_xiaozhi-role，AC-112/113/114）。

resolve_voice 纯函数 + 各 provider VOICE_MAP 声明结构（不实例化 provider、
不联网、不加载模型——只读类属性）。
运行：cd xiaozhi-esp32-server && pytest tests/test_role_voice.py -v
"""
import os
import sys

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.utils.role_voice import AGE_TIERS, GENDERS, resolve_voice

# 有音色声明能力的 provider（T-27 覆写清单；siliconflow 键值形态不明留 {} 全缺省）
PROVIDER_MODULES = [
    "edge", "doubao", "openai", "aliyun", "tencent", "minimax_httpstream",
    "kokoro_misaki",
]


def _provider_class(module_name: str):
    """按 create_instance 同源映射取 provider 类（importlib，不实例化）。"""
    import importlib

    module = importlib.import_module(f"core.providers.tts.{module_name}")
    return getattr(module, "TTSProvider")


# ---------------------------------------------------------------------------
# AC-112：VOICE_MAP 机制（基类默认缺省 + provider 结构合法）
# ---------------------------------------------------------------------------
class TestVoiceMapMechanism_AC112:
    def test_AC_112_base_class_default_empty_map(self):
        """基类 VOICE_MAP 默认 {}：12 槽位全缺省，机制保证不静默缺失。"""
        from core.providers.tts.base import TTSProviderBase

        assert isinstance(TTSProviderBase.VOICE_MAP, dict)
        assert TTSProviderBase.VOICE_MAP == {}

    @pytest.mark.parametrize("module_name", PROVIDER_MODULES)
    def test_AC_112_provider_map_structure(self, module_name):
        """各 provider VOICE_MAP 结构合法：键 ∈ 枚举、槽位值为非空 dict。"""
        voice_map = _provider_class(module_name).VOICE_MAP
        assert isinstance(voice_map, dict)
        for gender, slots in voice_map.items():
            assert gender in GENDERS, f"{module_name} 未知性别键 {gender}"
            assert isinstance(slots, dict)
            for tier, override in slots.items():
                assert tier in AGE_TIERS, f"{module_name} 未知年龄档 {tier}"
                assert isinstance(override, dict) and override, (
                    f"{module_name} 槽位 {gender}/{tier} 覆盖值必须非空 dict"
                )


# ---------------------------------------------------------------------------
# AC-113：命中槽位 → 返回覆盖 dict（浅拷贝语义）
# ---------------------------------------------------------------------------
class TestResolveVoiceHit_AC113:
    def test_AC_113_full_grid_hit_for_declared_provider(self):
        """对声明的 provider：12 槽位对拍——resolve_voice 结果与 VOICE_MAP 一致。"""
        for module_name in PROVIDER_MODULES:
            voice_map = _provider_class(module_name).VOICE_MAP
            for gender in GENDERS:
                for tier in AGE_TIERS:
                    override = resolve_voice(voice_map, gender, tier)
                    expected = (voice_map.get(gender) or {}).get(tier)
                    if isinstance(expected, dict) and expected:
                        assert override == expected, (
                            f"{module_name} 槽位 {gender}/{tier} 对拍失败"
                        )
                    else:
                        assert override is None

    def test_AC_113_hit_returns_shallow_copy(self):
        """命中返回浅拷贝：修改返回值不污染 VOICE_MAP 原数据。"""
        voice_map = {"male": {"youth": {"voice": "v-male-youth"}}}
        override = resolve_voice(voice_map, "male", "youth")
        assert override == {"voice": "v-male-youth"}
        override["voice"] = "tampered"
        assert voice_map["male"]["youth"]["voice"] == "v-male-youth"


# ---------------------------------------------------------------------------
# AC-114：三类缺位回退默认音色（一律 None，不抛错）
# ---------------------------------------------------------------------------
class TestResolveVoiceFallback_AC114:
    @pytest.mark.parametrize(
        "voice_map,gender,tier",
        [
            (None, "male", "youth"),            # provider 无清单
            ({}, "male", "youth"),              # 空清单
            ({"male": {}}, "male", "youth"),    # 槽位缺省
            ({"male": {"youth": {}}}, "male", "youth"),          # 空覆盖值
            ({"male": {"youth": None}}, "male", "youth"),        # 覆盖值 None
            ({"male": {"youth": {"voice": "v"}}}, "robot", "youth"),  # 性别越界
            ({"male": {"youth": {"voice": "v"}}}, "male", "adult"),   # 年龄档越界
            ({"male": {"youth": {"voice": "v"}}}, None, "youth"),     # gender None
            ({"male": {"youth": {"voice": "v"}}}, "male", None),      # tier None
            ({"male": "bad"}, "male", "youth"),  # 槽位结构非法
        ],
    )
    def test_AC_114_missing_slots_fall_back_to_none(self, voice_map, gender, tier):
        """任一环节缺位/越界 → None = 沿用 provider 默认音色（回退不抛错）。"""
        assert resolve_voice(voice_map, gender, tier) is None
