# -*- coding: utf-8 -*-
"""AC-13 / AC-14 跨账号重绑（20261108_device-rebind，IT-4 服务端侧）。

真调 DeviceService.bind_device + DeviceHandler._unified 映射（经 aiohttp TestClient
走真实 HTTP 链路），连临时 SQLite 真库；不 mock 业务本体、不桩中间链路。
锁定口径：跨账号占用失败体带 code='DEVICE_BOUND_BY_OTHER'；同账号占用维持拒绝且
不带该 code；force:true 抢绑同事务删旧绑+建新绑，原账号默认顺延；空字段校验优先。
"""
import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

import core.user.device as device_mod
from core.user.device_handler import DeviceHandler

USER_A = 1
USER_B = 2
HEADERS = {"Authorization": "Bearer test-token"}  # 形态占位；鉴权由实例桩替换，不在本测范围


@pytest.fixture
def rebind_env(session_factory, monkeypatch):
    """把真实 DeviceService 的 get_session 指向测试临时库（连真库、用例间隔离由 conftest 保证）。"""
    sm = session_factory
    monkeypatch.setattr(device_mod, "get_session", lambda: sm())
    return sm


def make_client(user_id: int) -> TestClient:
    """构造走真实 service + handler 的测试客户端（仅替换鉴权解析以区分两个账号）。"""
    handler = DeviceHandler(config={}, websocket_server=None)
    handler._current_user_id = lambda request, uid=user_id: uid
    app = web.Application()
    app.router.add_post("/xiaozhi/device/bind", handler.handle_bind)
    app.router.add_get("/xiaozhi/device/list", handler.handle_list)
    return TestClient(TestServer(app))


async def bind(client: TestClient, device_id: str, device_name: str, force=None):
    body = {"device_id": device_id, "device_name": device_name}
    if force is not None:
        body["force"] = force
    resp = await client.post("/xiaozhi/device/bind", json=body, headers=HEADERS)
    return resp, await resp.json()


async def list_devices(client: TestClient):
    resp = await client.get("/xiaozhi/device/list", headers=HEADERS)
    assert resp.status == 200
    body = await resp.json()
    assert body["ok"] is True
    return body["data"]["devices"]


async def test_AC13_bind_occupied_by_other_returns_code(rebind_env):
    """跨账号占用 → 失败体带 code；同账号占用 → 维持拒绝、改明确文案、不带 code。"""
    client_a = make_client(USER_A)
    client_b = make_client(USER_B)
    await client_a.start_server()
    await client_b.start_server()
    try:
        resp, body = await bind(client_a, "dev-X", "A的设备")
        assert resp.status == 200 and body["ok"] is True
        assert body["data"]["device"]["device_id"] == "dev-X"

        # 用户 B 绑定 A 已占用的设备：失败且带跨账号占用码
        resp, body = await bind(client_b, "dev-X", "B的设备")
        assert resp.status == 400
        assert body["ok"] is False
        assert body.get("code") == "DEVICE_BOUND_BY_OTHER"
        assert "data" not in body

        # 用户 A 自己重复绑定：维持拒绝、文案明确、不带该 code（CHK-1 已裁定）
        resp, body = await bind(client_a, "dev-X", "A的设备")
        assert resp.status == 400
        assert body["ok"] is False
        assert body["message"] == "该设备已绑定在当前账号下"
        assert body.get("code") is None
    finally:
        await client_a.close()
        await client_b.close()


async def test_AC14_force_rebind_unbinds_old_owner_and_defaults_next(rebind_env):
    """force 抢绑：同事务删旧绑+建新绑、原账号默认顺延；同账号 force 不生效；空字段优先。"""
    client_a = make_client(USER_A)
    client_b = make_client(USER_B)
    await client_a.start_server()
    await client_b.start_server()
    try:
        # A 先绑两台：d1 为默认（首台自动默认），d2 非默认
        resp, body = await bind(client_a, "d1", "设备1")
        assert resp.status == 200 and body["ok"] is True
        assert body["data"]["device"]["is_default"] is True
        resp, body = await bind(client_a, "d2", "设备2")
        assert resp.status == 200 and body["ok"] is True
        assert body["data"]["device"]["is_default"] is False

        # B 携 force:true 抢绑 A 的默认设备 d1
        resp, body = await bind(client_b, "d1", "B的设备1", force=True)
        assert resp.status == 200
        assert body["ok"] is True
        assert body["data"]["device"]["device_id"] == "d1"

        # 原账号 A：d1 已解绑、剩余最近绑定的 d2 顺延为默认（复用解绑顺延语义）
        a_devices = await list_devices(client_a)
        assert [d["device_id"] for d in a_devices] == ["d2"]
        assert a_devices[0]["is_default"] is True

        # 新账号 B：d1 已入台账且为默认
        b_devices = await list_devices(client_b)
        assert len(b_devices) == 1
        assert b_devices[0]["device_id"] == "d1"
        assert b_devices[0]["is_default"] is True

        # force 对同账号占用不生效：仍失败、不删建
        resp, body = await bind(client_b, "d1", "B的设备1", force=True)
        assert resp.status == 400
        assert body["ok"] is False
        assert body["message"] == "该设备已绑定在当前账号下"
        assert body.get("code") is None
        b_devices_after = await list_devices(client_b)
        assert len(b_devices_after) == 1
        assert b_devices_after[0]["device_id"] == "d1"

        # 空字段校验优先于占用判定（不因 force 而放行、不带跨账号码）
        resp, body = await bind(client_b, "d1", "", force=True)
        assert resp.status == 400
        assert body["ok"] is False
        assert body["message"] == "设备ID和设备名称均不能为空"
        assert body.get("code") is None
    finally:
        await client_a.close()
        await client_b.close()
