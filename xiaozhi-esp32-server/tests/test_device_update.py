# -*- coding: utf-8 -*-
"""设备信息更新接口（20261117 设备编辑需求）：POST /xiaozhi/device/update。

真调 DeviceService.update_device + DeviceHandler.handle_update（经 aiohttp
TestClient 走真实 HTTP 链路、系统动态端口），连临时 SQLite 真库；WS 在线连接
以帧记录替身承载（记录 send 载荷，不断言内部调用）。

锁定口径：
- 设备名：携带写入 / 空串|全空白拒绝 / 缺省不改 / 超长拒绝 / 非字符串拒绝；
- 机器人称呼：携带写入 / 空串清空回 NULL / 缺省不改 / 超长拒绝 / 非字符串拒绝；
- 归属：只能改自己名下设备，改他人设备按未找到拒绝；
- 热更新帧：携带 bot_name 才推；缺省不推；帧形态 {type,bot_name,pinyin,session_id}；
- 响应体：统一 {ok,data.device} / {ok:false,message}（F-CHA-02 口径）。

运行：cd xiaozhi-esp32-server && pytest tests/test_device_update.py -v
"""
import json

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

import core.user.device as device_mod
from core.user.device_handler import DeviceHandler

USER_A = 1
USER_B = 2
HEADERS = {"Authorization": "Bearer test-token"}  # 形态占位；鉴权由实例桩替换


class _FakeWebSocket:
    def __init__(self):
        self.frames = []

    async def send(self, text):
        self.frames.append(text)


class _FakeConn:
    def __init__(self, device_id: str, session_id: str = "sess-u"):
        self.device_id = device_id
        self.session_id = session_id
        self.websocket = _FakeWebSocket()


class _FakeWsServer:
    def __init__(self, conns):
        self._connections = conns


@pytest.fixture
def update_env(session_factory, monkeypatch):
    """真实 DeviceService 的 get_session 指向测试临时库（连真库、conftest 隔离）。"""
    sm = session_factory
    monkeypatch.setattr(device_mod, "get_session", lambda: sm())
    return sm


def make_client(user_id: int, conns=None) -> TestClient:
    """走真实 service + handler 的测试客户端（鉴权桩区分账号；conns 为 WS 替身）。"""
    ws_server = _FakeWsServer(conns or [])
    handler = DeviceHandler(config={}, websocket_server=ws_server)
    handler._current_user_id = lambda request, uid=user_id: uid
    app = web.Application()
    app.router.add_post("/xiaozhi/device/bind", handler.handle_bind)
    app.router.add_post("/xiaozhi/device/update", handler.handle_update)
    app.router.add_get("/xiaozhi/device/list", handler.handle_list)
    return TestClient(TestServer(app))


async def _bind(client, device_id, name, **extra):
    resp = await client.post(
        "/xiaozhi/device/bind",
        json={"device_id": device_id, "device_name": name, **extra},
        headers=HEADERS,
    )
    return resp, await resp.json()


async def _update(client, body):
    resp = await client.post("/xiaozhi/device/update", json=body, headers=HEADERS)
    return resp, await resp.json()


async def _list(client):
    resp = await client.get("/xiaozhi/device/list", headers=HEADERS)
    assert resp.status == 200
    return (await resp.json())["data"]["devices"]


class TestUpdateDeviceName:
    async def test_设备名携带写入并回显(self, update_env):
        client = make_client(USER_A)
        await client.start_server()
        try:
            await _bind(client, "dev-u1", "原名")
            resp, body = await _update(client, {"device_id": "dev-u1", "device_name": "新名字"})
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["device"]["device_name"] == "新名字"
            assert (await _list(client))[0]["device_name"] == "新名字"
        finally:
            await client.close()

    async def test_设备名缺省不改(self, update_env):
        client = make_client(USER_A)
        await client.start_server()
        try:
            await _bind(client, "dev-u2", "原名", bot_name="小七")
            resp, body = await _update(client, {"device_id": "dev-u2"})
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["device"]["device_name"] == "原名"
            assert body["data"]["device"]["bot_name"] == "小七"
        finally:
            await client.close()

    @pytest.mark.parametrize("bad", ["", "   ", "x" * 129, 123])
    async def test_设备名非法值400且不改库(self, update_env, bad):
        client = make_client(USER_A)
        await client.start_server()
        try:
            await _bind(client, "dev-u3", "原名")
            resp, body = await _update(client, {"device_id": "dev-u3", "device_name": bad})
            assert resp.status == 400 and body["ok"] is False
            assert (await _list(client))[0]["device_name"] == "原名"
        finally:
            await client.close()


class TestUpdateBotName:
    async def test_称呼携带写入与空串清空(self, update_env):
        conns = [_FakeConn("dev-b1")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            await _bind(client, "dev-b1", "设备A")
            resp, body = await _update(client, {"device_id": "dev-b1", "bot_name": "小八"})
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["device"]["bot_name"] == "小八"
            assert (await _list(client))[0]["bot_name"] == "小八"

            # 空串清空回 NULL
            resp, body = await _update(client, {"device_id": "dev-b1", "bot_name": ""})
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["device"]["bot_name"] is None
            assert (await _list(client))[0]["bot_name"] is None
        finally:
            await client.close()

    async def test_称呼缺省不改且不推帧(self, update_env):
        conns = [_FakeConn("dev-b2")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            await _bind(client, "dev-b2", "设备B", bot_name="原称呼")
            conns[0].websocket.frames.clear()
            resp, body = await _update(client, {"device_id": "dev-b2", "device_name": "改名"})
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["device"]["bot_name"] == "原称呼"
            # 缺省 bot_name：不推称呼帧
            assert conns[0].websocket.frames == []
        finally:
            await client.close()

    async def test_携带称呼推热更新帧(self, update_env):
        conns = [_FakeConn("dev-b3")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            await _bind(client, "dev-b3", "设备C")
            conns[0].websocket.frames.clear()
            resp, _ = await _update(client, {"device_id": "dev-b3", "bot_name": "小九"})
            assert resp.status == 200
            frames = [json.loads(f) for f in conns[0].websocket.frames]
            bot_frames = [f for f in frames if f.get("type") == "bot_name"]
            assert len(bot_frames) == 1
            assert bot_frames[0]["bot_name"] == "小九"
            assert "pinyin" in bot_frames[0]
            assert bot_frames[0]["session_id"] == "sess-u"
        finally:
            await client.close()

    async def test_称呼非法值400(self, update_env):
        client = make_client(USER_A)
        await client.start_server()
        try:
            await _bind(client, "dev-b4", "设备D")
            for bad in ["x" * 33, 123]:
                resp, body = await _update(client, {"device_id": "dev-b4", "bot_name": bad})
                assert resp.status == 400 and body["ok"] is False
        finally:
            await client.close()


class TestUpdateOwnership:
    async def test_不能改他人设备(self, update_env):
        a = make_client(USER_A)
        b = make_client(USER_B)
        await a.start_server()
        await b.start_server()
        try:
            await _bind(a, "dev-o1", "A的设备")
            resp, body = await _update(b, {"device_id": "dev-o1", "device_name": "被篡改"})
            assert resp.status == 400 and body["ok"] is False
            assert (await _list(a))[0]["device_name"] == "A的设备"
        finally:
            await a.close()
            await b.close()

    async def test_设备不存在400(self, update_env):
        client = make_client(USER_A)
        await client.start_server()
        try:
            resp, body = await _update(client, {"device_id": "none", "device_name": "x"})
            assert resp.status == 400 and body["ok"] is False
        finally:
            await client.close()
