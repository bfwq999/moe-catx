# -*- coding: utf-8 -*-
"""IP-18（断言①④⑤ · bind/update 段）：唤醒词 AC-131/132/135（20261118_wakenet-switch）。

真调 DeviceService.bind_device/update_device + DeviceHandler.handle_bind/handle_update/
_push_wake_word_to_live（经 aiohttp TestClient 走真实 HTTP 链路，动态端口），连临时
SQLite 真库；WS 在线连接以帧记录替身承载。锁定口径：bind/update 携带清单内 wake_word
落库并回显 wake_word+wake_word_text；空串清空回 NULL；缺省不变；清单外/非字符串拒绝
（零新增码）；WS 热更新帧形态 {type:wake_word,wake_word,text,session_id}（清空回默认词）；
缺省不推送。
运行：cd xiaozhi-esp32-server && pytest tests/test_device_wake_word.py -v
"""
import json

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

import core.user.device as device_mod
from core.user.device_handler import DeviceHandler
from core.wake_words import DEFAULT_WAKE_WORD, WAKE_WORDS

USER_A = 1
USER_B = 2
HEADERS = {"Authorization": "Bearer test-token"}  # 形态占位；鉴权由实例桩替换

ALT_MODEL = "wn9_hilexin"  # 清单内非默认词
ALT_TEXT = "嗨乐鑫"


class _FakeWebSocket:
    def __init__(self):
        self.frames = []

    async def send(self, text):
        self.frames.append(text)


class _FakeConn:
    def __init__(self, device_id: str, session_id: str = "sess-1"):
        self.device_id = device_id
        self.session_id = session_id
        self.websocket = _FakeWebSocket()


class _FakeWsServer:
    def __init__(self, conns):
        self._connections = conns


@pytest.fixture
def wake_env(session_factory, monkeypatch):
    sm = session_factory
    monkeypatch.setattr(device_mod, "get_session", lambda: sm())
    return sm


def make_client(user_id: int, conns=None) -> TestClient:
    ws_server = _FakeWsServer(conns or [])
    handler = DeviceHandler(config={}, websocket_server=ws_server)
    handler._current_user_id = lambda request, uid=user_id: uid
    app = web.Application()
    app.router.add_post("/xiaozhi/device/bind", handler.handle_bind)
    app.router.add_post("/xiaozhi/device/update", handler.handle_update)
    app.router.add_get("/xiaozhi/device/list", handler.handle_list)
    return TestClient(TestServer(app))


async def _bind(client, device_id, device_name, **extra):
    body = {"device_id": device_id, "device_name": device_name, **extra}
    resp = await client.post("/xiaozhi/device/bind", json=body, headers=HEADERS)
    return resp, await resp.json()


async def _update(client, device_id, **extra):
    body = {"device_id": device_id, **extra}
    resp = await client.post("/xiaozhi/device/update", json=body, headers=HEADERS)
    return resp, await resp.json()


async def _list_devices(client):
    resp = await client.get("/xiaozhi/device/list", headers=HEADERS)
    assert resp.status == 200
    body = await resp.json()
    assert body["ok"] is True
    return body["data"]["devices"]


# ---------------------------------------------------------------------------
# AC-132：bind/update 枚举校验与回显
# ---------------------------------------------------------------------------
class TestWakeWord_AC132:
    async def test_AC132_bind_carries_wake_word_and_echoes(self, wake_env):
        """携带清单内词绑定 → 落库；响应体与设备列表回显 wake_word+wake_word_text。"""
        conns = [_FakeConn("dev-wake1")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-wake1", "设备A", wake_word=ALT_MODEL)
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["device"]["wake_word"] == ALT_MODEL
            assert body["data"]["device"]["wake_word_text"] == ALT_TEXT
            devices = await _list_devices(client)
            assert devices[0]["wake_word"] == ALT_MODEL
            assert devices[0]["wake_word_text"] == ALT_TEXT
        finally:
            await client.close()

    async def test_AC132_force_rebind_three_states(self, wake_env):
        """force 抢绑三态：携带清单内词 → 写入；空串 → NULL；缺省 → 新建 NULL。"""
        base = make_client(USER_A)
        other = make_client(USER_B)
        await base.start_server()
        await other.start_server()
        try:
            resp, body = await _bind(base, "dev-r1", "设备1", wake_word=ALT_MODEL)
            assert resp.status == 200 and body["ok"] is True

            # 同账号重复绑定仍被拒绝（既有 CHK-1 冻结口径）
            resp, body = await _bind(base, "dev-r1", "设备1", wake_word=ALT_MODEL)
            assert resp.status == 400
            assert body["message"] == "该设备已绑定在当前账号下"

            # B 缺省抢绑：新行为 NULL = 默认词口径
            resp, body = await _bind(other, "dev-r1", "B的设备", force=True)
            assert resp.status == 200 and body["data"]["device"]["wake_word"] is None

            # A 设词，B 携空串抢绑：新行为 NULL（空串 = 清空回默认）
            resp, body = await _bind(base, "dev-r2", "设备2", wake_word=ALT_MODEL)
            assert resp.status == 200
            resp, body = await _bind(other, "dev-r2", "B的设备2", force=True,
                                     wake_word="")
            assert resp.status == 200
            assert body["data"]["device"]["wake_word"] is None

            # A 携带清单内词抢回：写入
            resp, body = await _bind(base, "dev-r2", "A的设备2", force=True,
                                     wake_word="wn9_xiaoaitongxue")
            assert resp.status == 200
            assert body["data"]["device"]["wake_word"] == "wn9_xiaoaitongxue"
            assert body["data"]["device"]["wake_word_text"] == "小爱同学"
        finally:
            await base.close()
            await other.close()

    async def test_AC132_update_three_states(self, wake_env):
        """update：缺省不改 / 携带清单内词更新 / 空串清空回 NULL。"""
        conns = [_FakeConn("dev-u1")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            await _bind(client, "dev-u1", "设备U", wake_word=ALT_MODEL)
            # 缺省（键不存在）→ 不变
            resp, body = await _update(client, "dev-u1", device_name="改名")
            assert resp.status == 200
            assert body["data"]["device"]["wake_word"] == ALT_MODEL
            # 携带另一个清单内词 → 更新
            resp, body = await _update(client, "dev-u1",
                                       wake_word="wn9_nihaomiaoban_tts2")
            assert resp.status == 200
            assert body["data"]["device"]["wake_word"] == "wn9_nihaomiaoban_tts2"
            assert body["data"]["device"]["wake_word_text"] == "你好喵伴"
            # 空串 → 清空回 NULL（默认词）
            resp, body = await _update(client, "dev-u1", wake_word="")
            assert resp.status == 200
            assert body["data"]["device"]["wake_word"] is None
        finally:
            await client.close()

    async def test_AC132_rejects_off_list_and_non_string(self, wake_env):
        """清单外 / 非字符串拒绝：统一响应体 400、零新增码。"""
        client = make_client(USER_A)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-v1", "设备V", wake_word="自定义称呼")
            assert resp.status == 400 and body["ok"] is False
            assert body.get("code") is None

            resp, body = await _bind(client, "dev-v1", "设备V", wake_word=123)
            assert resp.status == 400 and body["ok"] is False

            # 清单内词可过（走首绑成功路径）
            resp, body = await _bind(client, "dev-v1", "设备V", wake_word=ALT_MODEL)
            assert resp.status == 200 and body["ok"] is True

            # update 路径同样拒绝清单外
            resp, body = await _update(client, "dev-v1", wake_word="随便")
            assert resp.status == 400 and body["ok"] is False
        finally:
            await client.close()

    async def test_AC132_trim_applied(self, wake_env):
        """携带值 trim 后落库。"""
        client = make_client(USER_A)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-t1", "设备T",
                                     wake_word=f"  {ALT_MODEL}  ")
            assert resp.status == 200
            assert body["data"]["device"]["wake_word"] == ALT_MODEL
        finally:
            await client.close()


# ---------------------------------------------------------------------------
# AC-135：WS 热更新帧（帧形态 §1.13 冻结：type=wake_word，无 URL）
# ---------------------------------------------------------------------------
class TestWsHotUpdateFrame_AC135:
    async def test_AC135_push_frame_on_set(self, wake_env):
        """bind 设置唤醒词成功 → 该设备在线连接恰收 1 帧：type/wake_word/text/session_id。"""
        conns = [
            _FakeConn("dev-w1", session_id="sess-a"),
            _FakeConn("dev-w1", session_id="sess-b"),
            _FakeConn("dev-other"),
        ]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-w1", "设备W", wake_word=ALT_MODEL)
            assert resp.status == 200 and body["ok"] is True
            hit = [c for c in conns if c.device_id == "dev-w1"]
            assert [len(c.websocket.frames) for c in hit] == [1, 1]
            frame = json.loads(hit[0].websocket.frames[0])
            assert frame["type"] == "wake_word"
            assert frame["wake_word"] == ALT_MODEL
            assert frame["text"] == ALT_TEXT
            assert frame["session_id"] == "sess-a"
            assert "url" not in frame  # 帧不带 URL（设备侧复用 OTA 存值）
            assert all(len(c.websocket.frames) == 0
                       for c in conns if c.device_id != "dev-w1")
        finally:
            await client.close()

    async def test_AC135_no_push_when_absent(self, wake_env):
        """缺省（请求体不含 wake_word 键）→ 零推送。"""
        conns = [_FakeConn("dev-w2")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-w2", "设备W2")
            assert resp.status == 200 and body["ok"] is True
            assert len(conns[0].websocket.frames) == 0
        finally:
            await client.close()

    async def test_AC135_push_clear_frame_resolves_default(self, wake_env):
        """清空语义（wake_word=""）也推送：resolve 落默认词你好小智。"""
        conns = [_FakeConn("dev-w3")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-w3", "设备W3", wake_word="")
            assert resp.status == 200 and body["ok"] is True
            assert len(conns[0].websocket.frames) == 1
            frame = json.loads(conns[0].websocket.frames[0])
            assert frame["type"] == "wake_word"
            assert frame["wake_word"] == DEFAULT_WAKE_WORD
            assert frame["text"] == "你好小智"
        finally:
            await client.close()

    async def test_AC135_update_pushes_frame(self, wake_env):
        """update 携带 wake_word 成功 → 推帧；失败（清单外）→ 零推送。"""
        conns = [_FakeConn("dev-w5")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            await _bind(client, "dev-w5", "设备W5")
            resp, body = await _update(client, "dev-w5", wake_word=ALT_MODEL)
            assert resp.status == 200
            assert len(conns[0].websocket.frames) == 1
            frame = json.loads(conns[0].websocket.frames[0])
            assert frame["wake_word"] == ALT_MODEL

            resp, body = await _update(client, "dev-w5", wake_word="不在清单")
            assert resp.status == 400
            assert len(conns[0].websocket.frames) == 1  # 失败零新增推送
        finally:
            await client.close()

    async def test_AC135_no_push_on_failure(self, wake_env):
        """bind 失败（清单外）→ 零推送。"""
        conns = [_FakeConn("dev-w4")]
        client = make_client(USER_A, conns)
        await client.start_server()
        try:
            resp, body = await _bind(client, "dev-w4", "设备W4", wake_word=123)
            assert resp.status == 400
            assert len(conns[0].websocket.frames) == 0
        finally:
            await client.close()
