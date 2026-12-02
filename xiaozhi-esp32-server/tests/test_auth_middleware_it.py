# -*- coding: utf-8 -*-
"""IT-4 MoeCatAuthMiddlewareIT：统一鉴权中间件的装配 seam 集成测试。

与生产同构：真实 web.Application(middlewares=[...]) + 真实中间件 +
真实 decode_token，仅 handler 为可计数的替身（用于断言「是否进入 handler」）。
conftest.py 的 autouse patch_token 会把 decode_token 打桩，本文件在 fixture 中
还原为真实实现，保证过期/篡改 token 的断言不是假绿。
"""
import asyncio
import time

import jwt
import pytest
from aiohttp import web
from aiohttp.client_exceptions import WSServerHandshakeError
from aiohttp.test_utils import TestClient, TestServer

from core.user import jwt_util

# 模块加载期保存真实函数（conftest 的桩在 fixture 运行期才生效）
_REAL_DECODE_TOKEN = jwt_util.decode_token

TEST_SECRET = "moecat-auth-it-secret"
CONFIG = {"auth": {"jwt_secret": TEST_SECRET}}


@pytest.fixture(autouse=True)
def restore_real_jwt(monkeypatch):
    """还原真实 JWT 校验，避免 conftest 固定用户桩掩盖过期/篡改分支。"""
    monkeypatch.setattr(jwt_util, "decode_token", _REAL_DECODE_TOKEN)


def _token(sub="42", expire_in=3600, secret=TEST_SECRET):
    """签发测试用 JWT（密钥由测试配置注入，不硬编码进生产代码）。"""
    return jwt.encode(
        {"sub": sub, "username": "tester", "exp": int(time.time()) + expire_in},
        secret,
        algorithm="HS256",
    )


def _make_app():
    """构造与生产同构的 app：中间件 + 受保护端点 + 白名单端点 + 新增端点。"""
    from core.api.auth_middleware import create_auth_middleware

    calls = []

    async def protected(request):
        calls.append(request.get("user_id"))
        return web.json_response({"ok": True, "data": {"user_id": request.get("user_id")}})

    async def public(request):
        return web.json_response({"ok": True})

    async def options_handler(request):
        return web.Response(status=200)

    async def app_ws(request):
        """app 推送通道替身：只证明 WS 握手能穿透中间件抵达本 handler。"""
        calls.append(request.path)
        ws = web.WebSocketResponse()
        await ws.prepare(request)
        await ws.close()
        return ws

    async def boom(request):
        """业务替身：模拟下游 handler 抛设备 MCP 工具调用超时（缺陷修复回归用）。"""
        raise TimeoutError("工具调用请求超时")

    app = web.Application(middlewares=[create_auth_middleware(CONFIG)])
    app.router.add_get("/xiaozhi/device/list", protected)
    # 新增端点（用于验证「默认受保护」），不是白名单成员
    app.router.add_get("/xiaozhi/new-endpoint", protected)
    # 业务异常传播回归端点
    app.router.add_get("/xiaozhi/boom", boom)
    # 20261106_dh-expr-pack-ui（SP-CHA-29）：数字人主题仓库三路由免 JWT
    app.router.add_get("/xiaozhi/xiaozhi/download/emote.bin", public)
    app.router.add_get("/xiaozhi/xiaozhi/asset/paopao/covers/paopao.png", public)
    app.router.add_get("/xiaozhi/xiaozhi/list", public)
    app.router.add_get("/xiaozhi/xiaozhi/update/robot", protected)
    # 20261125 时钟主题豁免面：download/asset 放行、update 保持受保护
    app.router.add_get("/xiaozhi/clock/download/monday", public)
    app.router.add_get("/xiaozhi/clock/asset/week/cover.jpg", public)
    app.router.add_get("/xiaozhi/clock/update/monday", protected)
    app.router.add_post("/xiaozhi/user/login", public)
    app.router.add_post("/xiaozhi/user/register", public)
    app.router.add_post("/xiaozhi/user/sms", public)
    app.router.add_get("/xiaozhi/ota/", public)
    app.router.add_get("/mcp/vision/explain", public)
    # app 推送通道：与生产 http_server.py 同路由，握手阶段无 Bearer 头
    app.router.add_get("/xiaozhi/app/ws", app_ws)
    app.router.add_options("/xiaozhi/device/list", options_handler)
    return app, calls


async def _request(app, method, path, headers=None):
    """起真实 TestServer 发一次请求，返回 (状态码, JSON 体)。"""
    server = TestServer(app)
    client = TestClient(server)
    await client.start_server()
    try:
        resp = await client.request(method, path, headers=headers or {})
        try:
            body = await resp.json()
        except Exception:
            body = None
        return resp.status, body
    finally:
        await client.close()


def _run(app, method, path, headers=None):
    return asyncio.run(_request(app, method, path, headers))


async def _ws_handshake(app, path):
    """真实 TestServer 上发起一次不带 Authorization 的 WS 握手，返回 (是否成功, 状态码)。"""
    server = TestServer(app)
    client = TestClient(server)
    await client.start_server()
    try:
        try:
            ws = await client.ws_connect(path)
        except WSServerHandshakeError as exc:
            return False, exc.status
        await ws.close()
        return True, 101
    finally:
        await client.close()


def _run_ws_handshake(app, path):
    return asyncio.run(_ws_handshake(app, path))


def test_IT_4_AC_7_valid_token_injects_user_id():
    """有效 JWT → 中间件注入 request['user_id'] 并下传给 handler。"""
    app, calls = _make_app()
    status, body = _run(
        app, "GET", "/xiaozhi/device/list", {"Authorization": f"Bearer {_token('42')}"}
    )
    assert status == 200
    assert body["ok"] is True
    assert body["data"]["user_id"] == 42
    assert calls == [42]


@pytest.mark.parametrize(
    "headers,label",
    [
        ({}, "AC-7 缺失 token"),
        ({"Authorization": "Bearer tampered.jwt.value"}, "AC-7 篡改 token"),
        ({"Authorization": f"Bearer {_token(expire_in=-10)}"}, "AC-7 过期 token"),
        ({"Authorization": f"Bearer {_token(secret='wrong-secret')}"}, "AC-7 错误密钥"),
    ],
)
def test_IT_4_AC_7_AC_11_invalid_token_short_circuits(headers, label):
    """缺失/过期/篡改/错误密钥 → 401 统一响应体，且不进入 handler。"""
    app, calls = _make_app()
    status, body = _run(app, "GET", "/xiaozhi/device/list", headers)
    assert status == 401, label
    assert body["ok"] is False, label
    assert body["code"] == "UNAUTHORIZED", label
    assert "message" in body, label
    assert "data" not in body, label
    assert "success" not in body, label
    assert calls == [], label


@pytest.mark.parametrize(
    "method,path",
    [
        ("POST", "/xiaozhi/user/login"),
        ("POST", "/xiaozhi/user/register"),
        ("POST", "/xiaozhi/user/sms"),
        ("OPTIONS", "/xiaozhi/device/list"),
        ("GET", "/xiaozhi/ota/"),
        ("GET", "/mcp/vision/explain"),
        # SP-CHA-29：数字人主题仓库三路由（设备无 JWT / 图片无鉴权头通道 / 清单可选登录态）
        ("GET", "/xiaozhi/xiaozhi/download/emote.bin"),
        ("GET", "/xiaozhi/xiaozhi/asset/paopao/covers/paopao.png"),
        ("GET", "/xiaozhi/xiaozhi/list"),
        # 20261125 时钟主题豁免面（与数字人主题同语义）：设备容器下载 + 移动端封面图
        ("GET", "/xiaozhi/clock/download/monday"),
        ("GET", "/xiaozhi/clock/asset/week/cover.jpg"),
    ],
)
def test_IT_4_CHK_5_whitelist_passes_without_token(method, path):
    """白名单端点无 token 也放行；设备侧端点不受 JWT 中间件影响。"""
    app, _ = _make_app()
    status, _ = _run(app, method, path)
    assert status == 200, f"{method} {path} 应放行"


def test_IT_4_SPCHA29_xiaozhi_update_stays_protected():
    """SP-CHA-29：数字人主题下发路由保持受保护（未登录 401 统一响应体，不进 handler）。"""
    app, calls = _make_app()
    status, body = _run(app, "GET", "/xiaozhi/xiaozhi/update/robot")
    assert status == 401
    assert body["ok"] is False and body["code"] == "UNAUTHORIZED"
    assert calls == []


def test_IT_4_clock_update_stays_protected():
    """20261125 时钟主题补录：download/asset 豁免的同时，update（下发）仍 fail-closed。

    豁免面收敛断言：只放行设备侧只读下载路由，下发入口未登录仍 401 统一响应体。
    """
    app, calls = _make_app()
    status, body = _run(app, "GET", "/xiaozhi/clock/update/monday")
    assert status == 401
    assert body["ok"] is False and body["code"] == "UNAUTHORIZED"
    assert calls == []


def test_IT_4_AC_7_new_endpoint_is_protected_by_default():
    """新增 /xiaozhi/* 端点不在白名单 → 默认受保护（fail-closed）。"""
    app, calls = _make_app()
    status, body = _run(app, "GET", "/xiaozhi/new-endpoint")
    assert status == 401
    assert body["code"] == "UNAUTHORIZED"
    assert calls == []


def test_IT_4_AC_7_whitelist_is_single_constant():
    """白名单常量在中间件模块单点定义，测试不自建副本绕过真实配置。"""
    from core.api import auth_middleware

    assert hasattr(auth_middleware, "AUTH_EXEMPT_PREFIXES")
    assert isinstance(auth_middleware.AUTH_EXEMPT_PREFIXES, tuple)
    assert "/xiaozhi/user/login" in auth_middleware.AUTH_EXEMPT_PREFIXES
    # 20261118_wakenet-switch：唤醒词三端点与 OTA 同口径免鉴权（设备侧无 JWT；
    # 冒烟联调缺陷补录——漏配白名单致设备端 401，修复后本断言锁死回归）
    assert "/xiaozhi/wake-words" in auth_middleware.AUTH_EXEMPT_PREFIXES
    assert "/xiaozhi/wake-model/" in auth_middleware.AUTH_EXEMPT_PREFIXES
    # 20261125 时钟主题豁免面（设备下载 + 移动端封面图，与数字人主题同语义）
    assert "/xiaozhi/clock/download/" in auth_middleware.AUTH_EXEMPT_PREFIXES
    assert "/xiaozhi/clock/asset/" in auth_middleware.AUTH_EXEMPT_PREFIXES
    assert "/xiaozhi/user/sms" in auth_middleware.AUTH_EXEMPT_PREFIXES
    # app 推送通道握手豁免（首帧 JWT 认证，握手阶段无 Bearer 头）
    assert "/xiaozhi/app/ws" in auth_middleware.AUTH_EXEMPT_PREFIXES


def test_IT_4_bugfix_handler_exception_not_401():
    """缺陷修复回归：业务 handler 抛 TimeoutError 不得被误标为令牌校验失败。

    旧实现把 await handler(request) 包进 JWT 校验的 try，设备 MCP 工具调用
    超时（TimeoutError）一路抛到中间件，被记为「用户令牌校验失败」并回 401
    「未登录或登录已过期」，移动端可能因此误判登录态失效；新实现只对
    decode_token 捕 JWT 解析类异常，业务异常按 aiohttp 正常语义传播（500）。
    """
    app, calls = _make_app()
    status, body = _run(
        app, "GET", "/xiaozhi/boom", {"Authorization": f"Bearer {_token('42')}"}
    )
    assert status == 500, f"业务异常应走 aiohttp 500 语义，实际 {status}"
    assert body is None or body.get("code") != "UNAUTHORIZED", "不得回 401 统一响应体"


def test_IT_4_app_ws_handshake_exempt_from_bearer():
    """缺陷驱动补测：app 推送通道握手须在中间件放行（浏览器 WS 无法带自定义头）。

    旧实现：/xiaozhi/app/ws 不在白名单 → 握手 401，客户端 ws://... 反复退避重连；
    新实现：握手穿透中间件抵达 handler，鉴权仍由 handler 首帧 JWT 承担。
    同一用例再断言普通端点仍 fail-closed，防止豁免面被扩大。
    """
    app, calls = _make_app()
    ok, status = _run_ws_handshake(app, "/xiaozhi/app/ws")
    assert ok is True, f"app WS 握手应放行，实际 HTTP {status}"
    assert "/xiaozhi/app/ws" in calls

    app_protected, calls_protected = _make_app()
    status, body = _run(app_protected, "GET", "/xiaozhi/device/list")
    assert status == 401
    assert body["code"] == "UNAUTHORIZED"
    assert calls_protected == []
