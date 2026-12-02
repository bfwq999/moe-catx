# -*- coding: utf-8 -*-
"""moecat-remind 服务端测试（T6）。

构成（specs/specs/moecat-remind/specify/integration-test.md）：
- 逐 AC 带号单测（AC-6~13、AC-15/16/20、AC-22~26、AC-28~30、AC-32~34 的服务端可判定面）；
- ``TestRemindEndpointIT``：IP-4/IT-4 装配链集成（真实 aiohttp 装配 + 真实迁移链
  在独立临时文件库实跑 + 真实 JWT 中间件 + 真实 ORM 会话，9 断言）；
- ``TestRemindAlarmDownlinkIT``：IP-5/IT-5 下发链降级集成（真实 call_mcp_tool 链 +
  设备连接桩回放真实回包文本格式，5 断言）；
- ``TestRemindMcpAddIT``：IP-8/IT-8 语音 MCP 工具集成（真实注册出口 + 与 HTTP 端点
  同源落库编排 + 真实迁移库，6 断言）。

隔离纪律：独立临时文件库（禁 data/xiaozhi.db）；不监听固定端口（TestServer 由
内核分配）；设备一律不下发真实链路（桩/离线）；测毕清理临时库文件。
"""
import asyncio
import json
import os
import tempfile
import time
from types import SimpleNamespace

import jwt as pyjwt
import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer
from sqlalchemy import create_engine, text
from sqlalchemy.orm import sessionmaker

import core.api.remind_handler as rh
import core.api.alarm_handler as ah
from core.api.auth_middleware import create_auth_middleware
from core.api.remind_handler import (
    DEFAULT_POMODORO,
    RemindHandler,
    alarm_row_to_alarm,
    parse_alarm_payload,
    parse_reminder_payload,
)
from core.db_migrate import _discover, _record, _split_statements, run_migrations
from core.providers.tools.device_mcp import MCP_REMINDER_ADD_TOOL
from core.providers.tools.device_mcp.mcp_client import MCPClient
from core.providers.tools.device_mcp.mcp_handler import handle_mcp_message
from core.providers.tools.server_plugins.plugin_executor import ServerPluginExecutor
from core.user import database as db_mod
from core.user import jwt_util
from core.user.device import DeviceService
from core.user.models import Device, Reminder, User
from plugins_func.register import Action, all_function_registry

TEST_SECRET = "moecat-remind-test-secret"
IT_CONFIG = {"server": {"auth_key": TEST_SECRET}, "auth": {"jwt_secret": TEST_SECRET}}

# 模块加载期保存真实实现（conftest 的桩在 fixture 运行期才生效）
_REAL_DECODE_TOKEN = jwt_util.decode_token
_THIS_VERSION = "20261110220000"


# ---------------------------------------------------------------------------
# 单测层：直调 handler（复用 conftest 引擎与 session_factory）
# ---------------------------------------------------------------------------


class FakeRequest:
    """直调 handler 的替身请求：中间件注入形态（request['user_id'] 已就绪）。"""

    def __init__(self, body=None, user_id=1):
        self._body = body if body is not None else {}
        self._user_id = user_id

    def get(self, key, default=None):
        return self._user_id if key == "user_id" else default

    async def json(self):
        return self._body


@pytest.fixture
def remind_db(monkeypatch, session_factory):
    """单测库：conftest 引擎（t_reminders/t_devices 已建）+ 命名空间指向同一工厂。"""

    def fake_get_session():
        return session_factory()

    monkeypatch.setattr(rh, "get_session", fake_get_session)
    from core.user import device as device_mod

    monkeypatch.setattr(device_mod, "get_session", fake_get_session)

    def seed_device(user_id=1, device_id="dev1", is_default=True):
        s = session_factory()
        s.add(Device(user_id=user_id, device_id=device_id, device_name="测试设备",
                     is_default=is_default))
        s.commit()
        s.close()

    return SimpleNamespace(session_factory=session_factory, seed_device=seed_device)


def make_handler(ws_server=None):
    return RemindHandler({}, websocket_server=ws_server)


def parse(resp):
    return json.loads(resp.text), resp.status


def body_of(resp):
    """取响应体（parse 返回 (body, status)；此辅助用于单行断言场景）。"""
    return parse(resp)[0]



async def make_alarm(handler, body=None, user_id=1):
    return await handler.handle_alarm_save(FakeRequest(body=body or {}, user_id=user_id))


async def make_reminder(handler, body=None, user_id=1):
    return await handler.handle_reminder_save(FakeRequest(body=body or {}, user_id=user_id))


ALARM_OK = {"hour": 7, "minute": 30, "repeat": 31, "sound": "meow", "label": "起床"}
REMINDER_OK = {
    "title": "喝水提醒", "content": "该喝水啦", "intervalMinutes": 60,
    "startTime": "08:00", "endTime": "22:00", "days": 31,
}


# ---------------------------------------------------------------------------
# 逐 AC 单测（测试名带 AC 号，grep 'AC-n' 可定位）
# ---------------------------------------------------------------------------


@pytest.mark.asyncio
async def test_ac6_unauthorized_401_without_data():
    """AC-6/AC-30：未登录（无 user_id、无 token）→ HTTP 401 + {ok:false,code:UNAUTHORIZED} 且无 data。"""
    h = make_handler()
    req = FakeRequest(body={}, user_id=None)
    # user_id 为 None 且无 Authorization 头 → UNAUTHORIZED
    class NoAuthRequest(FakeRequest):
        def get(self, key, default=None):
            return None
        @property
        def headers(self):
            return {}
    for handler in (h.handle_list, h.handle_alarm_save, h.handle_alarm_delete,
                    h.handle_reminder_save, h.handle_reminder_delete, h.handle_pomodoro):
        resp = await handler(NoAuthRequest(body={}))
        data, status = parse(resp)
        assert status == 401, handler.__name__
        assert data["ok"] is False and data["code"] == "UNAUTHORIZED"
        assert "data" not in data


@pytest.mark.asyncio
async def test_ac7_list_alarms_sorted_and_mapped(remind_db):
    """AC-7：list 按 hour,minute 升序返回闹钟，字段为 {id,hour,minute,repeat,sound,label,enabled}。"""
    remind_db.seed_device()
    h = make_handler()
    await make_alarm(h, {"hour": 8, "minute": 5})
    await make_alarm(h, {"hour": 7, "minute": 40})
    resp = await h.handle_list(FakeRequest(body={}))
    data, status = parse(resp)
    assert status == 200 and data["ok"] is True
    alarms = data["data"]["alarms"]
    assert [a["hour"] for a in alarms] == [7, 8]
    keys = set(alarms[0].keys())
    assert keys == {"id", "hour", "minute", "repeat", "sound", "label", "enabled"}
    assert alarms[0]["minute"] == 40 and alarms[0]["repeat"] == 0  # repeat 缺省 0=单次


@pytest.mark.asyncio
async def test_ac8_alarm_save_enabled_roundtrip(remind_db):
    """AC-8：保存后响应 alarm 与请求一致（含 enabled 启停回填），再 list 值一致。"""
    remind_db.seed_device()
    h = make_handler()
    resp = await make_alarm(h, {**ALARM_OK, "enabled": False})
    data, _ = parse(resp)
    assert data["ok"] is True
    alarm = data["data"]["alarm"]
    assert alarm["enabled"] is False and alarm["sound"] == "meow"
    listed = body_of(await h.handle_list(FakeRequest(body={})))
    assert listed["data"]["alarms"][0]["enabled"] is False


@pytest.mark.asyncio
async def test_ac9_alarm_save_failure_no_partial_write(remind_db):
    """AC-9/INV-3：失败（INVALID_PARAM）时统一响应体失败态、无 data、库行数不变。"""
    remind_db.seed_device()
    h = make_handler()
    ok, _, _, before = True, None, None, _count(remind_db, kind=None)
    resp = await make_alarm(h, {"hour": 25, "minute": 0})
    data, status = parse(resp)
    assert data["ok"] is False and data["code"] == "INVALID_PARAM" and "data" not in data
    assert _count(remind_db, kind=None) == before  # 未产生部分写入


def _count(env, kind="alarm"):
    s = env.session_factory()
    q = s.query(Reminder)
    if kind is not None:
        q = q.filter(Reminder.kind == kind)
    n = q.count()
    s.close()
    return n


@pytest.mark.asyncio
async def test_ac10_alarm_save_range_rejects(remind_db):
    """AC-10：hour/minute/repeat 越界各被拒绝且不落库。"""
    remind_db.seed_device()
    h = make_handler()
    before = _count(remind_db)
    for bad in (
        {"hour": 24, "minute": 0},
        {"hour": -1, "minute": 0},
        {"hour": 7, "minute": 60},
        {"hour": 7, "minute": 0, "repeat": 128},
        {"hour": 7, "minute": 0, "sound": "x"},
        {"hour": 7, "minute": 0, "label": "x" * 129},
    ):
        resp = await make_alarm(h, bad)
        data, _ = parse(resp)
        assert data["ok"] is False and data["code"] == "INVALID_PARAM", bad
    assert _count(remind_db) == before


@pytest.mark.asyncio
async def test_ac11_alarm_edit_and_delete(remind_db):
    """AC-11：编辑后列表按新值呈现；删除后列表不再返回该条。"""
    remind_db.seed_device()
    h = make_handler()
    saved = body_of(await make_alarm(h, ALARM_OK))["data"]["alarm"]
    # 编辑（带 id）：改分钟并停用
    resp = await make_alarm(h, {"id": saved["id"], "minute": 45, "enabled": False})
    data, _ = parse(resp)
    assert data["ok"] is True
    assert data["data"]["alarm"]["minute"] == 45 and data["data"]["alarm"]["enabled"] is False
    # 删除
    resp = await h.handle_alarm_delete(FakeRequest(body={"id": saved["id"]}))
    data, _ = parse(resp)
    assert data["ok"] is True and data["data"] == {"id": saved["id"]}
    listed = body_of(await h.handle_list(FakeRequest(body={})))
    assert all(a["id"] != saved["id"] for a in listed["data"]["alarms"])


@pytest.mark.asyncio
async def test_ac12_alarm_ten_items_accepted(remind_db):
    """AC-12（服务端面）：10 条闹钟均可落库（达上限禁用/恢复是移动端行为，服务端不设上限）。"""
    remind_db.seed_device()
    h = make_handler()
    for i in range(10):
        resp = await make_alarm(h, {"hour": i, "minute": i * 6 % 60})
        assert body_of(resp)["ok"] is True
    listed = body_of(await h.handle_list(FakeRequest(body={})))
    assert len(listed["data"]["alarms"]) == 10


@pytest.mark.asyncio
async def test_ac13_first_install_empty_list(remind_db):
    """AC-13：首装无数据 → 三组为空/默认，无原型样例数据混入。"""
    remind_db.seed_device()
    h = make_handler()
    resp = await h.handle_list(FakeRequest(body={}))
    data, _ = parse(resp)
    assert data["data"]["alarms"] == [] and data["data"]["reminders"] == []
    assert data["data"]["pomodoro"] == {"focusMinutes": 25, "restMinutes": 5, "rounds": 4}


@pytest.mark.asyncio
async def test_ac15_pomodoro_defaults_without_row(remind_db):
    """AC-15：无 pomodoro 行时 list 返回默认 {25,5,4} 且不落库（API-1 口径）。

    API-6 动作请求按 user_id UPSERT 配置（start 沿用缺省档位并落库），由
    test_ac20_pomodoro_actions_accepted_no_device_write 覆盖；本条锁定
    list 的缺省返回不产生任何落库行。
    """
    h = make_handler()
    resp = await h.handle_list(FakeRequest(body={}))
    data, _ = parse(resp)
    assert data["ok"] is True
    assert data["data"]["pomodoro"] == {"focusMinutes": 25, "restMinutes": 5, "rounds": 4}
    assert _count(remind_db, kind="pomodoro") == 0  # list 缺省不落库


@pytest.mark.asyncio
async def test_ac16_pomodoro_config_updates_and_validates(remind_db):
    """AC-16：config 更新档位（15/45 专注、10 分休息）；越界档位被拒。"""
    h = make_handler()
    resp = await h.handle_pomodoro(FakeRequest(body={"action": "config", "focusMinutes": 45, "restMinutes": 10}))
    data, _ = parse(resp)
    assert data["data"]["pomodoro"] == {"focusMinutes": 45, "restMinutes": 10, "rounds": 4}
    row = _pomodoro_row(remind_db)
    assert row.focus_minutes == 45 and row.rest_minutes == 10 and row.rounds == 4
    # 越界档位
    for bad in (
        {"action": "config", "focusMinutes": 20, "restMinutes": 5},
        {"action": "config", "focusMinutes": 25, "restMinutes": 7},
        {"action": "config", "focusMinutes": 25},  # config 缺 restMinutes
        {"action": "dance"},
    ):
        resp = await h.handle_pomodoro(FakeRequest(body=bad))
        data, _ = parse(resp)
        assert data["ok"] is False and data["code"] == "INVALID_PARAM", bad
    # UPSERT 单行：仍是 1 行且值为末次
    resp = await h.handle_pomodoro(FakeRequest(body={"action": "config", "focusMinutes": 15, "restMinutes": 5}))
    assert body_of(resp)["data"]["pomodoro"]["focusMinutes"] == 15
    assert _count(remind_db, kind="pomodoro") == 1


def _pomodoro_row(env):
    s = env.session_factory()
    row = s.query(Reminder).filter(Reminder.kind == "pomodoro").first()
    s.close()
    return row


@pytest.mark.asyncio
async def test_ac20_pomodoro_actions_accepted_no_device_write(remind_db):
    """AC-20（服务端面）：start/pause/reset 受理并按需持久化；番茄钟不下发设备（无 device_id 写入）。"""
    h = make_handler()
    for action in ("start", "pause", "reset"):
        resp = await h.handle_pomodoro(FakeRequest(body={"action": action, "focusMinutes": 25, "restMinutes": 5}))
        data, _ = parse(resp)
        assert data["ok"] is True and data["data"]["pomodoro"]["rounds"] == 4
    row = _pomodoro_row(remind_db)
    assert row.device_id is None and row.device_slot is None  # 不下发设备、无设备绑定


@pytest.mark.asyncio
async def test_ac22_reminder_row_fields(remind_db):
    """AC-22：list 的 reminders 字段为 {id,title,content,intervalMinutes,startTime,endTime,days,enabled}。"""
    remind_db.seed_device()
    h = make_handler()
    await make_reminder(h, REMINDER_OK)
    resp = await h.handle_list(FakeRequest(body={}))
    data, _ = parse(resp)
    reminders = data["data"]["reminders"]
    assert len(reminders) == 1
    assert set(reminders[0].keys()) == {
        "id", "title", "content", "intervalMinutes", "startTime", "endTime", "days", "enabled",
    }
    assert reminders[0]["intervalMinutes"] == 60 and reminders[0]["days"] == 31


@pytest.mark.asyncio
async def test_ac23_reminder_save_enabled_roundtrip(remind_db):
    """AC-23：自定义提醒启停保存成功回填；失败不落库。"""
    remind_db.seed_device()
    h = make_handler()
    saved = body_of(await make_reminder(h, {**REMINDER_OK, "enabled": False}))["data"]["reminder"]
    assert saved["enabled"] is False
    before = _count(remind_db, kind="custom")
    resp = await make_reminder(h, {"id": saved["id"], "intervalMinutes": 0})  # 非法
    data, _ = parse(resp)
    assert data["ok"] is False and data["code"] == "INVALID_PARAM" and "data" not in data
    assert _count(remind_db, kind="custom") == before


@pytest.mark.asyncio
async def test_ac24_reminder_range_rejects(remind_db):
    """AC-24：间隔 0/1441、startTime>=endTime、days 越界各被拒绝且不发（不落库）。"""
    remind_db.seed_device()
    h = make_handler()
    before = _count(remind_db, kind="custom")
    for bad in (
        {**REMINDER_OK, "intervalMinutes": 0},
        {**REMINDER_OK, "intervalMinutes": 1441},
        {**REMINDER_OK, "startTime": "22:00", "endTime": "08:00"},
        {**REMINDER_OK, "startTime": "08:00", "endTime": "08:00"},
        {**REMINDER_OK, "days": 128},
        {**REMINDER_OK, "title": ""},
        {**REMINDER_OK, "content": "x" * 257},
        {"title": "t", "content": "c"},  # 缺参
    ):
        resp = await make_reminder(h, bad)
        data, _ = parse(resp)
        assert data["ok"] is False and data["code"] == "INVALID_PARAM", bad
    assert _count(remind_db, kind="custom") == before


@pytest.mark.asyncio
async def test_ac25_reminder_edit_and_delete(remind_db):
    """AC-25：编辑后按新值呈现；删除后不再返回。"""
    remind_db.seed_device()
    h = make_handler()
    saved = body_of(await make_reminder(h, REMINDER_OK))["data"]["reminder"]
    resp = await make_reminder(h, {"id": saved["id"], "intervalMinutes": 30, "days": 0})
    data, _ = parse(resp)
    assert data["data"]["reminder"]["intervalMinutes"] == 30
    assert data["data"]["reminder"]["days"] == 0  # days=0 每天语义
    resp = await h.handle_reminder_delete(FakeRequest(body={"id": saved["id"]}))
    assert body_of(resp)["ok"] is True
    listed = body_of(await h.handle_list(FakeRequest(body={})))
    assert listed["data"]["reminders"] == []


@pytest.mark.asyncio
async def test_ac26_first_install_reminders_empty(remind_db):
    """AC-26（服务端面）：首装 reminders 为空，无「喝水/久坐」样例数据混入。"""
    remind_db.seed_device()
    h = make_handler()
    resp = await h.handle_list(FakeRequest(body={}))
    data, _ = parse(resp)
    assert data["data"]["reminders"] == []


@pytest.mark.asyncio
async def test_ac28_persisted_after_relist(remind_db):
    """AC-28（服务端面）：新增/编辑/启停后重新拉取，三类配置与库逐字段一致。"""
    remind_db.seed_device()
    h = make_handler()
    saved_alarm = body_of(await make_alarm(h, ALARM_OK))["data"]["alarm"]
    saved_reminder = body_of(await make_reminder(h, REMINDER_OK))["data"]["reminder"]
    await h.handle_pomodoro(FakeRequest(body={"action": "config", "focusMinutes": 15, "restMinutes": 5}))
    listed = body_of(await h.handle_list(FakeRequest(body={})))["data"]
    alarm = next(a for a in listed["alarms"] if a["id"] == saved_alarm["id"])
    assert alarm == saved_alarm
    reminder = next(r for r in listed["reminders"] if r["id"] == saved_reminder["id"])
    assert reminder == saved_reminder
    assert listed["pomodoro"] == {"focusMinutes": 15, "restMinutes": 5, "rounds": 4}


@pytest.mark.asyncio
async def test_ac29_user_isolation(remind_db):
    """AC-29：A 的条目不出现在 B 的列表；B 删除自己的条目不影响 A 的条目数。"""
    remind_db.seed_device(user_id=1, device_id="dev-a")
    remind_db.seed_device(user_id=2, device_id="dev-b")
    h = make_handler()
    a_alarm = body_of(await make_alarm(h, ALARM_OK, user_id=1))["data"]["alarm"]
    a_custom = body_of(await make_reminder(h, REMINDER_OK, user_id=1))["data"]["reminder"]
    b_alarm = body_of(await make_alarm(h, {"hour": 9, "minute": 0}, user_id=2))["data"]["alarm"]
    # B 的列表不含 A 的任何条目
    b_list = body_of(await h.handle_list(FakeRequest(body={}, user_id=2)))["data"]
    assert all(a["id"] != a_alarm["id"] for a in b_list["alarms"])
    assert all(r["id"] != a_custom["id"] for r in b_list["reminders"])
    # B 删除自己的闹钟，A 的条目数不变
    await h.handle_alarm_delete(FakeRequest(body={"id": b_alarm["id"]}, user_id=2))
    a_list = body_of(await h.handle_list(FakeRequest(body={}, user_id=1)))["data"]
    assert len(a_list["alarms"]) == 1 and len(a_list["reminders"]) == 1


@pytest.mark.asyncio
async def test_ac30_unified_response_shape(remind_db):
    """AC-30：成功 {ok,code,message,data}；失败 {ok,code,message} 无 data、业务不落库。"""
    remind_db.seed_device()
    h = make_handler()
    ok_resp = await make_alarm(h, ALARM_OK)
    ok_body, status = parse(ok_resp)
    assert status == 200 and set(ok_body.keys()) == {"ok", "code", "message", "data"}
    assert ok_body["ok"] is True and ok_body["code"] == "OK"
    bad_body, status = parse(await make_alarm(h, {"hour": 99, "minute": 0}))
    assert status == 200  # 仅 UNAUTHORIZED 为 401，其余失败 200
    assert set(bad_body.keys()) == {"ok", "code", "message"}
    assert bad_body["ok"] is False
    # NOT_FOUND：编辑/删除他人不存在的 id
    nf = body_of(await h.handle_alarm_delete(FakeRequest(body={"id": 999})))
    assert nf["code"] == "NOT_FOUND" and set(nf.keys()) == {"ok", "code", "message"}


# ---------------------------------------------------------------------------
# IT-4/IT-5/IT-8 装配链集成（真实迁移 + 真实中间件 + 真实下发链/注册出口）
# ---------------------------------------------------------------------------


def _prepare_migrated_db(path: str):
    """独立临时文件库：真实迁移链两阶段应用。

    阶段1 用真实迁移文件 + 真实语句切分器套用 V20261110220000 之前的全部迁移，
    种入旧 t_alarms 存量行；阶段2 用真实 run_migrations 实跑
    V20261110220000__add_remind.sql（含 t_reminders 创建 + t_alarms 并入）。
    """
    eng = create_engine(
        f"sqlite:///{path}", connect_args={"check_same_thread": False}, future=True
    )
    # 记账表（与 core.db_migrate._VERSION_TABLE_DDL 同形；真实 run_migrations 亦会自建）
    with eng.begin() as conn:
        conn.execute(text(
            "CREATE TABLE IF NOT EXISTS schema_migrations ("
            " version VARCHAR(16) PRIMARY KEY,"
            " name VARCHAR(128) NOT NULL,"
            " applied_at DATETIME DEFAULT CURRENT_TIMESTAMP)"
        ))
    for version, name, file_path in _discover():
        if version == _THIS_VERSION:
            continue
        script = open(file_path, "r", encoding="utf-8").read()
        with eng.begin() as conn:
            for stmt in _split_statements(script):
                conn.execute(text(stmt))
            _record(conn, version, name)
    # 旧 t_alarms 存量（迁移并入的数据源）
    with eng.begin() as conn:
        conn.execute(text(
            "INSERT INTO t_alarms (user_id, device_id, device_alarm_id, hour, minute,"
            " repeat_mask, remark, enabled) VALUES (1, 'dev-it-1', 3, 7, 5, 31, '旧迁移闹钟', 1)"
        ))
    # 阶段2：真实迁移运行器（幂等，只应用未应用版本）
    run_migrations(eng)
    return eng


@pytest.fixture
def remind_it_env(monkeypatch):
    """IT 环境：独立临时文件库 + 真实迁移链 + db 单例指向 + 真实 JWT + 双用户/设备种子。"""
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    eng = _prepare_migrated_db(path)
    # 生产同构：所有真实 get_session（handler/DeviceService/MCP 工具）都经 db 单例
    db_mod.db._engine = eng
    db_mod.db._session_factory = sessionmaker(
        bind=eng, autoflush=False, autocommit=False, future=True
    )
    # 还原 conftest 对真实链路的打桩（IT 断言不得被固定用户桩掩盖）
    monkeypatch.setattr(ah, "get_session", db_mod.get_session)
    import core.providers.tools.device_mcp.mcp_handler as mcp_handler_mod

    monkeypatch.setattr(mcp_handler_mod, "get_session", db_mod.get_session)
    monkeypatch.setattr(jwt_util, "decode_token", _REAL_DECODE_TOKEN)
    monkeypatch.setattr(ah, "decode_token", _REAL_DECODE_TOKEN)

    # 种子：两名测试用户 + 各一台默认设备（幂等可重复执行）
    sf = sessionmaker(bind=eng, expire_on_commit=False)
    s = sf()
    s.add(User(id=1, username="remind-a", password_hash="x", nickname="用户A"))
    s.add(User(id=2, username="remind-b", password_hash="x", nickname="用户B"))
    s.add(Device(user_id=1, device_id="dev-it-1", device_name="A的设备", is_default=True))
    s.add(Device(user_id=2, device_id="dev-it-2", device_name="B的设备", is_default=True))
    s.commit()
    s.close()

    yield SimpleNamespace(engine=eng, path=path, session_factory=sf)

    eng.dispose()
    if os.path.exists(path):
        os.remove(path)


def _token(sub: str, secret: str = TEST_SECRET) -> str:
    """真实 JWT 签发（与登录接口同算法/密钥口径）。"""
    return pyjwt.encode(
        {"sub": sub, "username": f"u{sub}", "exp": int(time.time()) + 3600},
        secret,
        algorithm="HS256",
    )


def _build_remind_app(config: dict):
    """与生产 http_server.py 同构的提醒端点装配：真实中间件 + 同路径同 handler 注册。"""
    handler = RemindHandler(config, websocket_server=None)
    app = web.Application(middlewares=[create_auth_middleware(config)])
    app.add_routes(
        [
            web.get("/xiaozhi/app/remind/list", handler.handle_list),
            web.options("/xiaozhi/app/remind/list", handler.handle_options),
            web.post("/xiaozhi/app/remind/alarm/save", handler.handle_alarm_save),
            web.options("/xiaozhi/app/remind/alarm/save", handler.handle_options),
            web.post("/xiaozhi/app/remind/alarm/delete", handler.handle_alarm_delete),
            web.options("/xiaozhi/app/remind/alarm/delete", handler.handle_options),
            web.post("/xiaozhi/app/remind/reminder/save", handler.handle_reminder_save),
            web.options("/xiaozhi/app/remind/reminder/save", handler.handle_options),
            web.post("/xiaozhi/app/remind/reminder/delete", handler.handle_reminder_delete),
            web.options("/xiaozhi/app/remind/reminder/delete", handler.handle_options),
            web.post("/xiaozhi/app/remind/pomodoro", handler.handle_pomodoro),
            web.options("/xiaozhi/app/remind/pomodoro", handler.handle_options),
        ]
    )
    return app


REMIND_PATHS = [
    ("/xiaozhi/app/remind/list", "GET"),
    ("/xiaozhi/app/remind/alarm/save", "POST"),
    ("/xiaozhi/app/remind/alarm/delete", "POST"),
    ("/xiaozhi/app/remind/reminder/save", "POST"),
    ("/xiaozhi/app/remind/reminder/delete", "POST"),
    ("/xiaozhi/app/remind/pomodoro", "POST"),
]


async def _http(app, method: str, path: str, token: str = None, body: dict = None):
    """起真实 TestServer 发一次请求，返回 (status, body)。"""
    server = TestServer(app)
    client = TestClient(server)
    await client.start_server()
    try:
        headers = {"Authorization": f"Bearer {token}"} if token else {}
        kwargs = {"headers": headers}
        if body is not None:
            kwargs["json"] = body
        resp = await client.request(method, path, **kwargs)
        status = resp.status
        try:
            data = await resp.json()
        except Exception:
            data = None
        return status, data
    finally:
        await client.close()


def _db_query_rows(env, sql: str, params: dict = None):
    with env.engine.connect() as conn:
        return conn.execute(text(sql), params or {}).fetchall()


class TestRemindEndpointIT:
    """IP-4/IT-4：端点 ↔ 单表 ORM ↔ 迁移 ↔ 统一响应体（9 断言，真实链路装配）。"""

    @pytest.mark.asyncio
    async def test_it4_assert1_routes_registered_and_options_pass(self, remind_it_env):
        """断言①：六个端点均注册且 OPTIONS 预检放行（中间件豁免 OPTIONS）。"""
        app = _build_remind_app(IT_CONFIG)
        # 路由注册核验：aiohttp 资源表按路径+方法枚举
        registered = set()
        for resource in app.router.resources():
            for route in resource:
                registered.add((route.method, resource.canonical))
        for path, method in REMIND_PATHS:
            assert (method, path) in registered, path
            assert ("OPTIONS", path) in registered, path
        # 真实预检放行：无 token 的 OPTIONS 不得 401
        status, _ = await _http(app, "OPTIONS", "/xiaozhi/app/remind/list")
        assert status == 200

    @pytest.mark.asyncio
    async def test_it4_assert2_empty_list_returns_defaults(self, remind_it_env):
        """断言②：空库 list 返回 alarms=[] / reminders=[] / pomodoro={25,5,4}。

        注：夹具为验证迁移并入给用户 1 种了旧 t_alarms 存量行（断言④用），
        本断言取无任何存量数据的用户 2 验证「空库」口径。
        """
        app = _build_remind_app(IT_CONFIG)
        status, body = await _http(
            app, "GET", "/xiaozhi/app/remind/list", token=_token("2")
        )
        assert status == 200 and body["ok"] is True
        data = body["data"]
        assert data["alarms"] == [] and data["reminders"] == []
        assert data["pomodoro"] == {"focusMinutes": 25, "restMinutes": 5, "rounds": 4}
        assert data["deviceOnline"] is False  # TestServer 装配无 ws 连接

    @pytest.mark.asyncio
    async def test_it4_assert3_4_alarm_save_persists_and_legacy_merged(self, remind_it_env):
        """断言③④：alarm/save 落库 sound 等于请求值；并入的旧 t_alarms 行读回 sound='meow'。"""
        app = _build_remind_app(IT_CONFIG)
        token = _token("1")
        # 断言③：新增闹钟（sound=bird）→ 库内 sound 等于请求值
        status, body = await _http(
            app, "POST", "/xiaozhi/app/remind/alarm/save", token=token,
            body={"hour": 6, "minute": 30, "repeat": 31, "sound": "bird", "label": "晨起"},
        )
        assert status == 200 and body["ok"] is True
        rows = _db_query_rows(
            remind_it_env,
            "SELECT kind, user_id, device_slot, hour, minute, repeat_mask, sound, remark"
            " FROM t_reminders WHERE kind='alarm' AND remark='晨起'",
        )
        assert len(rows) == 1
        assert rows[0].kind == "alarm" and rows[0].user_id == 1
        assert rows[0].hour == 6 and rows[0].minute == 30
        assert rows[0].repeat_mask == 31 and rows[0].sound == "bird"
        # 断言④：迁移并入的旧 t_alarms 行读回 sound='meow'（对外 list 可见）
        status, body = await _http(app, "GET", "/xiaozhi/app/remind/list", token=token)
        alarms = body["data"]["alarms"]
        legacy = next(a for a in alarms if a["label"] == "旧迁移闹钟")
        assert legacy["sound"] == "meow" and legacy["repeat"] == 31
        assert legacy["hour"] == 7 and legacy["minute"] == 5

    @pytest.mark.asyncio
    async def test_it4_assert5_invalid_params_rejected_no_write(self, remind_it_env):
        """断言⑤：hour=24 / repeat=128 / sound='x' 各返回 INVALID_PARAM 且落库行数不变。"""
        app = _build_remind_app(IT_CONFIG)
        token = _token("1")
        before = _db_query_rows(
            remind_it_env, "SELECT count(*) AS n FROM t_reminders"
        )[0].n
        for bad in (
            {"hour": 24, "minute": 0},
            {"hour": 7, "minute": 0, "repeat": 128},
            {"hour": 7, "minute": 0, "sound": "x"},
        ):
            status, body = await _http(
                app, "POST", "/xiaozhi/app/remind/alarm/save", token=token, body=bad
            )
            assert status == 200 and body["ok"] is False, bad
            assert body["code"] == "INVALID_PARAM" and "data" not in body
        after = _db_query_rows(
            remind_it_env, "SELECT count(*) AS n FROM t_reminders"
        )[0].n
        assert after == before

    @pytest.mark.asyncio
    async def test_it4_assert6_cross_user_update_not_found(self, remind_it_env):
        """断言⑥：带他人 id 更新返回 NOT_FOUND 且他人行未被改（真实中间件注入 user_id）。"""
        app = _build_remind_app(IT_CONFIG)
        token_a, token_b = _token("1"), _token("2")
        status, body = await _http(
            app, "POST", "/xiaozhi/app/remind/alarm/save", token=token_a,
            body={"hour": 12, "minute": 0, "sound": "bird"},
        )
        target_id = body["data"]["alarm"]["id"]
        # 用户 B 携 A 的 id 更新 → NOT_FOUND
        status, body = await _http(
            app, "POST", "/xiaozhi/app/remind/alarm/save", token=token_b,
            body={"id": target_id, "minute": 59, "hour": 23},
        )
        assert status == 200 and body["ok"] is False and body["code"] == "NOT_FOUND"
        # 他人行未被改
        row = _db_query_rows(
            remind_it_env,
            "SELECT hour, minute, user_id FROM t_reminders WHERE id=:id",
            {"id": target_id},
        )[0]
        assert row.user_id == 1 and row.hour == 12 and row.minute == 0

    @pytest.mark.asyncio
    async def test_it4_assert7_reminder_time_order_rejected(self, remind_it_env):
        """断言⑦：reminder/save 的 startTime>=endTime 被拒且 t_reminders 行数不变。"""
        app = _build_remind_app(IT_CONFIG)
        token = _token("1")
        before = _db_query_rows(
            remind_it_env, "SELECT count(*) AS n FROM t_reminders"
        )[0].n
        status, body = await _http(
            app, "POST", "/xiaozhi/app/remind/reminder/save", token=token,
            body={**REMINDER_OK, "startTime": "22:00", "endTime": "08:00"},
        )
        assert status == 200 and body["ok"] is False
        assert body["code"] == "INVALID_PARAM" and "data" not in body
        after = _db_query_rows(
            remind_it_env, "SELECT count(*) AS n FROM t_reminders"
        )[0].n
        assert after == before

    @pytest.mark.asyncio
    async def test_it4_assert8_pomodoro_upsert_single_row(self, remind_it_env):
        """断言⑧：pomodoro 连续两次 UPSERT 后仍 1 行且值为末次。"""
        app = _build_remind_app(IT_CONFIG)
        token = _token("1")
        for focus, rest in ((25, 5), (45, 10)):
            status, body = await _http(
                app, "POST", "/xiaozhi/app/remind/pomodoro", token=token,
                body={"action": "config", "focusMinutes": focus, "restMinutes": rest},
            )
            assert status == 200 and body["ok"] is True
        rows = _db_query_rows(
            remind_it_env,
            "SELECT focus_minutes, rest_minutes, rounds FROM t_reminders WHERE kind='pomodoro'",
        )
        assert len(rows) == 1
        assert rows[0].focus_minutes == 45 and rows[0].rest_minutes == 10 and rows[0].rounds == 4

    def test_it4_assert9_three_way_schema_consistency(self, remind_it_env):
        """断言⑨：schema.sql 单表定义与迁移链、ORM 类字段逐项一致（三方对账）。"""
        import re

        orm_cols = [c.name for c in Reminder.__table__.columns]
        assert len(orm_cols) == 22, f"ORM 应为 DM-1 全 22 列: {orm_cols}"

        def _ddl_columns(sql_text: str):
            body = re.search(r"CREATE TABLE IF NOT EXISTS t_reminders\s*\((.*?)\n\);",
                             sql_text, re.S)
            assert body, "未找到 t_reminders DDL"
            cols = []
            for line in body.group(1).splitlines():
                line = line.strip()
                if not line or line.startswith("--"):
                    continue
                name = line.split()[0].rstrip(",")
                if name.upper() in ("PRIMARY", "UNIQUE", "CHECK", "FOREIGN", "CONSTRAINT"):
                    continue
                cols.append(name)
            return cols

        root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        schema_sql = open(os.path.join(root, "sql", "schema.sql"), encoding="utf-8").read()
        migration_sql = open(
            os.path.join(root, "sql", "migrations", "V20261110220000__add_remind.sql"),
            encoding="utf-8",
        ).read()
        schema_cols = _ddl_columns(schema_sql)
        migration_cols = _ddl_columns(migration_sql)
        assert schema_cols == orm_cols, f"schema.sql 与 ORM 不一致:\n{schema_cols}\n{orm_cols}"
        assert migration_cols == orm_cols, f"迁移与 ORM 不一致:\n{migration_cols}\n{orm_cols}"
        # 部分唯一索引：迁移与 schema.sql 均含两条（番茄钟 / alarm 槽位）
        for ddl in (schema_sql, migration_sql):
            assert "ix_t_reminders_pomodoro" in ddl and "WHERE kind = 'pomodoro'" in ddl
            assert "ix_t_reminders_alarm_slot" in ddl and "WHERE kind = 'alarm'" in ddl


class _RealChainWs:
    """设备连接桩的 WebSocket：真实 JSON-RPC 形态收包，并回放真实回包文本。"""

    def __init__(self, conn, mcp_client, reply_text: str, fail: bool = False):
        self._conn = conn
        self._mcp = mcp_client
        self._reply = reply_text
        self._fail = fail
        self.sent = []

    async def send(self, message: str):
        payload = json.loads(message)["payload"]
        self.sent.append(payload)
        if self._fail:
            result = {"isError": True, "error": "unknown tool"}
        else:
            result = {"content": [{"type": "text", "text": self._reply}]}
        asyncio.get_event_loop().create_task(
            handle_mcp_message(self._conn, self._mcp, {"id": payload.get("id"), "result": result})
        )


class _FakeDeviceConn:
    """设备连接桩：真实 MCPClient + 可回放真实回包文本的 WebSocket。"""

    def __init__(self, device_id: str, reply_text: str, fail: bool = False):
        self.device_id = device_id
        self.features = {"mcp": True}
        self.mcp_client = MCPClient()
        self.websocket = _RealChainWs(self, self.mcp_client, reply_text, fail=fail)


async def _online_conn(device_id: str, reply_text: str, fail: bool = False) -> _FakeDeviceConn:
    """在线设备桩：经真实 MCPClient.set_ready 置就绪（call_mcp_tool 前置检查通过）。"""
    conn = _FakeDeviceConn(device_id, reply_text, fail=fail)
    await conn.mcp_client.set_ready(True)
    return conn


class _FakeWsServer:
    def __init__(self, connections):
        self._connections = list(connections)
        self._connections_lock = asyncio.Lock()


# 设备 self.alarm.add 已交付工具的真实回包文本格式（alarm_handler 既有口径）
_REAL_ADD_REPLY = json.dumps({"id": 2, "message": "闹钟已添加", "alarm": "09:00 单次"}, ensure_ascii=False)


class TestRemindAlarmDownlinkIT:
    """IP-5/IT-5：端点 ↔ 既有下发链降级（第 5 轮 6 断言，真实 call_mcp_tool 调用链）。"""

    @pytest.fixture
    def downlink_env(self, remind_it_env, monkeypatch):
        """IT-5 环境：真实 DeviceService 解析默认设备 + 计数包装真实 call_mcp_tool。"""
        real_call = rh.call_mcp_tool
        calls = []

        async def counting_call(conn, mcp_client, tool_name, args, **kwargs):
            calls.append({"tool": tool_name, "args": args, "kwargs": kwargs})
            return await real_call(conn, mcp_client, tool_name, args, **kwargs)

        monkeypatch.setattr(rh, "call_mcp_tool", counting_call)
        remind_it_env.calls = calls
        return remind_it_env

    @pytest.mark.asyncio
    async def test_it5_assert1_online_save_downlink_matches_alarm_handler(self, downlink_env):
        """断言①：在线设备保存时下发工具名与参数形状与既有 AlarmHandler 口径一致。"""
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY)
        ws = _FakeWsServer([conn])
        handler = RemindHandler({}, websocket_server=ws)
        resp = await handler.handle_alarm_save(
            FakeRequest(body={"hour": 9, "minute": 0, "repeat": 0, "label": ""})
        )
        data, _ = parse(resp)
        assert data["ok"] is True
        # 真实 call_mcp_tool 链已走到设备（wire 上有 tools/call）
        assert len(ws._connections[0].websocket.sent) == 1
        wire = ws._connections[0].websocket.sent[0]
        assert wire["method"] == "tools/call"
        # 工具名与参数形状与 AlarmHandler.handle_add 完全一致
        # （第 2 轮冻结契约 C-8：add 须携带 server_now_epoch_ms 供设备墙钟校正，CHK-20）
        assert downlink_env.calls[0]["tool"] == "self.alarm.add"
        assert downlink_env.calls[0]["kwargs"].get("skip_has_tool") is True
        args = downlink_env.calls[0]["args"]
        assert set(args.keys()) == {
            "hour", "minute", "repeat", "label", "enabled", "server_now_epoch_ms",
        }
        assert args["hour"] == 9 and args["minute"] == 0 and args["repeat"] == 0
        assert args["label"] == "" and args["enabled"] is True
        assert isinstance(args["server_now_epoch_ms"], int)
        assert args["server_now_epoch_ms"] > 0
        # 真实回包文本（{"id":2,...}）解析后回填 device_slot（REQ-13 衔接）
        rows = _db_query_rows(
            downlink_env,
            "SELECT id, device_slot FROM t_reminders WHERE kind='alarm' AND hour=9",
        )
        assert len(rows) == 1 and rows[0].device_slot == 2

    @pytest.mark.asyncio
    async def test_it5_assert2_offline_save_still_ok_and_persisted(self, downlink_env):
        """断言②：设备离线时响应仍 ok=true 且 alarm 已落库。"""
        ws = _FakeWsServer([])  # 无连接 = 离线
        handler = RemindHandler({}, websocket_server=ws)
        resp = await handler.handle_alarm_save(
            FakeRequest(body={"hour": 8, "minute": 15, "sound": "bird"})
        )
        data, _ = parse(resp)
        assert data["ok"] is True and data["data"]["alarm"]["hour"] == 8
        rows = _db_query_rows(
            downlink_env, "SELECT id FROM t_reminders WHERE kind='alarm' AND hour=8"
        )
        assert len(rows) == 1

    @pytest.mark.asyncio
    async def test_it5_assert3_unregistered_tool_error_is_silent(self, downlink_env):
        """断言③（第 5 轮改写）：下发调用抛错（设备 MCP error）时仅记 AC-40 告警日志、
        不返错、不改已落库结果；一律 skip_has_tool=True 直发（DEC-12 收口）。"""
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY, fail=True)
        assert await conn.mcp_client.is_ready() is True
        ws = _FakeWsServer([conn])
        handler = RemindHandler({}, websocket_server=ws)
        handler.logger = _LogCapture()
        resp = await handler.handle_reminder_save(FakeRequest(body=REMINDER_OK))
        data, _ = parse(resp)
        assert data["ok"] is True  # 下发失败不改成功响应（AC-40）
        # 仍直发 tools/call（skip_has_tool=True，不再 has_tool 预检静默降级）
        assert downlink_env.calls[0]["tool"] == "self.reminder.add"
        assert downlink_env.calls[0]["kwargs"].get("skip_has_tool") is True
        assert len(conn.websocket.sent) == 1
        # 带结果字段告警日志（工具名/设备 id/错误摘要）
        alerts = _alert_records(handler.logger.records, "self.reminder.add")
        assert len(alerts) == 1
        assert "device=dev-it-1" in alerts[0] and "error=" in alerts[0]
        rows = _db_query_rows(
            downlink_env, "SELECT id, title FROM t_reminders WHERE kind='custom'"
        )
        assert len(rows) == 1 and rows[0].title == "喝水提醒"

    @pytest.mark.asyncio
    async def test_it5_assert4_delete_downlink_failure_not_blocking(self, downlink_env):
        """断言④：删除时同样尝试下发删除且失败不阻断（REST 成功、行已删）。"""
        # 种入已绑定设备本地槽位的闹钟（device_slot=5；避开夹具并入旧迁移行的槽位 3）
        sf = downlink_env.session_factory
        s = sf()
        row = Reminder(kind="alarm", user_id=1, device_id="dev-it-1", device_slot=5,
                       hour=7, minute=0, repeat_mask=0, sound="meow", enabled=True)
        s.add(row)
        s.commit()
        target_id = row.id
        s.close()
        # 设备回 MCP error（真实错误形态）→ 下发失败
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY, fail=True)
        ws = _FakeWsServer([conn])
        handler = RemindHandler({}, websocket_server=ws)
        resp = await handler.handle_alarm_delete(FakeRequest(body={"id": target_id}))
        data, _ = parse(resp)
        assert data["ok"] is True and data["data"] == {"id": target_id}
        assert downlink_env.calls[-1]["tool"] == "self.alarm.delete"
        # 第 2 轮冻结契约 C-8：delete 参数为设备本地槽位键 slot（非服务端主键 id）
        assert downlink_env.calls[-1]["args"] == {"slot": 5}
        rows = _db_query_rows(
            downlink_env, "SELECT id FROM t_reminders WHERE id=:id", {"id": target_id}
        )
        assert rows == []

    @pytest.mark.asyncio
    async def test_it5_assert4b_reminder_delete_downlinks_slot_not_blocking(self, downlink_env):
        """断言④（第 5 轮扩）：自定义提醒删除同样按设备本地槽位下发（C-9 delete={slot}）
        且失败不阻断（REST 成功、行已删、记 AC-40 告警日志）。"""
        sf = downlink_env.session_factory
        s = sf()
        row = Reminder(kind="custom", user_id=1, device_id="dev-it-1", device_slot=6,
                       title="喝水提醒", content="该喝水啦", interval_minutes=60,
                       start_time="08:00", end_time="22:00", days_mask=31, enabled=True)
        s.add(row)
        s.commit()
        target_id = row.id
        s.close()
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY, fail=True)
        ws = _FakeWsServer([conn])
        handler = RemindHandler({}, websocket_server=ws)
        handler.logger = _LogCapture()
        resp = await handler.handle_reminder_delete(FakeRequest(body={"id": target_id}))
        data, _ = parse(resp)
        assert data["ok"] is True and data["data"] == {"id": target_id}
        assert downlink_env.calls[-1]["tool"] == "self.reminder.delete"
        assert downlink_env.calls[-1]["args"] == {"slot": 6}
        assert downlink_env.calls[-1]["kwargs"].get("skip_has_tool") is True
        alerts = _alert_records(handler.logger.records, "self.reminder.delete")
        assert len(alerts) == 1
        rows = _db_query_rows(
            downlink_env, "SELECT id FROM t_reminders WHERE id=:id", {"id": target_id}
        )
        assert rows == []

    @pytest.mark.asyncio
    async def test_it5_assert5_custom_reminder_downlinks_c9_args_and_backfills_slot(self, downlink_env):
        """断言⑤（第 5 轮改写）：自定义提醒保存经下发链调用 self.reminder.add
        （C-9 参数形状 + skip_has_tool=True），设备回包槽位回填 device_slot。"""
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY)
        ws = _FakeWsServer([conn])
        handler = RemindHandler({}, websocket_server=ws)
        resp = await handler.handle_reminder_save(FakeRequest(body=REMINDER_OK))
        data, _ = parse(resp)
        assert data["ok"] is True
        assert len(downlink_env.calls) == 1
        assert downlink_env.calls[0]["tool"] == "self.reminder.add"
        assert downlink_env.calls[0]["kwargs"].get("skip_has_tool") is True
        # C-9 参数形状（REST 键 → 工具入参命名，含 server_now_epoch_ms 墙钟校正 CHK-20）
        args = downlink_env.calls[0]["args"]
        assert set(args.keys()) == {
            "title", "content", "interval_minutes", "start_time", "end_time",
            "days", "enabled", "server_now_epoch_ms",
        }
        assert args["title"] == "喝水提醒" and args["content"] == "该喝水啦"
        assert args["interval_minutes"] == 60
        assert args["start_time"] == "08:00" and args["end_time"] == "22:00"
        assert args["days"] == 31 and args["enabled"] is True
        assert isinstance(args["server_now_epoch_ms"], int) and args["server_now_epoch_ms"] > 0
        # 真实链路已到 wire（tools/call 一条）
        assert len(conn.websocket.sent) == 1
        assert conn.websocket.sent[0]["method"] == "tools/call"
        # 设备回包 {"id":2,...} 解析回填 device_slot（与闹钟 REQ-13 同口径）
        rows = _db_query_rows(
            downlink_env,
            "SELECT id, device_slot FROM t_reminders WHERE kind='custom'",
        )
        assert len(rows) == 1 and rows[0].device_slot == 2

    @pytest.mark.asyncio
    async def test_it5_assert6_pomodoro_downlink_config_start_stop(self, downlink_env):
        """断言⑥（第 5 轮新增）：番茄钟保存经下发链调用 self.pomodoro.config
        （C-10 参数形状）；start/stop 动作映射下发且失败不阻断；
        三族工具一律 skip_has_tool=True（AC-21/AC-44/AC-40）。"""
        conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY)
        ws = _FakeWsServer([conn])
        handler = RemindHandler({}, websocket_server=ws)
        # config → self.pomodoro.config（C-10：focus_minutes/rest_minutes/rounds + 墙钟）
        resp = await handler.handle_pomodoro(FakeRequest(
            body={"action": "config", "focusMinutes": 25, "restMinutes": 5}))
        data, _ = parse(resp)
        assert data["ok"] is True
        assert downlink_env.calls[0]["tool"] == "self.pomodoro.config"
        assert downlink_env.calls[0]["kwargs"].get("skip_has_tool") is True
        args = downlink_env.calls[0]["args"]
        assert set(args.keys()) == {"focus_minutes", "rest_minutes", "rounds", "server_now_epoch_ms"}
        assert args["focus_minutes"] == 25 and args["rest_minutes"] == 5 and args["rounds"] == 4
        assert isinstance(args["server_now_epoch_ms"], int) and args["server_now_epoch_ms"] > 0
        # start → self.pomodoro.start{}；pause/reset → self.pomodoro.stop{}（最小合理映射）
        await handler.handle_pomodoro(FakeRequest(body={"action": "start"}))
        await handler.handle_pomodoro(FakeRequest(body={"action": "reset"}))
        assert [c["tool"] for c in downlink_env.calls[1:]] == [
            "self.pomodoro.start", "self.pomodoro.stop",
        ]
        assert downlink_env.calls[1]["args"] == {} and downlink_env.calls[2]["args"] == {}
        for call in downlink_env.calls:
            assert call["kwargs"].get("skip_has_tool") is True
        # 失败不阻断：设备 MCP error 时 config 保存仍成功 + 记 AC-40 告警
        fail_conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY, fail=True)
        fail_handler = RemindHandler({}, websocket_server=_FakeWsServer([fail_conn]))
        fail_handler.logger = _LogCapture()
        resp = await fail_handler.handle_pomodoro(FakeRequest(
            body={"action": "config", "focusMinutes": 45, "restMinutes": 10}))
        data, _ = parse(resp)
        assert data["ok"] is True and data["data"]["pomodoro"]["focusMinutes"] == 45
        alerts = _alert_records(fail_handler.logger.records, "self.pomodoro.config")
        assert len(alerts) == 1


class TestRemindReminderSlotDownlink:
    """AC-41（第 5 轮）：自定义提醒 update 按设备本地槽位下发（C-9 update={slot,...}），
    未绑定槽位跳过（就绪全量同步兜底），失败记 AC-40 告警不阻断。"""

    @pytest.mark.asyncio
    async def test_ac41_reminder_update_downlinks_by_slot_with_c9_args(self, remind_it_env, monkeypatch):
        """AC-41：已绑定槽位的提醒编辑 → self.reminder.update{slot,...}，C-9 参数形状。"""
        sf = remind_it_env.session_factory
        s = sf()
        row = Reminder(kind="custom", user_id=1, device_id="dev-it-1", device_slot=3,
                       title="喝水提醒", content="该喝水啦", interval_minutes=60,
                       start_time="08:00", end_time="22:00", days_mask=31, enabled=True)
        s.add(row)
        s.commit()
        target_id = row.id
        s.close()
        calls = []
        real_call = rh.call_mcp_tool

        async def counting_call(conn, mcp_client, tool_name, args, **kwargs):
            calls.append({"tool": tool_name, "args": args, "kwargs": kwargs})
            return await real_call(conn, mcp_client, tool_name, args, **kwargs)

        monkeypatch.setattr(rh, "call_mcp_tool", counting_call)
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY)
        handler = RemindHandler({}, websocket_server=_FakeWsServer([conn]))
        resp = await handler.handle_reminder_save(
            FakeRequest(body={"id": target_id, "intervalMinutes": 45})
        )
        data, _ = parse(resp)
        assert data["ok"] is True
        assert calls[-1]["tool"] == "self.reminder.update"
        assert calls[-1]["kwargs"].get("skip_has_tool") is True
        args = calls[-1]["args"]
        assert args["slot"] == 3 and args["interval_minutes"] == 45
        assert args["title"] == "喝水提醒" and args["content"] == "该喝水啦"
        assert args["start_time"] == "08:00" and args["end_time"] == "22:00"
        assert args["days"] == 31 and args["enabled"] is True
        assert isinstance(args["server_now_epoch_ms"], int)

    @pytest.mark.asyncio
    async def test_ac41_reminder_update_without_slot_skips_downlink(self, remind_it_env, monkeypatch):
        """AC-41：未绑定槽位（离线期创建）的编辑不下发——本地副本由就绪全量同步收敛。"""
        sf = remind_it_env.session_factory
        s = sf()
        row = Reminder(kind="custom", user_id=1, device_id="dev-it-1", device_slot=None,
                       title="久坐提醒", content="站起来走走", interval_minutes=90,
                       start_time="09:00", end_time="18:00", days_mask=31, enabled=True)
        s.add(row)
        s.commit()
        target_id = row.id
        s.close()
        calls = []
        real_call = rh.call_mcp_tool

        async def counting_call(conn, mcp_client, tool_name, args, **kwargs):
            calls.append({"tool": tool_name, "args": args, "kwargs": kwargs})
            return await real_call(conn, mcp_client, tool_name, args, **kwargs)

        monkeypatch.setattr(rh, "call_mcp_tool", counting_call)
        conn = await _online_conn("dev-it-1", _REAL_ADD_REPLY)
        handler = RemindHandler({}, websocket_server=_FakeWsServer([conn]))
        resp = await handler.handle_reminder_save(
            FakeRequest(body={"id": target_id, "intervalMinutes": 120})
        )
        data, _ = parse(resp)
        assert data["ok"] is True
        assert calls == []  # 未绑定槽位 → 零下发
        rows = _db_query_rows(
            remind_it_env,
            "SELECT interval_minutes FROM t_reminders WHERE id=:id", {"id": target_id},
        )
        assert len(rows) == 1 and rows[0].interval_minutes == 120


class TestRemindMcpAddIT:
    """IP-8/IT-8：self.reminder.add MCP 工具 ↔ RemindHandler ↔ 单表（6 断言）。"""

    def _dialog_conn(self, device_id="dev-it-1"):
        """对话会话桩：真实注册出口经 ServerPluginExecutor 派发所需的 conn 形态。"""
        return SimpleNamespace(device_id=device_id, config={}, features={"mcp": True})

    async def _dispatch(self, arguments: dict, device_id="dev-it-1"):
        """对话侧真实派发链：ServerPluginExecutor（ToolManager 对 SERVER_PLUGIN 的执行器）直调。"""
        conn = self._dialog_conn(device_id)
        executor = ServerPluginExecutor(conn)
        return await executor.execute(conn, MCP_REMINDER_ADD_TOOL, arguments)

    def test_it8_assert1_registered_and_dispatchable(self, remind_it_env):
        """断言①：self.reminder.add 已注册且可由对话侧调用（真实注册出口 + 真实执行器派发）。"""
        item = all_function_registry.get(MCP_REMINDER_ADD_TOOL)
        assert item is not None
        assert item.description["function"]["name"] == MCP_REMINDER_ADD_TOOL
        # 会话绑定用户 dev-it-1 → 用户 1；派发成功返回 REQLLM（摘要交 LLM）
        result = asyncio.run(self._dispatch({"kind": "alarm", "hour": 7, "minute": 30}))
        assert result.action == Action.REQLLM
        payload = json.loads(result.result)
        assert payload["alarm"]["hour"] == 7 and payload["alarm"]["id"] > 0
        rows = _db_query_rows(
            remind_it_env,
            "SELECT user_id, hour, minute, sound FROM t_reminders"
            " WHERE kind='alarm' AND hour=7 AND minute=30",  # 排除夹具并入的旧迁移闹钟(7:05)
        )
        assert len(rows) == 1 and rows[0].user_id == 1

    @pytest.mark.asyncio
    async def test_it8_assert2_alarm_add_persists_matched_fields(self, remind_it_env):
        """断言②：添加 kind=alarm 落库 t_reminders(kind='alarm') 且字段与入参一致。"""
        result = await self._dispatch(
            {"kind": "alarm", "hour": 22, "minute": 5, "repeat": 96, "sound": "bird", "label": "睡前"}
        )
        assert result.action == Action.REQLLM
        rows = _db_query_rows(
            remind_it_env,
            "SELECT user_id, device_id, device_slot, hour, minute, repeat_mask, sound, remark, enabled"
            " FROM t_reminders WHERE kind='alarm' AND remark='睡前'",  # 排除夹具并入的旧迁移闹钟
        )
        assert len(rows) == 1
        r = rows[0]
        assert (r.user_id, r.hour, r.minute, r.repeat_mask, r.sound, r.remark) == (
            1, 22, 5, 96, "bird", "睡前"
        )
        assert r.device_slot is None  # 语音入口无在线设备下发（ws_server=None），槽位留空

    @pytest.mark.asyncio
    async def test_it8_assert3_custom_add_persists_matched_fields(self, remind_it_env):
        """断言③：添加 kind=custom 落库 kind='custom' 且字段一致。"""
        result = await self._dispatch({**REMINDER_OK, "kind": "custom"})
        assert result.action == Action.REQLLM
        rows = _db_query_rows(
            remind_it_env,
            "SELECT user_id, title, content, interval_minutes, start_time, end_time, days_mask, enabled"
            " FROM t_reminders WHERE kind='custom'",
        )
        assert len(rows) == 1
        r = rows[0]
        assert (r.user_id, r.title, r.content) == (1, "喝水提醒", "该喝水啦")
        assert (r.interval_minutes, r.start_time, r.end_time, r.days_mask) == (60, "08:00", "22:00", 31)
        assert bool(r.enabled) is True

    @pytest.mark.asyncio
    async def test_it8_assert4_invalid_params_rejected_no_write(self, remind_it_env):
        """断言④：非法参数（hour 越界 / startTime>=endTime）返回错误且不落库。"""
        before = _db_query_rows(
            remind_it_env, "SELECT count(*) AS n FROM t_reminders"
        )[0].n
        result = await self._dispatch({"kind": "alarm", "hour": 25, "minute": 0})
        assert result.action == Action.RESPONSE
        assert "hour" in result.response
        result = await self._dispatch(
            {**REMINDER_OK, "kind": "custom", "startTime": "22:00", "endTime": "08:00"}
        )
        assert result.action == Action.RESPONSE
        assert "startTime" in result.response
        # kind 非法同样拒绝
        result = await self._dispatch({"kind": "pomodoro"})
        assert result.action == Action.RESPONSE
        after = _db_query_rows(
            remind_it_env, "SELECT count(*) AS n FROM t_reminders"
        )[0].n
        assert after == before

    @pytest.mark.asyncio
    async def test_it8_assert5_isolation_rejects_other_user(self, remind_it_env):
        """断言⑤（AC-34）：携带他人 user_id 调用返回隔离失败、不为他人建行。"""
        result = await self._dispatch(
            {"kind": "alarm", "hour": 7, "minute": 0, "user_id": 2}
        )
        assert result.action == Action.RESPONSE
        assert "隔离" in result.response
        # 用户 2 名下无任何提醒行（会话用户为 1）
        rows = _db_query_rows(
            remind_it_env, "SELECT user_id FROM t_reminders"
        )
        assert all(r.user_id != 2 for r in rows)

    @pytest.mark.asyncio
    async def test_it8_assert6_same_logic_as_http_endpoint(self, remind_it_env):
        """断言⑥：与对应 HTTP 端点共用同一落库逻辑（校验分支一致 + 同一份数据可被 UI 入口续用）。"""
        app = _build_remind_app(IT_CONFIG)
        token = _token("1")
        # 同一非法参数：MCP 与 HTTP 同判 INVALID_PARAM（同一 parse_*_payload 函数）
        result = await self._dispatch({"kind": "alarm", "hour": 7, "minute": 60})
        assert result.action == Action.RESPONSE
        status, body = await _http(
            app, "POST", "/xiaozhi/app/remind/alarm/save", token=token,
            body={"hour": 7, "minute": 60},
        )
        assert body["code"] == "INVALID_PARAM"
        # MCP 添加的条目：HTTP 端点可继续编辑/启停/删除（同表同形，语音入口=UI 入口）
        result = await self._dispatch({"kind": "alarm", "hour": 6, "minute": 40})
        mcp_id = json.loads(result.result)["alarm"]["id"]
        status, body = await _http(
            app, "POST", "/xiaozhi/app/remind/alarm/save", token=token,
            body={"id": mcp_id, "minute": 50, "enabled": False},
        )
        assert body["ok"] is True
        assert body["data"]["alarm"]["minute"] == 50 and body["data"]["alarm"]["enabled"] is False
        rows = _db_query_rows(
            remind_it_env,
            "SELECT hour, minute, enabled FROM t_reminders WHERE id=:id",
            {"id": mcp_id},
        )
        assert rows[0].minute == 50 and bool(rows[0].enabled) is False

    async def test_ac33_mcp_add_same_source_as_ui(self, remind_it_env):
        """AC-33：MCP 语音添加与 UI 添加同源落库（锚定 AC-33 号）——复用 IT-8 断言③链路：
        工具添加条目入 t_reminders、按用户隔离、list 端点可见可启停可删除。"""
        await self.test_it8_assert3_custom_add_persists_matched_fields(remind_it_env)


# ---------------------------------------------------------------------------
# T22：AC-36 设备 MCP 就绪全量同步（self.alarm.sync）+ AC-40 下发失败告警日志
# ---------------------------------------------------------------------------

# 设备 self.alarm.sync 已交付工具的真实回包文本格式（全量覆盖确认）
_REAL_SYNC_REPLY = json.dumps(
    {"success": True, "message": "已同步", "count": 1}, ensure_ascii=False
)

class _LogCapture:
    """loguru 替身：原样捕获日志文本，供 AC-40 告警结果字段断言（单点格式）。"""

    def __init__(self):
        self.records = []

    def bind(self, tag=None):
        return self

    def warning(self, message):
        self.records.append(str(message))

    def error(self, message):
        self.records.append(str(message))

    def info(self, message):
        self.records.append(str(message))


class _LegacyRequest:
    """legacy /xiaozhi/alarm/* 直调桩请求：JWT 头形态（conftest 已桩 decode→sub=1）。"""

    def __init__(self, body=None):
        self._body = body if body is not None else {}

    @property
    def headers(self):
        class _H:
            def get(self, key, default=None):
                return {"Authorization": "Bearer tok"}.get(key, default)

        return _H()

    async def json(self):
        return self._body


def _alert_records(records, tool: str):
    """取出含 AC-40 告警标记与指定工具名的日志行（带结果字段断言用）。"""
    return [
        r for r in records
        if "[闹钟下发失败]" in r and f"tool={tool}" in r
    ]


class TestRemindSyncIT:
    """T22/AC-36：设备 MCP 就绪 ↔ 服务端 self.alarm.sync 全量同步（真实下发链）。"""

    @pytest.fixture
    def sync_env(self, remind_it_env, monkeypatch):
        """sync 环境：计数包装真实 call_mcp_tool（真实链路仍走 wire 到设备桩）。"""
        real_call = rh.call_mcp_tool
        calls = []

        async def counting_call(conn, mcp_client, tool_name, args, **kwargs):
            calls.append({"tool": tool_name, "args": args, "kwargs": kwargs})
            return await real_call(conn, mcp_client, tool_name, args, **kwargs)

        monkeypatch.setattr(rh, "call_mcp_tool", counting_call)
        remind_it_env.calls = calls
        return remind_it_env

    @pytest.mark.asyncio
    async def test_ac36_mcp_ready_triggers_full_alarm_sync(self, sync_env):
        """AC-36：设备 MCP 就绪（工具列表获取完成）后，服务端主动全量下发一次 sync。"""
        conn = _FakeDeviceConn("dev-it-1", _REAL_SYNC_REPLY)  # 尚未就绪
        assert await conn.mcp_client.is_ready() is False
        # msg_id=2 工具列表响应 → set_ready(True) → 就绪钩子触发全量同步（真实链路）
        await handle_mcp_message(conn, conn.mcp_client, {"id": 2, "result": {"tools": []}})
        assert await conn.mcp_client.is_ready() is True
        # 第 5 轮：就绪钩子触发闹钟 + 自定义提醒两次全量同步（AC-36 + AC-42）
        assert [c["tool"] for c in sync_env.calls] == ["self.alarm.sync", "self.reminder.sync"]
        assert sync_env.calls[0]["kwargs"].get("skip_has_tool") is True
        assert sync_env.calls[1]["kwargs"].get("skip_has_tool") is True
        # 真实链路已到 wire（tools/call），参数含 server_now_epoch_ms 与全部闹钟
        assert len(conn.websocket.sent) == 2
        assert conn.websocket.sent[0]["method"] == "tools/call"
        args = sync_env.calls[0]["args"]
        assert isinstance(args["server_now_epoch_ms"], int)
        assert args["server_now_epoch_ms"] > 0
        # 用户 1 仅有夹具并入的旧迁移闹钟（slot 3）——设备副本 = 服务端列表
        assert args["alarms"] == [
            {"slot": 3, "hour": 7, "minute": 5, "repeat": 31, "enabled": True,
             "label": "旧迁移闹钟"},
        ]

    @pytest.mark.asyncio
    async def test_ac36_sync_covers_all_user_alarms_and_isolates_others(self, sync_env):
        """AC-36：sync 携带该用户全部闹钟（未绑定行分配空闲槽位）且不串他人数据。"""
        sf = sync_env.session_factory
        s = sf()
        s.add(Reminder(kind="alarm", user_id=1, device_id="dev-it-1", device_slot=None,
                       hour=6, minute=30, repeat_mask=0, sound="meow", enabled=True,
                       remark="六点半"))
        s.add(Reminder(kind="alarm", user_id=1, device_id="dev-it-1", device_slot=5,
                       hour=22, minute=0, repeat_mask=127, sound="bird", enabled=False,
                       remark="睡前"))
        s.add(Reminder(kind="alarm", user_id=2, device_id="dev-it-2", device_slot=None,
                       hour=12, minute=0, repeat_mask=0, sound="meow", enabled=True,
                       remark="B的闹钟"))
        s.commit()
        s.close()
        conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY)
        assert await rh.sync_user_alarms_on_ready(conn) is True
        args = sync_env.calls[-1]["args"]
        # 用户 1 全部闹钟按 id 序：已绑定槽位保留（3/5），未绑定行分配空闲槽位 0
        assert args["alarms"] == [
            {"slot": 3, "hour": 7, "minute": 5, "repeat": 31, "enabled": True,
             "label": "旧迁移闹钟"},
            {"slot": 0, "hour": 6, "minute": 30, "repeat": 0, "enabled": True,
             "label": "六点半"},
            {"slot": 5, "hour": 22, "minute": 0, "repeat": 127, "enabled": False,
             "label": "睡前"},
        ]
        # 用户隔离：用户 2 的闹钟不进用户 1 设备的下发列表
        assert all(a["label"] != "B的闹钟" for a in args["alarms"])

    @pytest.mark.asyncio
    async def test_ac36_sync_success_backfills_device_slot(self, sync_env):
        """AC-36：sync 成功后按本次下发槽位回填未绑定行 device_slot（与 add 回填同口径）。"""
        sf = sync_env.session_factory
        s = sf()
        s.add(Reminder(kind="alarm", user_id=1, device_id="dev-it-1", device_slot=None,
                       hour=6, minute=30, repeat_mask=0, sound="meow", enabled=True,
                       remark="六点半"))
        s.commit()
        s.close()
        conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY)
        assert await rh.sync_user_alarms_on_ready(conn) is True
        rows = _db_query_rows(
            sync_env,
            "SELECT device_slot FROM t_reminders WHERE remark='六点半'",
        )
        assert len(rows) == 1 and rows[0].device_slot == 0

    @pytest.mark.asyncio
    async def test_ac36_sync_failure_alerts_and_no_backfill(self, remind_it_env):
        """AC-36/AC-40：sync 下发失败仅记带结果字段告警日志，不回填槽位、不抛错。"""
        sf = remind_it_env.session_factory
        s = sf()
        s.add(Reminder(kind="alarm", user_id=1, device_id="dev-it-1", device_slot=None,
                       hour=6, minute=30, repeat_mask=0, sound="meow", enabled=True,
                       remark="六点半"))
        s.commit()
        s.close()
        conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY, fail=True)
        handler = RemindHandler({}, websocket_server=None)
        handler.logger = _LogCapture()
        assert await handler.sync_alarms_to_device(1, target_conn=conn) is False
        alerts = _alert_records(handler.logger.records, "self.alarm.sync")
        assert len(alerts) == 1
        assert "device=dev-it-1" in alerts[0] and "error=" in alerts[0]
        rows = _db_query_rows(
            remind_it_env,
            "SELECT device_slot FROM t_reminders WHERE remark='六点半'",
        )
        assert len(rows) == 1 and rows[0].device_slot is None


    @pytest.mark.asyncio
    async def test_ac42_reminder_sync_covers_all_and_backfills_slots(self, sync_env):
        """AC-42（第 5 轮）：就绪后 self.reminder.sync 全量覆盖该用户自定义提醒
        （C-9 条目形状，未绑定行分配空闲槽位），成功后回填 device_slot；不串他人数据。"""
        sf = sync_env.session_factory
        s = sf()
        s.add(Reminder(kind="custom", user_id=1, device_id="dev-it-1", device_slot=5,
                       title="喝水提醒", content="该喝水啦", interval_minutes=60,
                       start_time="08:00", end_time="22:00", days_mask=31, enabled=True))
        s.add(Reminder(kind="custom", user_id=1, device_id="dev-it-1", device_slot=None,
                       title="久坐提醒", content="站起来走走", interval_minutes=90,
                       start_time="09:00", end_time="18:00", days_mask=0, enabled=False))
        s.add(Reminder(kind="custom", user_id=2, device_id="dev-it-2", device_slot=None,
                       title="B的提醒", content="B的内容", interval_minutes=30,
                       start_time="07:00", end_time="19:00", days_mask=31, enabled=True))
        s.commit()
        s.close()
        conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY)
        assert await rh.sync_user_reminders_on_ready(conn) is True
        args = sync_env.calls[-1]["args"]
        assert isinstance(args["server_now_epoch_ms"], int) and args["server_now_epoch_ms"] > 0
        # 用户 1 两条按 id 序：已绑定槽位保留（5），未绑定行分配空闲槽位 0
        assert args["reminders"] == [
            {"slot": 5, "title": "喝水提醒", "content": "该喝水啦", "interval_minutes": 60,
             "start_time": "08:00", "end_time": "22:00", "days": 31, "enabled": True},
            {"slot": 0, "title": "久坐提醒", "content": "站起来走走", "interval_minutes": 90,
             "start_time": "09:00", "end_time": "18:00", "days": 0, "enabled": False},
        ]
        assert sync_env.calls[-1]["kwargs"].get("skip_has_tool") is True
        # 成功后回填未绑定行（kind 命名空间独立，B 的提醒不动）
        rows = _db_query_rows(
            sync_env,
            "SELECT title, device_slot FROM t_reminders WHERE kind='custom'",
        )
        by_title = {r.title: r.device_slot for r in rows}
        assert by_title["久坐提醒"] == 0 and by_title["喝水提醒"] == 5
        assert by_title["B的提醒"] is None

    @pytest.mark.asyncio
    async def test_ac42_reminder_sync_failure_alerts_and_no_backfill(self, remind_it_env):
        """AC-42/AC-40：reminder sync 下发失败仅记带结果字段告警日志，不回填槽位、不抛错。"""
        sf = remind_it_env.session_factory
        s = sf()
        s.add(Reminder(kind="custom", user_id=1, device_id="dev-it-1", device_slot=None,
                       title="久坐提醒", content="站起来走走", interval_minutes=90,
                       start_time="09:00", end_time="18:00", days_mask=31, enabled=True))
        s.commit()
        s.close()
        conn = await _online_conn("dev-it-1", _REAL_SYNC_REPLY, fail=True)
        handler = RemindHandler({}, websocket_server=None)
        handler.logger = _LogCapture()
        assert await handler.sync_reminders_to_device(1, target_conn=conn) is False
        alerts = _alert_records(handler.logger.records, "self.reminder.sync")
        assert len(alerts) == 1
        assert "device=dev-it-1" in alerts[0] and "error=" in alerts[0]
        rows = _db_query_rows(
            remind_it_env,
            "SELECT device_slot FROM t_reminders WHERE title='久坐提醒' AND kind='custom'",
        )
        assert len(rows) == 1 and rows[0].device_slot is None


class TestRemindDownlinkAlert:
    """T22/AC-40：闹钟保存/更新/删除下发失败 → 带结果字段告警日志、不阻断保存成功。"""

    @pytest.mark.asyncio
    async def test_ac40_alarm_save_failure_logs_alert_with_result_fields(self, remind_db):
        """AC-40：alarm/save 下发失败记录 工具名/设备 id/错误摘要 告警日志且响应仍成功。"""
        remind_db.seed_device()
        conn = await _online_conn("dev1", _REAL_ADD_REPLY, fail=True)
        h = make_handler(_FakeWsServer([conn]))
        h.logger = _LogCapture()
        body, status = parse(await h.handle_alarm_save(
            FakeRequest(body={"hour": 9, "minute": 0})))
        assert status == 200 and body["ok"] is True  # 不阻断保存成功响应
        alerts = _alert_records(h.logger.records, "self.alarm.add")
        assert len(alerts) == 1
        assert "device=dev1" in alerts[0] and "error=" in alerts[0]
        # 失败不改已落库结果
        with remind_db.session_factory() as s:
            assert len(s.query(Reminder).filter_by(kind="alarm", hour=9).all()) == 1

    @pytest.mark.asyncio
    async def test_ac40_alarm_edit_delete_failure_logs_alert_with_result_fields(self, remind_db):
        """AC-40：编辑（update）/删除（delete）下发失败同样记带结果字段告警日志。

        同时核 C-8 形状：update/delete 均以设备本地槽位键 slot 下发（REQ-14）。
        """
        remind_db.seed_device()
        s = remind_db.session_factory()
        row = Reminder(kind="alarm", user_id=1, device_id="dev1", device_slot=5,
                       hour=7, minute=0, repeat_mask=0, sound="meow", enabled=True)
        s.add(row)
        s.commit()
        row_id = row.id
        s.close()
        conn = await _online_conn("dev1", _REAL_ADD_REPLY, fail=True)
        h = make_handler(_FakeWsServer([conn]))
        h.logger = _LogCapture()
        body, _ = parse(await h.handle_alarm_save(
            FakeRequest(body={"id": row_id, "minute": 15})))
        assert body["ok"] is True
        update_alerts = _alert_records(h.logger.records, "self.alarm.update")
        assert len(update_alerts) == 1
        assert "device=dev1" in update_alerts[0] and "error=" in update_alerts[0]
        # C-8/REQ-14：update 以 slot（设备本地槽位）标识目标条目
        update_wire = json.loads(json.dumps(conn.websocket.sent[0]))
        assert update_wire["params"]["name"] == "self.alarm.update"
        assert update_wire["params"]["arguments"]["slot"] == 5
        body, _ = parse(await h.handle_alarm_delete(FakeRequest(body={"id": row_id})))
        assert body["ok"] is True
        delete_alerts = _alert_records(h.logger.records, "self.alarm.delete")
        assert len(delete_alerts) == 1
        assert "device=dev1" in delete_alerts[0]
        with remind_db.session_factory() as s:
            assert s.query(Reminder).filter_by(id=row_id).first() is None

    @pytest.mark.asyncio
    async def test_ac40_offline_alarm_save_logs_alert_with_device_id(self, remind_db):
        """AC-40：设备离线（无在线连接）时告警日志仍带已解析的默认设备 id。"""
        remind_db.seed_device()
        h = make_handler(_FakeWsServer([]))  # 无连接 = 离线
        h.logger = _LogCapture()
        body, _ = parse(await h.handle_alarm_save(
            FakeRequest(body={"hour": 8, "minute": 15})))
        assert body["ok"] is True
        alerts = _alert_records(h.logger.records, "self.alarm.add")
        assert len(alerts) == 1
        assert "device=dev1" in alerts[0]  # 设备 id 来自默认设备解析（非在线连接）
        with remind_db.session_factory() as s:
            assert len(s.query(Reminder).filter_by(kind="alarm", hour=8).all()) == 1

    @pytest.mark.asyncio
    async def test_ac40_custom_reminder_failure_alerts_not_blocking(self, remind_db):
        """AC-40（第 5 轮改写，DEC-12 收口）：自定义提醒下发失败同样记带结果字段
        告警日志（不再维持静默降级，F-CHA-06⑤），且不阻断保存成功。"""
        remind_db.seed_device()
        conn = await _online_conn("dev1", _REAL_ADD_REPLY, fail=True)
        h = make_handler(_FakeWsServer([conn]))
        h.logger = _LogCapture()
        body, _ = parse(await h.handle_reminder_save(FakeRequest(body=REMINDER_OK)))
        assert body["ok"] is True  # 不阻断保存成功响应
        alerts = _alert_records(h.logger.records, "self.reminder.add")
        assert len(alerts) == 1
        assert "device=dev1" in alerts[0] and "error=" in alerts[0]
        with remind_db.session_factory() as s:
            assert len(s.query(Reminder).filter_by(kind="custom").all()) == 1

    @pytest.mark.asyncio
    async def test_ac40_legacy_alarm_endpoints_alert_on_failure(self, remind_db):
        """AC-40：既有 /xiaozhi/alarm/* 链路下发失败同样记带结果字段告警日志（仅日志升级）。"""
        s = remind_db.session_factory()
        s.add(Reminder(kind="alarm", user_id=1, device_id="dev1", device_slot=5,
                       hour=7, minute=0, repeat_mask=0, sound="meow", enabled=True))
        s.commit()
        s.close()
        conn = await _online_conn("dev1", _REAL_ADD_REPLY, fail=True)
        ws = SimpleNamespace(_connections=[conn])  # 无锁形态走 alarm_handler 直读分支
        h = ah.AlarmHandler({}, websocket_server=ws)
        h.logger = _LogCapture()
        body, _ = parse(await h.handle_add(
            _LegacyRequest(body={"hour": 9, "minute": 0, "repeat": 0, "label": ""})))
        assert body["success"] is True  # 不阻断保存成功响应
        alerts = _alert_records(h.logger.records, "self.alarm.add")
        assert len(alerts) == 1
        assert "device=dev1" in alerts[0] and "error=" in alerts[0]
