# -*- coding: utf-8 -*-
"""IT-16（IP-16 断言⑤⑥）：TTS 音色解析 ↔ 会话装配。

真实依赖：生产装配路径（ConnectionHandler._tts_config_for_role 真方法 +
resolve_voice 真函数 + 真实迁移链临时库）；TTS provider 以替身类承载
VOICE_MAP（L1 纪律：不加载真实模型、不联网、不占默认端口）。
断言：
⑤ 音色解析对拍 12 槽位映射、三类缺位回退默认音色（AC-113/AC-114）
⑥ 会话建立按角色装配音色、更换角色新会话生效（AC-115）
运行：cd xiaozhi-esp32-server && pytest tests/test_role_voice_it.py -v
"""
import os
import sys
import tempfile
import types

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from config.logger import setup_logging
from core.connection import ConnectionHandler
from core.user import database as db_mod
from core.user.models import Device
from core.utils.role_voice import AGE_TIERS, GENDERS

FAKE_PROVIDER_TYPE = "it16fakeprov"

# 替身 provider：12 槽位全声明（键与真实 provider 口径一致，edge/openai 类用 "voice"）
FAKE_VOICE_MAP = {
    "male": {
        tier: {"voice": f"vo-male-{tier}"} for tier in AGE_TIERS
    },
    "female": {
        tier: {"voice": f"vo-female-{tier}", "speed": 1.1} for tier in AGE_TIERS
    },
}


def _fresh_db_url():
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    return f"sqlite:///{path}", path


@pytest.fixture(scope="module")
def role_db():
    url, path = _fresh_db_url()
    db_mod.db.init(url=url)
    yield db_mod.db
    if os.path.exists(path):
        os.remove(path)


@pytest.fixture(autouse=True)
def fake_provider_module(monkeypatch):
    """替身 TTS provider 模块注入 sys.modules（_tts_provider_class 同源映射）。"""
    module = types.ModuleType(f"core.providers.tts.{FAKE_PROVIDER_TYPE}")

    class TTSProvider:
        VOICE_MAP = FAKE_VOICE_MAP

    module.TTSProvider = TTSProvider
    monkeypatch.setitem(sys.modules, f"core.providers.tts.{FAKE_PROVIDER_TYPE}", module)

    # 无清单替身（VOICE_MAP 缺省 {} = 基类默认，回退口径用）
    module_nomap = types.ModuleType("core.providers.tts.it16nomapprov")

    class TTSProviderNoMap:
        VOICE_MAP = {}

    module_nomap.TTSProvider = TTSProviderNoMap
    monkeypatch.setitem(sys.modules, "core.providers.tts.it16nomapprov", module_nomap)


def _seed_device(device_id: str):
    with db_mod.get_session() as s:
        s.add(Device(user_id=1, device_id=device_id, device_name="IT16音色设备",
                     is_default=True))
        s.commit()


def _bind_role(roles_json, device_id: str, gender: str, age_tier: str):
    """文件模式：按（性别, 年龄档）往临时 roles.json 追加角色并绑定设备。"""
    name = f"IT16-{gender}-{age_tier}"
    role_id = roles_json.append(name=name, gender=gender, age_tier=age_tier,
                                personality_tags=[])
    with db_mod.get_session() as s:
        device = s.query(Device).filter(Device.device_id == device_id).first()
        device.role_id = role_id
        s.commit()


def _make_conn(device_id: str, tts_type: str = FAKE_PROVIDER_TYPE):
    """最小连接替身：真实 ConnectionHandler 实例（跳过 __init__，只装配所需状态）。"""
    config = {
        "selected_module": {"TTS": tts_type},
        "TTS": {
            tts_type: {
                "type": tts_type,
                "voice": "default-voice",  # provider 默认音色（回退基线）
                "speed": 1.0,
            }
        },
    }
    # 跳过 __init__（避免拉起真实会话依赖），仅承载 _tts_config_for_role 所需状态
    conn = ConnectionHandler.__new__(ConnectionHandler)
    conn.device_id = device_id
    conn.config = config
    conn.logger = setup_logging()
    return conn


def _role_config_for(conn):
    return ConnectionHandler._tts_config_for_role(conn)


# ---------------------------------------------------------------------------
# 断言⑤（AC-113/AC-114）：12 槽位对拍 + 缺位回退默认音色
# ---------------------------------------------------------------------------
class TestIT16_Assert5:
    def test_AC_113_all_12_slots_resolve(self, role_db, roles_json):
        """12 槽位全命中：会话装配出的 TTS 配置音色键与 VOICE_MAP 对拍一致。"""
        for gender in GENDERS:
            for tier in AGE_TIERS:
                device_id = f"dev-it16v-{gender}-{tier}"
                _seed_device(device_id)
                _bind_role(roles_json, device_id, gender, tier)
                conn = _make_conn(device_id)
                merged = _role_config_for(conn)
                expected = FAKE_VOICE_MAP[gender][tier]
                slot_conf = merged["TTS"][FAKE_PROVIDER_TYPE]
                for key, value in expected.items():
                    assert slot_conf[key] == value, (
                        f"槽位 {gender}/{tier} 键 {key} 对拍失败"
                    )
                # 覆盖之外的键保持原值（如默认 voice 键被覆盖时其余键不动）
                for base_key in ("speed",):
                    if base_key not in expected:
                        assert slot_conf[base_key] == 1.0

    def test_AC_114_no_role_returns_original_config(self, role_db, roles_json):
        """未绑定角色：装配返回原 config 原对象（provider 默认音色）。"""
        _seed_device("dev-it16v-norole")
        conn = _make_conn("dev-it16v-norole")
        assert _role_config_for(conn) is conn.config

    def test_AC_114_provider_without_map_falls_back(self, role_db, roles_json):
        """provider 无 VOICE_MAP（基类缺省 {}）：回退原 config，不抛错。

        注：gender/age_tier 枚举越界由 roles_file._normalize_role 校验拦截（文件模式 D-CHA-03），
        「越界」分支在纯函数层 tests/test_role_voice.py::AC-114 已覆盖。
        """
        _seed_device("dev-it16v-nomap")
        _bind_role(roles_json, "dev-it16v-nomap", "male", "infant")
        conn = _make_conn("dev-it16v-nomap", tts_type="it16nomapprov")
        assert _role_config_for(conn) is conn.config

    def test_AC_114_unknown_device_falls_back(self, role_db, roles_json):
        """设备不存在 / 无 device_id：回退原 config。"""
        conn = _make_conn("dev-it16v-no-device")
        assert _role_config_for(conn) is conn.config
        conn2 = _make_conn(None)
        assert _role_config_for(conn2) is conn2.config


# ---------------------------------------------------------------------------
# 断言⑥（AC-115）：会话建立按角色装配、更换角色新会话生效
# ---------------------------------------------------------------------------
class TestIT16_Assert6:
    def test_AC_115_bind_then_voice_applied_and_source_untouched(self, role_db, roles_json):
        """绑定角色后装配：音色键被覆盖且原 config 不被污染（深拷贝装配）。"""
        _seed_device("dev-it16v-rebind")
        conn = _make_conn("dev-it16v-rebind")
        original_voice = conn.config["TTS"][FAKE_PROVIDER_TYPE]["voice"]

        _bind_role(roles_json, "dev-it16v-rebind", "male", "senior")
        merged = _role_config_for(conn)

        assert merged["TTS"][FAKE_PROVIDER_TYPE]["voice"] == "vo-male-senior"
        # 原配置零污染：同一会话对象后续会话仍取默认音色直到重装配
        assert conn.config["TTS"][FAKE_PROVIDER_TYPE]["voice"] == original_voice
        assert merged is not conn.config

    def test_AC_115_rebind_takes_effect_on_new_session(self, role_db, roles_json):
        """更换角色：下一次「会话建立」装配出新音色（新会话生效口径）。"""
        _seed_device("dev-it16v-change")
        conn = _make_conn("dev-it16v-change")
        _bind_role(roles_json, "dev-it16v-change", "female", "infant")
        first = _role_config_for(conn)
        assert first["TTS"][FAKE_PROVIDER_TYPE]["voice"] == "vo-female-infant"

        # 更换角色（换性别换档位）→ 新会话再次装配
        _bind_role(roles_json, "dev-it16v-change", "male", "teen")
        second = _role_config_for(conn)
        assert second["TTS"][FAKE_PROVIDER_TYPE]["voice"] == "vo-male-teen"

        # 解绑 → 回落 provider 默认音色
        with db_mod.get_session() as s:
            device = s.query(Device).filter(
                Device.device_id == "dev-it16v-change").first()
            device.role_id = None
            s.commit()
        third = _role_config_for(conn)
        assert third is conn.config
        assert third["TTS"][FAKE_PROVIDER_TYPE]["voice"] == "default-voice"
