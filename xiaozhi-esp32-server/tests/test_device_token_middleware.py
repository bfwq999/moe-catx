# -*- coding: utf-8 -*-
"""设备 token 中间件分支（20261109_device-http-auth，T-6：AC-95 派生，moecat-auth §2.3.4）。

与生产同构：真实 web.Application(middlewares=[...]) + 真实中间件 + 真实 AuthManager
（HMAC）+ 真实 decode_token，仅 handler 为可计数的替身。进程内 TestServer（随机端口，
不触用户常驻端口）。

AC-95 判定句对照：
  ① Bearer 非用户 JWT + Device-Id/Client-Id → 设备 token 校验通过 → 注入 request["device_id"]
    进 handler（且不伪造 user_id）；
  ② 校验失败（篡改/过期/无 Device-Id）→ 统一 401 体；
  ③ 用户 JWT 零回归（user_id 注入）；无凭证 401 零回归；
  ④ allow_device_id_only 既有自报放行语义零改判（附加 device_id 注入）。
"""
import time

import jwt
import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

from core.auth import AuthManager
from core.user import jwt_util

_REAL_DECODE_TOKEN = jwt_util.decode_token

TEST_SECRET = "device-auth-it-jwt-secret"
AUTH_KEY = "device-auth-it-hmac-key"
DEVICE_MAC = "aabbccddeeff"
# allow_device_id_only 关闭（fail-closed 基线）：设备请求必须靠真设备 token 通过
CONFIG = {
    "auth": {"jwt_secret": TEST_SECRET},
    "server": {"auth_key": AUTH_KEY, "auth": {"allow_device_id_only": False}},
}


@pytest.fixture(autouse=True)
def restore_real_jwt(monkeypatch):
    """还原真实 JWT 校验（conftest 的固定用户桩会掩盖设备分支与 401 分支）。"""
    monkeypatch.setattr(jwt_util, "decode_token", _REAL_DECODE_TOKEN)


def _user_token(sub="42", expire_in=3600):
    return jwt.encode(
        {"sub": sub, "username": "tester", "exp": int(time.time()) + expire_in},
        TEST_SECRET,
        algorithm="HS256",
    )


def _device_token(auth: AuthManager, client_id: str = DEVICE_MAC, ts_offset: int = 0) -> str:
    tok = auth.generate_token(client_id, DEVICE_MAC)
    if ts_offset:
        # 过期构造：直接按 token 格式重签旧时间戳
        sig_part, _ = tok.split(".")
        ts = int(time.time()) + ts_offset
        return f"{sig_part}.{ts}"
    return tok


def _make_app():
    from core.api.auth_middleware import create_auth_middleware

    seen = {}

    async def protected(request):
        seen["user_id"] = request.get("user_id")
        seen["device_id"] = request.get("device_id")
        return web.json_response({"ok": True})

    app = web.Application(middlewares=[create_auth_middleware(CONFIG)])
    app.router.add_get("/xiaozhi/clock/today", protected)
    return app, seen


def _client_headers(token: str, with_device_headers: bool = True) -> dict:
    headers = {"Authorization": f"Bearer {token}"}
    if with_device_headers:
        headers["Device-Id"] = DEVICE_MAC
        headers["Client-Id"] = DEVICE_MAC
    return headers


@pytest.mark.asyncio
async def test_ac95_device_token_passes_and_injects_device_id():
    """① 真实 HMAC 设备 token + 设备标识头 → 进 handler，device_id 注入、无 user_id。"""
    app, seen = _make_app()
    auth = AuthManager(secret_key=AUTH_KEY)
    async with TestServer(app) as server, TestClient(server) as client:
        resp = await client.get(
            "/xiaozhi/clock/today",
            headers=_client_headers(_device_token(auth)),
        )
        assert resp.status == 200
        assert seen["device_id"] == DEVICE_MAC
        assert seen["user_id"] is None  # 不伪造用户身份


@pytest.mark.asyncio
async def test_ac95_device_token_without_device_id_rejected():
    """② 有凭证但缺 Device-Id 头（一致性不成立）→ 统一 401 体，不进 handler。"""
    app, seen = _make_app()
    auth = AuthManager(secret_key=AUTH_KEY)
    async with TestServer(app) as server, TestClient(server) as client:
        resp = await client.get(
            "/xiaozhi/clock/today",
            headers=_client_headers(_device_token(auth), with_device_headers=False),
        )
        assert resp.status == 401
        body = await resp.json()
        assert body["ok"] is False and body["code"] == "UNAUTHORIZED"
        assert seen == {}


@pytest.mark.asyncio
async def test_ac95_tampered_device_token_rejected():
    """②② 篡改签名 → 401；过期时间戳 → 401（fail-closed 不放松）。"""
    app, seen = _make_app()
    auth = AuthManager(secret_key=AUTH_KEY)
    async with TestServer(app) as server, TestClient(server) as client:
        tampered = _device_token(auth)[:-2] + "xx"
        resp = await client.get("/xiaozhi/clock/today", headers=_client_headers(tampered))
        assert resp.status == 401

        expired = auth.generate_token(DEVICE_MAC, DEVICE_MAC)
        sig_part, _ = expired.split(".")
        old_ts = int(time.time()) - 60 * 60 * 24 * 31  # 超过缺省 30 天时效
        resp = await client.get(
            "/xiaozhi/clock/today",
            headers=_client_headers(f"{sig_part}.{old_ts}"),
        )
        assert resp.status == 401
        assert seen == {}


@pytest.mark.asyncio
async def test_ac95_user_jwt_regression():
    """③ 用户 JWT 零回归：user_id 注入、不注入 device_id。"""
    app, seen = _make_app()
    async with TestServer(app) as server, TestClient(server) as client:
        resp = await client.get(
            "/xiaozhi/clock/today", headers={"Authorization": f"Bearer {_user_token()}"}
        )
        assert resp.status == 200
        assert seen["user_id"] == 42
        assert seen["device_id"] is None


@pytest.mark.asyncio
async def test_ac95_no_token_rejected():
    """③ 无凭证 → 401 零回归。"""
    app, seen = _make_app()
    async with TestServer(app) as server, TestClient(server) as client:
        resp = await client.get("/xiaozhi/clock/today")
        assert resp.status == 401
        body = await resp.json()
        assert body["code"] == "UNAUTHORIZED"
        assert seen == {}


@pytest.mark.asyncio
async def test_ac95_device_id_only_passthrough_kept():
    """④ allow_device_id_only=true 自报放行语义零改判（附加 device_id 注入）。"""
    cfg = {
        "auth": {"jwt_secret": TEST_SECRET},
        "server": {"auth_key": AUTH_KEY, "auth": {"allow_device_id_only": True}},
    }
    from core.api.auth_middleware import create_auth_middleware

    seen = {}

    async def protected(request):
        seen["device_id"] = request.get("device_id")
        return web.json_response({"ok": True})

    app = web.Application(middlewares=[create_auth_middleware(cfg)])
    app.router.add_get("/xiaozhi/clock/today", protected)
    async with TestServer(app) as server, TestClient(server) as client:
        resp = await client.get("/xiaozhi/clock/today", headers={"Device-Id": DEVICE_MAC})
        assert resp.status == 200
        assert seen["device_id"] == DEVICE_MAC
