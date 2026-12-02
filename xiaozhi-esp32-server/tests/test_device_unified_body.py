# -*- coding: utf-8 -*-
"""设备四接口统一响应体回归（20261107_device_manage · F-CHA-02）。

锁定口径：bind/list/set-default/unbind 四接口返回统一响应体
{"ok":true,"data":...} / {"ok":false,"message"}——移动端机制层
normalizeResponse 只认 {ok} 体，legacy {success} 体必判失败且丢载荷。
断言到结构层：ok 布尔、data 载荷键、devices 数组与元素字段、HTTP 状态。

20261112 set-default 快照重推（T33）后：handle_set_default 成功路径会调用
snapshot_state → forward 层 get_session 查绑定关系；本文件的 DeviceService 方法
均为 canned 桩、不落库，唯独这一步走真实 get_session，故以 autouse 夹具把
forward 层 get_session 重定向到独立临时 SQLite（仅建 t_devices），测试不再触及
默认库路径 data/xiaozhi.db；断言零变更。
"""
import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker

from core.api import moecat_home_forward as fwd
from core.user import models
from core.user.device_handler import DeviceHandler

USER_ID = 42
BEARER = "Bearer test-token"  # 令牌解析被实例桩替换，头部仅作形态占位（非真实凭据）


@pytest.fixture(autouse=True)
def _redirect_forward_db_to_tmp(monkeypatch, tmp_path):
    """把 forward 层 get_session 重定向到独立临时 SQLite（仅建 t_devices）。

    set-default 成功路径经 snapshot_state 查绑定关系（本文件未登记 app 连接、
    推送 0 帧，但绑定查询仍会触库）；不重定向会读写默认库 data/xiaozhi.db。
    """
    eng = create_engine(
        f"sqlite:///{tmp_path / 'unified_body.db'}",
        connect_args={"check_same_thread": False},
    )
    models.Device.__table__.create(eng, checkfirst=True)
    sm = sessionmaker(bind=eng, expire_on_commit=False)
    monkeypatch.setattr(fwd, "get_session", lambda: sm())
    yield
    eng.dispose()


def make_handler(service_result_map: dict) -> DeviceHandler:
    """构造 handler：令牌解析桩化为固定用户；service 方法按名替换为 canned 结果。"""
    handler = DeviceHandler(config={}, websocket_server=None)
    handler._current_user_id = lambda request: USER_ID  # 鉴权不在本测范围
    for method_name, canned in service_result_map.items():
        setattr(handler.device_service, method_name, lambda *a, _c=canned, **k: _c)
    return handler


def make_client(handler: DeviceHandler) -> TestClient:
    app = web.Application()
    app.router.add_post("/xiaozhi/device/bind", handler.handle_bind)
    app.router.add_get("/xiaozhi/device/list", handler.handle_list)
    app.router.add_post("/xiaozhi/device/set-default", handler.handle_set_default)
    app.router.add_delete("/xiaozhi/device/unbind/{device_id}", handler.handle_unbind)
    return TestClient(TestServer(app))


async def test_bind_success_unified_body():
    handler = make_handler(
        {
            "bind_device": {
                "success": True,
                "message": "绑定成功",
                "device": {"device_id": "dev-1", "device_name": "客厅", "is_default": True},
            }
        }
    )
    client = make_client(handler)
    await client.start_server()
    try:
        resp = await client.post(
            "/xiaozhi/device/bind",
            json={"device_id": "dev-1", "device_name": "客厅"},
            headers={"Authorization": BEARER},
        )
        assert resp.status == 200
        body = await resp.json()
        assert body["ok"] is True
        assert body["data"]["device"]["device_id"] == "dev-1"
        assert body["data"]["device"]["device_name"] == "客厅"
        assert body["data"]["device"]["is_default"] is True
    finally:
        await client.close()


async def test_bind_failure_no_data_and_message():
    handler = make_handler(
        {
            "bind_device": {
                "success": False,
                "message": "该设备ID已被绑定，不能重复绑定",
                "device": None,
            }
        }
    )
    client = make_client(handler)
    await client.start_server()
    try:
        resp = await client.post(
            "/xiaozhi/device/bind",
            json={"device_id": "dev-1", "device_name": "客厅"},
            headers={"Authorization": BEARER},
        )
        assert resp.status == 400
        body = await resp.json()
        assert body["ok"] is False
        assert body["message"] == "该设备ID已被绑定，不能重复绑定"
        assert "data" not in body
    finally:
        await client.close()


async def test_list_success_devices_array_shape():
    handler = make_handler(
        {
            "list_devices": {
                "success": True,
                "devices": [
                    {"device_id": "d1", "device_name": "A", "is_default": True, "created_at": "2026-11-07"},
                    {"device_id": "d2", "device_name": "B", "is_default": False, "created_at": "2026-11-07"},
                ],
            }
        }
    )
    client = make_client(handler)
    await client.start_server()
    try:
        resp = await client.get("/xiaozhi/device/list", headers={"Authorization": BEARER})
        assert resp.status == 200
        body = await resp.json()
        assert body["ok"] is True
        devices = body["data"]["devices"]
        assert isinstance(devices, list) and len(devices) == 2
        assert devices[0]["device_id"] == "d1" and devices[0]["is_default"] is True
        assert devices[1]["device_id"] == "d2" and devices[1]["is_default"] is False
    finally:
        await client.close()


async def test_list_failure_maps_message():
    handler = make_handler(
        {"list_devices": {"success": False, "message": "获取设备列表失败: db", "devices": []}}
    )
    client = make_client(handler)
    await client.start_server()
    try:
        resp = await client.get("/xiaozhi/device/list", headers={"Authorization": BEARER})
        assert resp.status == 500
        body = await resp.json()
        assert body["ok"] is False
        assert "获取设备列表失败" in body["message"]
    finally:
        await client.close()


async def test_set_default_success_and_failure():
    handler = make_handler(
        {
            "set_default_device": {"success": False, "message": "未找到该设备的绑定记录"},
        }
    )
    client = make_client(handler)
    await client.start_server()
    try:
        resp = await client.post(
            "/xiaozhi/device/set-default",
            json={"device_id": "nope"},
            headers={"Authorization": BEARER},
        )
        assert resp.status == 400
        body = await resp.json()
        assert body["ok"] is False and body["message"] == "未找到该设备的绑定记录"
    finally:
        await client.close()

    handler2 = make_handler({"set_default_device": {"success": True, "message": "已切换默认设备"}})
    client2 = make_client(handler2)
    await client2.start_server()
    try:
        resp = await client2.post(
            "/xiaozhi/device/set-default",
            json={"device_id": "d2"},
            headers={"Authorization": BEARER},
        )
        assert resp.status == 200
        body = await resp.json()
        assert body["ok"] is True and body["data"] == {}
    finally:
        await client2.close()


async def test_unbind_success_and_failure():
    handler = make_handler({"unbind_device": {"success": True, "message": "解绑成功"}})
    client = make_client(handler)
    await client.start_server()
    try:
        resp = await client.delete(
            "/xiaozhi/device/unbind/d1", headers={"Authorization": BEARER}
        )
        assert resp.status == 200
        body = await resp.json()
        assert body["ok"] is True and body["data"] == {}
    finally:
        await client.close()

    handler2 = make_handler({"unbind_device": {"success": False, "message": "未找到该设备的绑定记录"}})
    client2 = make_client(handler2)
    await client2.start_server()
    try:
        resp = await client2.delete(
            "/xiaozhi/device/unbind/nope", headers={"Authorization": BEARER}
        )
        assert resp.status == 400
        body = await resp.json()
        assert body["ok"] is False
    finally:
        await client2.close()


async def test_unauthorized_maps_unified_body():
    handler = DeviceHandler(config={}, websocket_server=None)
    handler._current_user_id = lambda request: None  # 未登录分支
    client = make_client(handler)
    await client.start_server()
    try:
        for method, url, kwargs in (
            (client.post, "/xiaozhi/device/bind", {"json": {"device_id": "d", "device_name": "n"}}),
            (client.get, "/xiaozhi/device/list", {}),
            (client.post, "/xiaozhi/device/set-default", {"json": {"device_id": "d"}}),
            (client.delete, "/xiaozhi/device/unbind/d", {}),
        ):
            resp = await method(url, **kwargs)
            assert resp.status == 401, url
            body = await resp.json()
            assert body["ok"] is False
            assert body["message"] == "未登录或登录态已失效"
    finally:
        await client.close()
