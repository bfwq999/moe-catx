# -*- coding: utf-8 -*-
"""pytest 配置：为闹钟接口单测准备内存 SQLite + 必要的外部依赖 mock。

运行环境需已安装 server 依赖（aiohttp / sqlalchemy / pytest / pytest-asyncio）：
    cd xiaozhi-esp32-server
    pip install -r requirements.txt
    pip install pytest pytest-asyncio
    pytest tests/test_alarm.py -v
"""
import os
import sys
import tempfile
import types

import pytest

# 让 tests/ 能 import core.*
SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)


# ---------------------------------------------------------------------------
# 内存数据库
# ---------------------------------------------------------------------------
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker
from sqlalchemy.pool import StaticPool

import core.user.models as models  # Reminder(单表 t_reminders) / Device
# moecat-remind（20261102_moecat-remind DM-CHA-02）：t_alarms 已并入单表 t_reminders，
# Alarm 保留为单表继承兼容子类（映射 t_reminders、自动带 kind='alarm'）。夹具建表/清理
# 随之切到 t_reminders；既有 test_alarm.py 用例本体零改动（零回归红线 SC-3）。


@pytest.fixture(scope="session")
def engine():
    # 用临时文件 SQLite 而非内存 StaticPool：
    # 生产用文件/MySQL，且 handle_add 经 run_in_executor 在子线程落库，
    # 内存 StaticPool 单连接跨线程存在可见性/隔离问题；文件库更贴近生产且稳定。
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    eng = create_engine(
        f"sqlite:///{path}",
        connect_args={"check_same_thread": False},
    )
    models.Reminder.__table__.create(eng, checkfirst=True)  # 单表（Alarm 兼容层同表）
    models.Device.__table__.create(eng, checkfirst=True)
    models.UserTheme.__table__.create(eng, checkfirst=True)  # 20261106_dh-expr-pack-ui
    yield eng
    eng.dispose()
    if os.path.exists(path):
        os.remove(path)


@pytest.fixture(autouse=True)
def clean_tables(engine):
    """每个测试后清空提醒单表/设备/用户主题表，保证用例间隔离（引擎整个 session 共享）。"""
    yield
    from sqlalchemy import text

    with engine.connect() as conn:
        conn.execute(text("DELETE FROM t_reminders"))
        conn.execute(text("DELETE FROM t_devices"))
        conn.execute(text("DELETE FROM t_user_theme"))
        conn.commit()


@pytest.fixture
def session_factory(engine):
    return sessionmaker(bind=engine, expire_on_commit=False)


@pytest.fixture(autouse=True)
def patch_sessions(session_factory, monkeypatch):
    """把 alarm_handler 与 mcp_handler 的 get_session 指向内存库。"""
    sm = session_factory

    def fake_get_session():
        return sm()

    monkeypatch.setattr("core.api.alarm_handler.get_session", fake_get_session)
    monkeypatch.setattr(
        "core.providers.tools.device_mcp.mcp_handler.get_session", fake_get_session
    )


@pytest.fixture(autouse=True)
def patch_token(monkeypatch):
    """JWT decode 直接返回固定用户。"""
    def fake_decode(token, config=None):
        return {"sub": "1"}
    monkeypatch.setattr("core.user.jwt_util.decode_token", fake_decode)
    # alarm_handler 直接 `from core.user.jwt_util import decode_token`，
    # 需同时打桩其模块内导入名，否则鉴权始终失败。
    monkeypatch.setattr("core.api.alarm_handler.decode_token", fake_decode)


@pytest.fixture(autouse=True)
def patch_device_service(monkeypatch):
    """用假 DeviceService 返回一台默认已绑定设备。"""
    from core.user import device as device_mod

    class FakeDeviceService:
        def list_devices(self, user_id, fields):
            return {
                "success": True,
                "devices": [
                    {
                        "device_id": "dev1",
                        "device_name": "测试设备",
                        "is_default": True,
                        "user_id": 1,
                    }
                ],
            }

    monkeypatch.setattr(device_mod, "DeviceService", FakeDeviceService)
    # alarm_handler 用 `from core.user.device import DeviceService` 在导入时绑定，
    # 仅 patch device 模块不足以生效，需同时 patch 其模块命名空间引用，
    # 否则真实 DeviceService 会走真实 get_session() 触发对 data/xiaozhi.db 的迁移。
    import core.api.alarm_handler as _ah

    monkeypatch.setattr(_ah, "DeviceService", FakeDeviceService)


# ---------------------------------------------------------------------------
# 角色文件目录替身（20261115_xiaozhi-role 文件模式 D-CHA-03）
# 角色定义唯一真源 = data/roles.json；测试经临时 JSON + 路径注入替代真库种子。
# ---------------------------------------------------------------------------
import json as _json

# 与 data/roles.json 同源的 8 预置角色（用例可就地改写）
DEFAULT_ROLES = [
    {"id": 1, "name": "豆豆", "gender": "male", "age_tier": "infant",
     "personality_tags": ["活泼", "暖心"], "persona_note": None, "enabled": True},
    {"id": 2, "name": "糖糖", "gender": "female", "age_tier": "infant",
     "personality_tags": ["温柔", "元气"], "persona_note": None, "enabled": True},
    {"id": 3, "name": "皮皮", "gender": "male", "age_tier": "child",
     "personality_tags": ["活泼", "幽默"], "persona_note": None, "enabled": True},
    {"id": 4, "name": "朵朵", "gender": "female", "age_tier": "child",
     "personality_tags": ["温柔", "元气"], "persona_note": None, "enabled": True},
    {"id": 5, "name": "阿哲", "gender": "male", "age_tier": "teen",
     "personality_tags": ["幽默", "毒舌"], "persona_note": None, "enabled": True},
    {"id": 6, "name": "小雨", "gender": "female", "age_tier": "youth",
     "personality_tags": ["温柔", "暖心"], "persona_note": None, "enabled": True},
    {"id": 7, "name": "老周", "gender": "male", "age_tier": "middle",
     "personality_tags": ["冷静", "幽默"], "persona_note": None, "enabled": True},
    {"id": 8, "name": "梅姨", "gender": "female", "age_tier": "senior",
     "personality_tags": ["暖心", "温柔"], "persona_note": None, "enabled": True},
]


class RolesFileStub:
    """临时 roles.json 控制器：改写即落盘（服务/文件单点每次读盘，天然生效）。"""

    def __init__(self, path: str):
        self.path = path
        self.roles = [dict(r) for r in DEFAULT_ROLES]
        self.flush()

    def flush(self):
        with open(self.path, "w", encoding="utf-8") as f:
            _json.dump(self.roles, f, ensure_ascii=False)

    def id_by_name(self, name, include_disabled=False):
        for r in self.roles:
            if r["name"] == name and (include_disabled or r["enabled"]):
                return r["id"]
        return None

    def update(self, name, **overrides):
        for r in self.roles:
            if r["name"] == name:
                r.update(overrides)
                self.flush()
                return
        raise KeyError(name)

    def append(self, **kwargs):
        """追加自定义角色（id 自动取 max+1），返回其 id。"""
        next_id = max((r["id"] for r in self.roles), default=0) + 1
        role = {"id": next_id, "name": kwargs.get("name", f"自定义{next_id}"),
                "gender": kwargs.get("gender", "male"),
                "age_tier": kwargs.get("age_tier", "youth"),
                "personality_tags": kwargs.get("personality_tags", []),
                "persona_note": kwargs.get("persona_note"),
                "enabled": kwargs.get("enabled", True)}
        if "prompt_file" in kwargs:
            role["prompt_file"] = kwargs["prompt_file"]
        self.roles.append(role)
        self.flush()
        return next_id

    def write_doc(self, rel_path: str, text: str) -> str:
        """写角色提示词文档（20261116_role-prompt：相对索引文件所在目录）。"""
        p = os.path.join(os.path.dirname(self.path), rel_path)
        parent = os.path.dirname(p)
        if parent:
            os.makedirs(parent, exist_ok=True)
        with open(p, "w", encoding="utf-8") as f:
            f.write(text)
        return p


@pytest.fixture
def roles_json(tmp_path, monkeypatch):
    """角色文件替身 fixture：临时 roles.json + 单点路径注入；用例结束自动还原。"""
    from core.user import roles_file

    stub = RolesFileStub(str(tmp_path / "roles.json"))
    roles_file.set_roles_file(stub.path)
    yield stub
    roles_file.set_roles_file(None)
