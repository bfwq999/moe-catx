# -*- coding: utf-8 -*-
"""clock/today 设备身份解析（20261109_device-http-auth，T-6：AC-95 handler 半边派生）。

覆盖点：设备 token 经中间件校验后 request["device_id"] 注入，today handler 按
「设备 → 绑定用户」解析归属用户继续业务（业务码正常返回、不再 UNAUTHORIZED）；
直连 handler（无中间件注入）与未绑定设备维持 401。业务解析（节假日>星期>默认）
是既有已测行为，本文件以替身返回业务码，聚焦身份解析半边。
"""
import os
import tempfile

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker

import core.user.models as models
from core.api.clock_handler import ClockHandler
from core.user import jwt_util

# 模块加载期保存真实解码器：conftest 的 autouse 固定用户桩会掩盖中间件的
# 设备分支（桩恒成功 → 永不走 HMAC 回落），本文件须真实 JWT 语义。
_REAL_DECODE_TOKEN = jwt_util.decode_token

DEVICE_MAC = "aabbccddeeff"
BOUND_USER_ID = 7


@pytest.fixture(autouse=True)
def restore_real_jwt(monkeypatch):
    """还原真实 JWT 校验，保证设备 token 在中间件层真实走 HMAC 回落分支。"""
    monkeypatch.setattr("core.user.jwt_util.decode_token", _REAL_DECODE_TOKEN)


def _middleware_config():
    return {
        "auth": {"jwt_secret": "it-jwt-secret"},
        "server": {"auth_key": "it-hmac-key", "auth": {"allow_device_id_only": False}},
    }


@pytest.fixture
def clock_env(monkeypatch):
    """内存 SQLite（Device 表）+ 假 DeviceService + 业务替身，构造 today handler。"""
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    engine = create_engine(
        f"sqlite:///{path}", connect_args={"check_same_thread": False}
    )
    models.Device.__table__.create(engine, checkfirst=True)
    sm = sessionmaker(bind=engine, expire_on_commit=False)

    with sm() as session:
        session.add(
            models.Device(
                user_id=BOUND_USER_ID,
                device_id=DEVICE_MAC,
                device_name="测试设备",
                is_default=True,
            )
        )
        session.commit()

    # clock_handler 模块内 get_session → 内存库（本文件局部，不动全局 conftest）
    monkeypatch.setattr("core.api.clock_handler.get_session", lambda: sm())

    class FakeDeviceService:
        def list_devices(self, user_id, fields=None):
            assert user_id == BOUND_USER_ID  # 业务只应发生在归属用户上
            return {
                "success": True,
                "devices": [
                    {"device_id": DEVICE_MAC, "device_name": "测试设备", "is_default": True}
                ],
            }

    monkeypatch.setattr("core.api.clock_handler.DeviceService", FakeDeviceService)

    handler = ClockHandler({"server": {}})

    def fake_resolve(device_id):  # 同步函数：handler 经 run_in_executor 调用
        return None, "NO_PACKAGE", None  # 身份解析之后的第一格（既有业务码）

    monkeypatch.setattr(handler, "_resolve_today_for_device", fake_resolve)

    # 中间件（真实设备 token 校验）+ handler 真实装配——与生产 http_server 同构
    from core.api.auth_middleware import create_auth_middleware

    app = web.Application(middlewares=[create_auth_middleware(_middleware_config())])
    app.router.add_get("/xiaozhi/clock/today", handler.handle_today)
    yield app
    engine.dispose()
    if os.path.exists(path):
        os.remove(path)


@pytest.mark.asyncio
async def test_ac95_today_device_identity_resolves_bound_user(clock_env):
    """真实设备 token 一路打通：中间件放行注入 device_id → 绑定用户解析 → 业务码 NO_PACKAGE（非 401）。"""
    from core.auth import AuthManager

    token = AuthManager(secret_key="it-hmac-key").generate_token(DEVICE_MAC, DEVICE_MAC)
    async with TestServer(clock_env) as server, TestClient(server) as client:
        resp = await client.get(
            "/xiaozhi/clock/today",
            headers={
                "Authorization": f"Bearer {token}",
                "Device-Id": DEVICE_MAC,
                "Client-Id": DEVICE_MAC,
            },
        )
        assert resp.status == 200
        body = await resp.json()
        assert body["code"] == "NO_PACKAGE"  # 进入业务解析，不再是 UNAUTHORIZED
        assert body["success"] is False


@pytest.mark.asyncio
async def test_ac95_today_unknown_device_stays_unauthorized(clock_env):
    """设备身份解析不到（未绑定）→ 维持 401，不放宽。"""
    from core.auth import AuthManager

    token = AuthManager(secret_key="it-hmac-key").generate_token("ffff00112233", "ffff00112233")
    async with TestServer(clock_env) as server, TestClient(server) as client:
        resp = await client.get(
            "/xiaozhi/clock/today",
            headers={
                "Authorization": f"Bearer {token}",
                "Device-Id": "ffff00112233",
                "Client-Id": "ffff00112233",
            },
        )
        assert resp.status == 401
        body = await resp.json()
        assert body["code"] == "UNAUTHORIZED"


@pytest.mark.asyncio
async def test_ac95_today_without_identity_rejected(clock_env):
    """无凭证直连（无中间件注入身份）→ 401 既有语义零回归。"""
    async with TestServer(clock_env) as server, TestClient(server) as client:
        resp = await client.get("/xiaozhi/clock/today")
        assert resp.status == 401
        body = await resp.json()
        assert body["code"] == "UNAUTHORIZED"


@pytest.mark.asyncio
async def test_today_exempt_with_device_id_resolves_bound_user(clock_env):
    """白名单 + Device-Id 自报：中间件注入 device_id，handler 解析归属用户进业务码（非 401）。"""
    async with TestServer(clock_env) as server, TestClient(server) as client:
        resp = await client.get(
            "/xiaozhi/clock/today", headers={"Device-Id": DEVICE_MAC}
        )
        assert resp.status == 200
        body = await resp.json()
        assert body["success"] is False
        assert body["code"] == "NO_PACKAGE"  # 身份解析成功，已进入业务解析


@pytest.mark.asyncio
async def test_today_exempt_shortcircuits_middleware_but_handler_rejects(clock_env):
    """白名单短路中间件：无 Device-Id 时由 handler（非中间件）返回业务 401。"""
    async with TestServer(clock_env) as server, TestClient(server) as client:
        resp = await client.get("/xiaozhi/clock/today")
        assert resp.status == 401
        body = await resp.json()
        # handler 业务体用 success 字段 + 「登录态已失效」文案，区别于中间件统一 401。
        assert body["success"] is False
        assert body["code"] == "UNAUTHORIZED"
        assert "登录态已失效" in body["message"]
