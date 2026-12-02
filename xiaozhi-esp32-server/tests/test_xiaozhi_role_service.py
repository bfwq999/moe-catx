# -*- coding: utf-8 -*-
"""T-30 单元测试：角色服务 RoleService（20261115_xiaozhi-role，AC-105/106/107/108）。

真实迁移链在独立临时文件库实跑（复用 test_db_migration 的 _fresh_db_url 口径），
角色数据经临时 roles.json 替身注入（文件模式 D-CHA-03）；绝不触碰 data/xiaozhi.db。
运行：cd xiaozhi-esp32-server && pytest tests/test_xiaozhi_role_service.py -v
"""
import os
import sys
import tempfile

import pytest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.user import database as db_mod
from core.user.models import Device
from core.user.role_service import RoleService, resolve_device_persona


def _fresh_db_url():
    """临时库：迁移全新建库（与 test_db_migration 同口径）。"""
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    return f"sqlite:///{path}", path


@pytest.fixture(scope="module")
def role_db():
    """模块级临时库：真实迁移链建库（含 t_roles + 种子 + t_devices.role_id）。"""
    url, path = _fresh_db_url()
    db_mod.db.init(url=url)
    yield db_mod.db
    if os.path.exists(path):
        os.remove(path)


def _seed_device(device_id: str, user_id: int = 1, role_description: str = None):
    with db_mod.get_session() as s:
        s.add(Device(user_id=user_id, device_id=device_id, device_name="测试设备",
                     is_default=True, role_description=role_description))
        s.commit()


def _role_id_by_name(roles_json, name: str):
    """按名字取角色 id（文件模式：读临时 roles.json 替身）。"""
    return roles_json.id_by_name(name)


# ---------------------------------------------------------------------------
# AC-105：清单接口只返回 enabled 角色、字段齐全
# ---------------------------------------------------------------------------
class TestListRoles_AC105:
    def test_AC_105_seed_roles_listed_with_full_fields(self, role_db, roles_json):
        """预置 8 角色在清单中，载荷字段齐全（id/name/gender/age_tier/tags/note）。"""
        result = RoleService().list_roles()
        assert result["success"] is True
        roles = result["roles"]
        assert len(roles) == 8
        names = {r["name"] for r in roles}
        assert {"豆豆", "糖糖", "皮皮", "朵朵", "阿哲", "小雨", "老周", "梅姨"} <= names
        for r in roles:
            assert {"id", "name", "gender", "age_tier",
                    "personality_tags", "persona_note"} <= set(r.keys())
            assert r["gender"] in ("male", "female")
            assert r["age_tier"] in ("infant", "child", "teen", "youth", "middle", "senior")
            assert isinstance(r["personality_tags"], list)

    def test_AC_105_disabled_role_excluded(self, role_db, roles_json):
        """enabled=false 的角色不出现在清单（仅 enabled 口径）。"""
        roles_json.update("老周", enabled=False)
        try:
            result = RoleService().list_roles()
            names = {r["name"] for r in result["roles"]}
            assert "老周" not in names
            assert "梅姨" in names
        finally:
            roles_json.update("老周", enabled=True)


# ---------------------------------------------------------------------------
# AC-106/AC-107：bind_role 绑定/更换/解绑 + 参数与归属校验
# ---------------------------------------------------------------------------
class TestBindRole_AC106_AC107:
    def test_AC_107_bind_updates_role_id(self, role_db, roles_json):
        """合法绑定把 t_devices.role_id 落库，返回载荷含最新 role_id。"""
        _seed_device("dev-bind-1", user_id=1)
        role = _role_id_by_name(roles_json, "豆豆")
        result = RoleService().bind_role(1, "dev-bind-1", role)
        assert result["success"] is True
        assert result["device"]["role_id"] == role
        with db_mod.get_session() as s:
            device = s.query(Device).filter(Device.device_id == "dev-bind-1").first()
            assert device.role_id == role

    def test_AC_107_rebind_switches_role(self, role_db, roles_json):
        """更换角色：role_id 覆写为新角色。"""
        _seed_device("dev-bind-2", user_id=1)
        old = _role_id_by_name(roles_json, "豆豆")
        new = _role_id_by_name(roles_json, "梅姨")
        svc = RoleService()
        assert svc.bind_role(1, "dev-bind-2", old)["success"] is True
        result = svc.bind_role(1, "dev-bind-2", new)
        assert result["success"] is True
        assert result["device"]["role_id"] == new

    def test_AC_107_unbind_with_null(self, role_db, roles_json):
        """role_id=null 解绑：落库 NULL（恢复默认人设口径）。"""
        _seed_device("dev-bind-3", user_id=1)
        role = _role_id_by_name(roles_json, "糖糖")
        svc = RoleService()
        assert svc.bind_role(1, "dev-bind-3", role)["success"] is True
        result = svc.bind_role(1, "dev-bind-3", None)
        assert result["success"] is True
        assert result["device"]["role_id"] is None
        with db_mod.get_session() as s:
            device = s.query(Device).filter(Device.device_id == "dev-bind-3").first()
            assert device.role_id is None

    def test_AC_106_empty_device_id_invalid_param(self, role_db, roles_json):
        """设备ID为空 → INVALID_PARAM。"""
        result = RoleService().bind_role(1, "  ", 1)
        assert result["success"] is False
        assert result["code"] == "INVALID_PARAM"

    def test_AC_106_role_id_type_invalid_param(self, role_db, roles_json):
        """role_id 非整数非 null → INVALID_PARAM。"""
        result = RoleService().bind_role(1, "dev-bind-1", "abc")
        assert result["success"] is False
        assert result["code"] == "INVALID_PARAM"

    def test_AC_107_role_not_found(self, role_db, roles_json):
        """role_id 不存在 → NOT_FOUND，不落库。"""
        _seed_device("dev-bind-4", user_id=1)
        result = RoleService().bind_role(1, "dev-bind-4", 999999)
        assert result["success"] is False
        assert result["code"] == "NOT_FOUND"
        with db_mod.get_session() as s:
            device = s.query(Device).filter(Device.device_id == "dev-bind-4").first()
            assert device.role_id is None

    def test_AC_107_disabled_role_not_bindable(self, role_db, roles_json):
        """停用角色不可绑定 → NOT_FOUND。"""
        _seed_device("dev-bind-5", user_id=1)
        role_id = roles_json.id_by_name("小雨")
        roles_json.update("小雨", enabled=False)
        try:
            result = RoleService().bind_role(1, "dev-bind-5", role_id)
            assert result["success"] is False
            assert result["code"] == "NOT_FOUND"
        finally:
            roles_json.update("小雨", enabled=True)

    def test_AC_107_device_not_owned_not_found(self, role_db, roles_json):
        """设备不存在或非本人（越权）→ NOT_FOUND，不落库。"""
        _seed_device("dev-bind-6", user_id=7)
        role = _role_id_by_name(roles_json, "皮皮")
        # 他人设备
        result = RoleService().bind_role(1, "dev-bind-6", role)
        assert result["success"] is False
        assert result["code"] == "NOT_FOUND"
        # 不存在的设备
        result = RoleService().bind_role(1, "dev-no-such", role)
        assert result["success"] is False
        assert result["code"] == "NOT_FOUND"


# ---------------------------------------------------------------------------
# AC-108：resolve_device_persona 三分支优先级
# ---------------------------------------------------------------------------
class TestResolvePersona_AC108:
    def test_AC_108_role_id_branch_highest_priority(self, role_db, roles_json):
        """role_id 命中时角色段优先于 role_description（结构化优先）。"""
        _seed_device("dev-persona-1", user_id=1,
                     role_description="旧自由文本角色描述")
        role = _role_id_by_name(roles_json, "阿哲")
        with db_mod.get_session() as s:
            device = s.query(Device).filter(Device.device_id == "dev-persona-1").first()
            device.role_id = role
            s.commit()
        persona = resolve_device_persona("dev-persona-1")
        assert persona is not None
        assert "阿哲" in persona
        assert "旧自由文本角色描述" not in persona

    def test_AC_108_role_description_fallback(self, role_db, roles_json):
        """无 role_id 时回退 role_description 原文（零回归）。"""
        _seed_device("dev-persona-2", user_id=1,
                     role_description="你是一位耐心的科学老师")
        persona = resolve_device_persona("dev-persona-2")
        assert persona == "你是一位耐心的科学老师"

    def test_AC_108_no_role_returns_none(self, role_db, roles_json):
        """两者皆空 → None（调用方沿用全局默认 prompt，AC-120 回退口径）。"""
        _seed_device("dev-persona-3", user_id=1)
        assert resolve_device_persona("dev-persona-3") is None
        assert resolve_device_persona("") is None
        assert resolve_device_persona("dev-no-such-device") is None

    def test_AC_108_unbind_falls_back_to_description(self, role_db, roles_json):
        """解绑后（role_id=NULL）回落 role_description 分支。"""
        _seed_device("dev-persona-4", user_id=1,
                     role_description="解绑后的自由文本")
        role = _role_id_by_name(roles_json, "老周")
        svc = RoleService()
        svc.bind_role(1, "dev-persona-4", role)
        svc.bind_role(1, "dev-persona-4", None)
        assert resolve_device_persona("dev-persona-4") == "解绑后的自由文本"
