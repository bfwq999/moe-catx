# -*- coding: utf-8 -*-
"""app WS handler 真实代码回归：认证失败/超时后处理器须返回 WS 响应（aiohttp 3.13）。

防回归点：handle_app_ws 在认证失败分支曾裸 `return`（None），触发 aiohttp 打印
'Missing return statement on request handler' 噪声；本用例执行真实 make_app_ws_handler，
断言无效 JWT 首帧连接被正常关闭、且服务端无该噪声。
"""
import logging

import jwt
import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

from core.api import moecat_home_forward as fwd
from core.api.app_ws_handler import make_app_ws_handler

CONFIG = {
    "auth": {"jwt_secret": "handler-test-secret"},
    "app_ws": {"auth_timeout": 1.0, "activity_timeout": 15.0},
}


@pytest.fixture
def no_bound_devices(monkeypatch):
    """不查用户库：无绑定设备（与认证返回无关）。

    打桩限用例内、退出自动恢复：此前模块顶层永久赋值会污染全 session 的
    `fwd._sync_user_device_ids`，令其它模块的快照用例恒返回空（2026-11-09 修复）。
    """
    monkeypatch.setattr(fwd, "_sync_user_device_ids", lambda _uid: [])


def _token(valid=True, sub="1"):
    key = CONFIG["auth"]["jwt_secret"] if valid else "wrong"
    return jwt.encode({"sub": sub, "exp": 9999999999}, key, algorithm="HS256")


async def _start():
    app = web.Application()
    app.router.add_get("/xiaozhi/app/ws", make_app_ws_handler(CONFIG))
    server = TestServer(app)
    client = TestClient(server)
    await client.start_server()
    return server, client


async def _stop(server, client):
    await client.close()
    await server.close()


@pytest.mark.asyncio
async def test_invalid_token_closes_and_returns_response(caplog, no_bound_devices):
    """无效 JWT 首帧：连接被服务端关闭，且处理器返回 WS 响应（无 Missing return 噪声）。"""
    server, client = await _start()
    caplog.set_level(logging.WARNING)
    try:
        ws = await client.ws_connect("/xiaozhi/app/ws")
        await ws.send_str('{"t":"auth","d":{"token":"%s"}}' % _token(False))
        msg = await ws.receive()
        assert msg.type in (
            web.WSMsgType.CLOSE,
            web.WSMsgType.CLOSED,
            web.WSMsgType.CLOSING,
            web.WSMsgType.ERROR,
        )
    finally:
        await _stop(server, client)
    assert "Missing return statement" not in caplog.text
