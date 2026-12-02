# -*- coding: utf-8 -*-
"""闹钟接口单元测试（AC-5 / AC-6 / AC-7 / AC-8）。

覆盖：
- AC-5: REST /xiaozhi/alarm/add 落库 + 经 MCP 下发 self.alarm.add
- AC-6: Alarm 模型落库字段正确、迁移幂等（建表在 conftest）
- AC-7: 设备上行 notifications/alarm-changed 的 add/update/delete/缺参跳过
- AC-8: 无 JWT=401、非法 JSON=400、字段越界=INVALID_PARAM、设备离线仍 success
"""
import json

import pytest

import core.api.alarm_handler as _ah
from core.api.alarm_handler import AlarmHandler, MCP_ALARM_ADD
from core.providers.tools.device_mcp import mcp_handler as mcp_handler_mod


# ---------------------------------------------------------------------------
# 工具：构造假 aiohttp Request
# ---------------------------------------------------------------------------
class FakeRequest:
    # 用哨兵区分"未提供 body"（合法空对象）与"显式 None"（模拟坏 JSON）
    _MISSING = object()

    def __init__(self, token="tok", body=_MISSING):
        self._token = token
        self._body = body

    @property
    def headers(self):
        token = self._token
        class H:
            def get(self, key, default=None):
                if key == "Authorization":
                    return "Bearer " + token if token else ""
                return default
        return H()

    async def json(self):
        if self._body is FakeRequest._MISSING:
            return {}
        if self._body is None:
            raise ValueError("bad json")
        return self._body


def make_handler(ws_server=None, config=None):
    cfg = config if config is not None else {"server": {}}
    return AlarmHandler(cfg, websocket_server=ws_server)


def parse_resp(resp):
    return json.loads(resp.text), resp.status


# ===========================================================================
# AC-8: 鉴权与参数校验
# ===========================================================================
@pytest.mark.asyncio
async def test_add_no_token_returns_401():
    h = make_handler()
    resp = await h.handle_add(FakeRequest(token=""))
    data, status = parse_resp(resp)
    assert status == 401
    assert data["code"] == "UNAUTHORIZED"
    assert data["success"] is False


@pytest.mark.asyncio
async def test_add_bad_json_returns_400():
    h = make_handler()
    req = FakeRequest(token="tok", body=None)  # json() raises
    resp = await h.handle_add(req)
    data, status = parse_resp(resp)
    assert status == 400
    assert data["code"] == "BAD_REQUEST"


@pytest.mark.asyncio
async def test_add_missing_hour_minute_invalid_param():
    h = make_handler()
    resp = await h.handle_add(FakeRequest(body={"label": "x"}))
    data, _ = parse_resp(resp)
    assert data["code"] == "INVALID_PARAM"


@pytest.mark.asyncio
async def test_add_hour_out_of_range_invalid_param():
    h = make_handler()
    resp = await h.handle_add(FakeRequest(body={"hour": 25, "minute": 0}))
    data, status = parse_resp(resp)
    assert data["code"] == "INVALID_PARAM"
    assert status == 400


# ===========================================================================
# AC-5 / AC-6: 创建 + 下发 + 落库
# ===========================================================================
@pytest.mark.asyncio
async def test_add_success_and_sync(monkeypatch, session_factory):
    calls = []

    async def fake_call_mcp_tool(conn, mcp_client, tool_name, args, skip_has_tool=False):
        calls.append((tool_name, args))
        return None

    # handler 内部调用的是自身模块导入的 call_mcp_tool，必须 patch 该命名空间
    monkeypatch.setattr(_ah, "call_mcp_tool", fake_call_mcp_tool)

    # 默认设备在线：ws_server 带 _connections=[conn(device_id=dev1)]，
    # 且 conn 带可用的 mcp_client（is_ready=True）才会真正下发。
    class FakeMcpClient:
        async def is_ready(self):
            return True

    class FakeConn:
        device_id = "dev1"
        mcp_client = FakeMcpClient()

    class FakeWs:
        _connections = [FakeConn()]

    h = make_handler(ws_server=FakeWs())

    resp = await h.handle_add(
        FakeRequest(body={"hour": 7, "minute": 30, "repeat": 127, "label": "起床"})
    )
    data, _ = parse_resp(resp)
    assert data["success"] is True
    assert "alarm_id" in data

    # 验证 MCP 下发被调用（AC-5 下发链路）
    assert len(calls) == 1
    assert calls[0][0] == MCP_ALARM_ADD
    assert calls[0][1]["hour"] == 7 and calls[0][1]["minute"] == 30

    # 验证落库（AC-6）
    from core.user.models import Alarm
    s = session_factory()
    rows = s.query(Alarm).filter_by(user_id=1, device_id="dev1").all()
    assert len(rows) == 1
    assert rows[0].hour == 7 and rows[0].minute == 30 and rows[0].repeat_mask == 127
    assert rows[0].remark == "起床"
    s.close()


@pytest.mark.asyncio
async def test_add_device_offline_still_success(monkeypatch, session_factory):
    """AC-8: 设备离线(ws_server=None)时，闹钟已落库，REST 仍 success。"""
    sync_calls = []

    async def fake_call_mcp_tool(conn, mcp_client, tool_name, args, skip_has_tool=False):
        sync_calls.append(tool_name)

    monkeypatch.setattr(mcp_handler_mod, "call_mcp_tool", fake_call_mcp_tool)

    h = make_handler(ws_server=None)  # _find_connection 返回 NO_WS_SERVER
    resp = await h.handle_add(FakeRequest(body={"hour": 8, "minute": 0}))
    data, _ = parse_resp(resp)
    assert data["success"] is True  # 落库成功，不因同步失败而失败
    assert len(sync_calls) == 0     # 设备离线未下发

    from core.user.models import Alarm
    s = session_factory()
    rows = s.query(Alarm).filter_by(user_id=1, device_id="dev1").all()
    assert len(rows) == 1 and rows[0].hour == 8
    s.close()


# ===========================================================================
# AC-6: 列表
# ===========================================================================
@pytest.mark.asyncio
async def test_list_returns_db_alarms(session_factory):
    h = make_handler()
    # 自包含：先插入 hour=7 / hour=8 两条闹钟再列表（避免依赖其他用例累积数据）
    await h.handle_add(FakeRequest(body={"hour": 7, "minute": 30}))
    await h.handle_add(FakeRequest(body={"hour": 8, "minute": 0}))
    resp = await h.handle_list(FakeRequest())
    data, _ = parse_resp(resp)
    assert data["success"] is True
    assert "alarms" in data
    hours = {a["hour"] for a in data["alarms"]}
    assert 7 in hours and 8 in hours


# ===========================================================================
# AC-7: 设备上行 notifications/alarm-changed
# ===========================================================================
class FakeConn:
    def __init__(self, device_id):
        self.device_id = device_id


@pytest.mark.asyncio
async def test_upstream_add_upsert(session_factory):
    from core.user.models import Device, Alarm

    # 准备 Device 记录（上行处理需 device -> user_id）
    s = session_factory()
    if s.query(Device).filter_by(device_id="dev1").first() is None:
        s.add(Device(device_id="dev1", user_id=1, device_name="测试设备"))
        s.commit()
    s.close()

    payload = {
        "method": "notifications/alarm-changed",
        "params": {
            "operation": "add",
            "alarm": {"id": 3, "hour": 22, "minute": 0, "repeat": 0,
                      "enabled": True, "label": "睡前"},
        },
    }
    await mcp_handler_mod._handle_alarm_changed_notification(FakeConn("dev1"), payload)

    s = session_factory()
    rows = s.query(Alarm).filter_by(device_id="dev1", device_alarm_id=3).all()
    assert len(rows) == 1
    assert rows[0].user_id == 1 and rows[0].hour == 22 and rows[0].remark == "睡前"
    s.close()


@pytest.mark.asyncio
async def test_upstream_update_then_delete(session_factory):
    from core.user.models import Device, Alarm

    # 准备 Device 记录（上行处理需 device -> user_id）；自包含，不依赖其他用例
    s = session_factory()
    if s.query(Device).filter_by(device_id="dev1").first() is None:
        s.add(Device(device_id="dev1", user_id=1, device_name="测试设备"))
        s.commit()
    s.close()

    base = {
        "id": 4, "hour": 6, "minute": 0, "repeat": 127,
        "enabled": True, "label": "晨练",
    }
    await mcp_handler_mod._handle_alarm_changed_notification(
        FakeConn("dev1"),
        {"method": "notifications/alarm-changed",
         "params": {"operation": "add", "alarm": base}},
    )
    # update: 改分钟与标签
    await mcp_handler_mod._handle_alarm_changed_notification(
        FakeConn("dev1"),
        {"method": "notifications/alarm-changed",
         "params": {"operation": "update",
                    "alarm": {**base, "minute": 30, "label": "晨练改"}}},
    )
    s = session_factory()
    rows = s.query(Alarm).filter_by(device_id="dev1", device_alarm_id=4).all()
    assert len(rows) == 1
    assert rows[0].minute == 30 and rows[0].remark == "晨练改"  # upsert 而非新增
    s.close()

    # delete
    await mcp_handler_mod._handle_alarm_changed_notification(
        FakeConn("dev1"),
        {"method": "notifications/alarm-changed",
         "params": {"operation": "delete", "alarm": {"id": 4}}},
    )
    s = session_factory()
    rows = s.query(Alarm).filter_by(device_id="dev1", device_alarm_id=4).all()
    assert len(rows) == 0
    s.close()


@pytest.mark.asyncio
async def test_upstream_skip_missing_device_id_or_alarm_id(session_factory):
    from core.user.models import Alarm

    before = session_factory().query(Alarm).count()

    # 缺 device_id：conn.device_id 为 None
    await mcp_handler_mod._handle_alarm_changed_notification(
        FakeConn(None),
        {"method": "notifications/alarm-changed",
         "params": {"operation": "add", "alarm": {"id": 9, "hour": 1}}},
    )
    # 缺 alarm.id
    await mcp_handler_mod._handle_alarm_changed_notification(
        FakeConn("dev1"),
        {"method": "notifications/alarm-changed",
         "params": {"operation": "add", "alarm": {"hour": 1}}},
    )

    after = session_factory().query(Alarm).count()
    assert after == before  # 均未写入


# ===========================================================================
# AC-13 (REQ-13): REST 添加闹钟不得与设备上行通知双写
# ===========================================================================
def _online_ws(device_id="dev1"):
    """构造"默认设备在线"的 ws_server 与连接（conn 带可用 mcp_client）。"""
    class FakeMcpClient:
        async def is_ready(self):
            return True

    class _Conn:
        def __init__(self, device_id):
            self.device_id = device_id
            self.mcp_client = FakeMcpClient()

    conn = _Conn(device_id)

    class FakeWs:
        _connections = [conn]

    return FakeWs(), conn


def _ensure_device(session_factory, device_id="dev1"):
    from core.user.models import Device

    s = session_factory()
    if s.query(Device).filter_by(device_id=device_id).first() is None:
        s.add(Device(device_id=device_id, user_id=1, device_name="测试设备"))
        s.commit()
    s.close()


@pytest.mark.asyncio
async def test_rest_add_with_device_notification_no_duplicate(monkeypatch, session_factory):
    """真实时序：下发后设备先上行 add 通知（id=2），再返回 result，库里须只有 1 条。"""
    from core.user.models import Alarm

    _ensure_device(session_factory)
    ws, conn = _online_ws()
    sent = []

    async def fake_call_mcp_tool(c, mcp_client, tool_name, args, skip_has_tool=False):
        sent.append((tool_name, args))
        # 设备真实行为：先上行 notifications/alarm-changed，再回 JSON-RPC result
        await mcp_handler_mod._handle_alarm_changed_notification(
            conn,
            {
                "method": "notifications/alarm-changed",
                "params": {
                    "operation": "add",
                    "alarm": {
                        "id": 2,
                        "hour": args["hour"],
                        "minute": args["minute"],
                        "repeat": args["repeat"],
                        "enabled": args["enabled"],
                        "label": args["label"],
                    },
                },
            },
        )
        return json.dumps({"id": 2, "message": "闹钟已添加", "alarm": "09:00 单次"})

    monkeypatch.setattr(_ah, "call_mcp_tool", fake_call_mcp_tool)

    h = make_handler(ws_server=ws)
    data, _ = parse_resp(
        await h.handle_add(FakeRequest(body={"hour": 9, "minute": 0, "repeat": 0, "label": ""}))
    )
    assert data["success"] is True

    s = session_factory()
    rows = s.query(Alarm).filter_by(user_id=1, device_id="dev1").all()
    assert len(rows) == 1, (
        "预期 1 条记录，实际 %d 条: %s"
        % (len(rows), [(r.id, r.device_alarm_id, r.hour, r.minute) for r in rows])
    )
    assert rows[0].device_alarm_id == 2
    assert rows[0].hour == 9 and rows[0].minute == 0
    s.close()

    # 列表接口同样只返回一条
    list_data, _ = parse_resp(await h.handle_list(FakeRequest()))
    assert len(list_data["alarms"]) == 1


@pytest.mark.asyncio
async def test_rest_add_two_distinct_alarms_keeps_two(monkeypatch, session_factory):
    """连续添加两个不同闹钟：各绑定各自的设备 id，共 2 条（不得重复、不得互相吞并）。"""
    from core.user.models import Alarm

    _ensure_device(session_factory)
    ws, conn = _online_ws()
    next_local_id = {"v": 2}

    async def fake_call_mcp_tool(c, mcp_client, tool_name, args, skip_has_tool=False):
        local_id = next_local_id["v"]
        next_local_id["v"] += 1
        await mcp_handler_mod._handle_alarm_changed_notification(
            conn,
            {
                "method": "notifications/alarm-changed",
                "params": {
                    "operation": "add",
                    "alarm": {
                        "id": local_id,
                        "hour": args["hour"],
                        "minute": args["minute"],
                        "repeat": args["repeat"],
                        "enabled": args["enabled"],
                        "label": args["label"],
                    },
                },
            },
        )
        return json.dumps({"id": local_id, "message": "闹钟已添加"})

    monkeypatch.setattr(_ah, "call_mcp_tool", fake_call_mcp_tool)

    h = make_handler(ws_server=ws)
    await h.handle_add(FakeRequest(body={"hour": 9, "minute": 0, "repeat": 0}))
    await h.handle_add(FakeRequest(body={"hour": 10, "minute": 30, "repeat": 127}))

    s = session_factory()
    rows = s.query(Alarm).filter_by(user_id=1, device_id="dev1").all()
    assert len(rows) == 2
    assert {r.device_alarm_id for r in rows} == {2, 3}
    s.close()


# ===========================================================================
# AC-14 (REQ-14): 下发 update/delete 的 id 须为 device_alarm_id
# ===========================================================================
@pytest.mark.asyncio
async def test_update_delete_send_device_alarm_id(monkeypatch, session_factory):
    from core.user.models import Alarm

    _ensure_device(session_factory)
    # 设备上行创建 device_alarm_id=5 的闹钟
    await mcp_handler_mod._handle_alarm_changed_notification(
        _online_ws()[1],
        {
            "method": "notifications/alarm-changed",
            "params": {
                "operation": "add",
                "alarm": {"id": 5, "hour": 6, "minute": 0, "repeat": 127,
                          "enabled": True, "label": "晨练"},
            },
        },
    )
    s = session_factory()
    server_id = s.query(Alarm).filter_by(device_alarm_id=5).first().id
    s.close()
    assert server_id != 5  # 自增主键与设备本地索引不同，旧实现会误传它

    ws, _conn = _online_ws()
    sent = []

    async def fake_call_mcp_tool(c, mcp_client, tool_name, args, skip_has_tool=False):
        sent.append((tool_name, args))
        return json.dumps({"success": True, "id": args.get("id")})

    monkeypatch.setattr(_ah, "call_mcp_tool", fake_call_mcp_tool)

    h = make_handler(ws_server=ws)
    await h.handle_update(FakeRequest(body={"id": server_id, "minute": 15}))
    assert sent[-1][0] == "self.alarm.update"
    # C-8（API-CHA-04 冻结）：update/delete 以设备本地槽位键 slot 下发（REQ-14
    # 语义不变——必须是设备本地索引 0-9，不能用服务端自增 id）
    assert sent[-1][1]["slot"] == 5

    await h.handle_delete(FakeRequest(body={"id": server_id}))
    assert sent[-1][0] == "self.alarm.delete"
    assert sent[-1][1]["slot"] == 5


@pytest.mark.asyncio
async def test_update_unbound_alarm_skips_device_sync(monkeypatch, session_factory):
    """未绑定 device_alarm_id（设备侧无此闹钟）时不得下发 update，避免改错闹钟。"""
    from core.user.models import Alarm

    sent = []

    async def fake_call_mcp_tool(c, mcp_client, tool_name, args, skip_has_tool=False):
        sent.append((tool_name, args))
        return json.dumps({"success": True})

    monkeypatch.setattr(_ah, "call_mcp_tool", fake_call_mcp_tool)

    # 离线添加：落库但 device_alarm_id 为 NULL
    offline = make_handler(ws_server=None)
    data, _ = parse_resp(
        await offline.handle_add(FakeRequest(body={"hour": 6, "minute": 0}))
    )
    assert data["success"] is True

    s = session_factory()
    row = s.query(Alarm).filter_by(device_id="dev1").first()
    assert row.device_alarm_id is None
    unbound_id = row.id
    s.close()

    ws, _conn = _online_ws()
    h = make_handler(ws_server=ws)
    await h.handle_update(FakeRequest(body={"id": unbound_id, "minute": 30}))
    assert sent == [], f"未绑定闹钟不应下发设备同步，实际: {sent}"
