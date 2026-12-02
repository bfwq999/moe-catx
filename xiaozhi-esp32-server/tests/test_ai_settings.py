# -*- coding: utf-8 -*-
"""AI 设置五端点集成测试（specs/specs/moecat-ai · IP-1/IP-2/IP-3/IP-7 服务端侧/IP-8）。

六行结构（照 integration-test.md 各 IT 小节，四个用例组一一对应）：

- TestAiSettingsFetchIT（IT-2 · IP-2）
    链路：GET /xiaozhi/ai/settings → 默认设备 → 在线连接 → device.get_volume /
          device.get_brightness / device.get_ambient_light 各 1 次 → 回包文本解析
          （"60" / "100 (default)" / "10,20,30" 格式）→ data:{volume,brightness,rgb:{r,g,b}}
    真实依赖：真实 aiohttp 路由与中间件装配、真实 call_mcp_tool 与 handle_mcp_message
              回包链、真实 DeviceService 读测试库 t_devices、设备连接桩回放已交付回包格式
    断言：三读取工具各恰好 1 次；data 三值等于回包解析值且 rgb 为三通道对象；
          "(default)" 后缀解析正确；任一读取失败 → 整体 SERVER_ERROR 无部分返回；
          非法回包文本 → 失败态且不抛未捕获异常；全程 DB 写调用数 0
    为什么单测抓不到：解析函数单测各自造文本，只有串起来才验证三工具回包有没有被
          逐项解析进同一个 data、部分失败会不会漏出半截响应
    装配同构声明：三工具调用经真实 call_mcp_tool 链路，不在测试里绕过解析层直接构造 data；
          默认设备取数走真实 list_devices（列表扫描按 device_id），设备 id 不写死进 handler 桩

- TestAiSettingsWriteIT（IT-1 · IP-1，并承接 IP-7 服务端侧闭环断言）
    链路：POST /xiaozhi/ai/settings/<x> → 夹紧校验 → 绑定设备取 is_default → 在线连接与
          mcp_client 解析 → device.set_volume|set_brightness|set_ambient_light 工具调用
          （sanitize 键经既有 name_mapping）→ 回包确认值解析 → 统一响应体
    真实依赖：同 IT-2 装配；设备连接桩回放已交付工具的真实回包文本格式（桩内记账设备存储）
    断言：三 set 路径各下发 1 条工具调用且参数与请求体（夹紧后）对应；成功响应 data 的
          确认值等于设备回包值且形状为 TBL-4.F-2~F-4；设备离线返回 SERVER_ERROR 且下发数 0
          无排队；全程 DB 写调用数 0；连续两次设置各自独立完成且末次响应为末次确认值
    为什么单测抓不到：handler 单测可桩掉设备查询与连接解析，各端绿但「默认设备解析出的 id
          与下发目标是否同一个」「回包确认值有没有被原样透传」只有串起来才知道
    装配同构声明：断言跨「用户上下文 → 设备连接索引」维度；只读库不拍平成单条硬编码记录；
          夹紧断言以实际下发的工具参数为准

- TestAiSettingsEndpointGuardIT（IT-3 · IP-3）
    链路：请求体校验（缺参 / 类型非法 / 越界 / 非枚举 language）→ 拒绝且工具调用数 0；
          鉴权失败 → UNAUTHORIZED；方言骨架受理 → 回显且无设备调用
    真实依赖：同 IT-1 装配 + 鉴权中间件（conftest patch_token 测试令牌）
    断言：缺参返回 INVALID_PARAM 且下发数 0；v=-1/v=101 夹紧为 0/100 后下发；
          非枚举 language 返回 INVALID_PARAM 且无设备调用、无写入；无令牌返回 UNAUTHORIZED；
          语言合法值经 device.set_language 转发回填确认值；方言端点已删除（20261121 CHK-5）；全程 DB 写调用数 0
    为什么单测抓不到：校验函数单测各自过参数，「拒绝路径会不会漏发工具调用」「骨架端点
          会不会误碰设备」只有串起来才知道
    装配同构声明：校验发生在真实端点内（不直调校验函数）；越界夹紧断言以实际下发的
          工具参数为准，不以请求体为准

- TestZeroStorageReplayIT（IT-8 · IP-8）
    链路：移动端首次进屏取值 → 服务端「进程重启」（等价清空全部进程内状态）→ 移动端
          重进屏取值 → 服务端再次按需拉取 → 移动端再次得到设备真值
    真实依赖：真实服务端重放（全新 handler/app/连接/客户端，不复用重启前对象）、
          真实设备连接桩、真实 handler 装配
    断言：重启前 data 三值等于设备桩真值；重启后新增表 / 列 / 迁移数均为 0（静态断言）；
          重启后无任何本地状态被读取（模块级状态缓存扫描 0 + 设备真值变更后取到新值）；
          重进屏后聚合取值恰好重走一次三工具调用；设备离线时重启后取值为失败态
    为什么单测抓不到：「重启后还能拿到值」跨进程生命周期，任何单进程单测都无法覆盖
    装配同构声明：断言跨「进程生命周期 / 连接重新登记」维度，真实清空进程内状态并重走
          取值流程，不复用重启前的连接对象或缓存对象

设备桩只回放已交付设备端工具的真实回包文本格式（embedded2 xiaozhi_app.cc 已交付实现：
get_volume→"60"；get_brightness→"100" 或 "100 (default)"；get_ambient_light→"10,20,30"
或 "0,0,0 (default)"；set 同构，回实际生效值），不桩掉被测模块。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_ai_settings.py -q
"""

import asyncio
import hashlib
import json
import os
from types import SimpleNamespace
from unittest.mock import MagicMock

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

from core.user import device as device_mod
from core.user import models as user_models
from core.providers.tools.device_mcp import MCPClient
from core.providers.tools.device_mcp import mcp_handler as mcp_handler_module
from core.providers.tools.device_mcp.mcp_handler import handle_mcp_message

# 被测模块（T1 测试先行：实现前 import 失败即红证据）
from core.api.ai_settings_handler import AiSettingsHandler
from core.api import ai_settings_handler as ai_settings_handler_module
from core.providers.tools.device_mcp import ai_settings_fetch

# conftest patch_device_service 在 fixture 期才替换 DeviceService；
# 模块导入期捕获真实类，测试内还原（默认设备取数走真实 list_devices 读测试库）。
_REAL_DEVICE_SERVICE = device_mod.DeviceService

USER_ID = 1  # conftest patch_token 固定 {"sub": "1"}


# ---------------------------------------------------------------------------
# 契约 fixture：已交付设备端六工具（embedded2 xiaozhi_app.cc RegisterMcpTools）
# ---------------------------------------------------------------------------
def _tool(name, description, properties=None):
    return {
        "name": name,
        "description": description,
        "inputSchema": {
            "type": "object",
            "properties": properties or {},
            "required": [],
        },
    }


DEVICE_TOOLS = [
    _tool("device.get_volume", "获取设备扬声器当前音量（0-100）"),
    _tool(
        "device.set_volume",
        "设置设备扬声器音量（0-100）",
        {"volume": {"type": "integer"}},
    ),
    _tool(
        "device.set_language",
        "设置设备聊天输出语言（zh/en，写入 NVS 并回执确认值）",
        {"language": {"type": "string"}},
    ),
    _tool("device.get_brightness", "获取设备屏幕亮度当前真值（0-100）"),
    _tool(
        "device.set_brightness",
        "设置设备屏幕亮度（0-100 整数）",
        {"brightness": {"type": "integer"}},
    ),
    _tool("device.get_ambient_light", "获取设备氛围灯当前真值（r,g,b 各 0-255）"),
    _tool(
        "device.set_ambient_light",
        "设置设备氛围灯颜色（r/g/b 各 0-255）",
        {"r": {"type": "integer"}, "g": {"type": "integer"}, "b": {"type": "integer"}},
    ),
]


class DeviceSettingsStub:
    """设备设置桩：桩内记账设备存储（IP-7），按已交付固件回包文本格式回放。

    回放格式照 embedded2 已交付实现（xiaozhi_app.cc）：
      get_volume        → 纯整数十进制文本（无 default 标注）
      get_brightness    → 整数十进制文本；未显式设置时带 " (default)" 后缀
      get_ambient_light → "r,g,b"；未显式设置时带 " (default)" 后缀
      set_volume / set_brightness → 写入后的实际值整数十进制文本
      set_ambient_light → "r,g,b"（三通道整体）
    注入面：fail_tools（isError 回执）/ mute_tools（不应答）/ override_receipts
    （整回执覆盖，含缺 text、非法文本），均不改被测模块。
    """

    VOLUME_DEFAULT = 60
    BRIGHTNESS_DEFAULT = 100
    RGB_DEFAULT = (0, 0, 0)

    def __init__(self, volume=60, brightness=100, rgb=(10, 20, 30)):
        self.volume = volume
        self.brightness = brightness
        self.rgb = tuple(rgb)
        self.language = None  # 20261121：device.set_language 写入状态（NVS 模拟）
        self._brightness_set = False
        self._rgb_set = False
        self.calls = []  # [(原始工具名, arguments dict)] —— 下发记账
        self.fail_tools = set()
        self.mute_tools = set()
        self.override_receipts = {}

    def configure(self, volume=None, brightness=None, rgb=None):
        """模拟设备侧曾被显式设置（影响 get 回包的 "(default)" 标注），不记调用。"""
        if volume is not None:
            self.volume = volume
        if brightness is not None:
            self.brightness = brightness
            self._brightness_set = True
        if rgb is not None:
            self.rgb = tuple(rgb)
            self._rgb_set = True

    def handle(self, name, args):
        """按已交付工具语义记账并回放回执；None 表示设备不应答（超时场景）。"""
        self.calls.append((name, dict(args)))
        if name in self.mute_tools:
            return None
        if name in self.fail_tools:
            return {"content": [{"type": "text", "text": "设备端执行失败"}], "isError": True}
        if name in self.override_receipts:
            return self.override_receipts[name]

        if name == "device.get_volume":
            return self._text_receipt(str(self.volume))
        if name == "device.set_volume":
            self.volume = max(0, min(100, int(args.get("volume"))))
            return self._text_receipt(str(self.volume))
        if name == "device.get_brightness":
            text = str(self.brightness) + ("" if self._brightness_set else " (default)")
            return self._text_receipt(text)
        if name == "device.set_brightness":
            self.brightness = max(0, min(100, int(args.get("brightness"))))
            self._brightness_set = True
            return self._text_receipt(str(self.brightness))
        if name == "device.get_ambient_light":
            r, g, b = self.rgb
            text = f"{r},{g},{b}" + ("" if self._rgb_set else " (default)")
            return self._text_receipt(text)
        if name == "device.set_ambient_light":
            self.rgb = (
                max(0, min(255, int(args.get("r")))),
                max(0, min(255, int(args.get("g")))),
                max(0, min(255, int(args.get("b")))),
            )
            self._rgb_set = True
            r, g, b = self.rgb
            return self._text_receipt(f"{r},{g},{b}")
        if name == "device.set_language":
            # 20261121：设备端校验 zh/en 后写 NVS 并回执确认值（embedded2-api §1.25）
            self.language = str(args.get("language"))
            return self._text_receipt(self.language)
        raise AssertionError(f"设备桩收到未登记的工具调用: {name}")

    @staticmethod
    def _text_receipt(text):
        return {"content": [{"type": "text", "text": text}], "isError": False}


class _ReplayingWebSocket:
    """桩 WebSocket：捕获服务端下发帧，并经真实 handle_mcp_message 回放设备回执。"""

    def __init__(self, conn, mcp_client, stub):
        self.sent = []
        self._conn = conn
        self._client = mcp_client
        self.stub = stub

    async def send(self, message):
        self.sent.append(message)
        payload = json.loads(message)
        inner = payload.get("payload") or {}
        if inner.get("method") != "tools/call":
            return
        name = inner["params"]["name"]
        args = inner["params"].get("arguments") or {}
        receipt = self.stub.handle(name, args)
        if receipt is None:
            return
        await handle_mcp_message(
            self._conn, self._client, {"jsonrpc": "2.0", "id": inner["id"], "result": receipt}
        )


class _FakeWsServer:
    """ws_server 桩：与生产同构的连接索引（列表扫描按 device_id + 锁）。"""

    def __init__(self, conns):
        self._connections = list(conns)
        self._connections_lock = asyncio.Lock()


async def _make_device_conn(stub, device_id):
    client = MCPClient()
    for tool in DEVICE_TOOLS:
        await client.add_tool(tool)
    await client.set_ready(True)
    conn = SimpleNamespace(features={"mcp": True}, device_id=device_id)
    conn.mcp_client = client
    conn.websocket = _ReplayingWebSocket(conn, client, stub)
    return conn


def _sent_tools_call_frames(conn):
    frames = []
    for message in conn.websocket.sent:
        msg = json.loads(message)
        if msg.get("type") == "mcp" and msg["payload"].get("method") == "tools/call":
            frames.append(msg)
    return frames


def _conn_of(harness, device_id):
    """按 device_id 从连接索引取连接桩（与生产同构的列表扫描口径）。"""
    return next(c for c in harness.ws._connections if c.device_id == device_id)


# ---------------------------------------------------------------------------
# 装配：真实 aiohttp app（中间件 + 5 路由）+ 真实 DeviceService 读测试库 + 设备桩
# ---------------------------------------------------------------------------
def _make_app(handler):
    """与生产同构：统一鉴权中间件 + handler 五端点路由（http_server.py 同款注册面）。"""
    from core.api.auth_middleware import create_auth_middleware

    app = web.Application(middlewares=[create_auth_middleware(handler.config)])
    app.add_routes(
        [
            web.get("/xiaozhi/ai/settings", handler.handle_get_settings),
            web.post("/xiaozhi/ai/settings/volume", handler.handle_set_volume),
            web.post("/xiaozhi/ai/settings/brightness", handler.handle_set_brightness),
            web.post("/xiaozhi/ai/settings/rgb", handler.handle_set_rgb),
            web.post("/xiaozhi/ai/settings/language", handler.handle_set_language),
            web.get("/xiaozhi/ai/languages", handler.handle_get_languages),
        ]
    )
    return app


def _seed_device(session_factory, user_id, device_id, is_default):
    """幂等播种绑定设备行（同测试内多次装配不重复插入；写真实测试库 t_devices）。"""
    with session_factory() as session:
        existing = (
            session.query(user_models.Device)
            .filter(user_models.Device.device_id == device_id)
            .first()
        )
        if existing is not None:
            existing.is_default = is_default
            session.commit()
            return
        session.add(
            user_models.Device(
                user_id=user_id,
                device_id=device_id,
                device_name=f"设备-{device_id}",
                is_default=is_default,
            )
        )
        session.commit()


async def _build_harness(session_factory, monkeypatch, devices=()):
    """装配一次与生产同构的 handler + 设备桩 + DB 写计数器。

    devices: [(device_id, is_default)] —— 预置绑定设备行（真实写测试库 t_devices，
    不拍平成 handler 桩）；默认设备解析与连接索引由真实范式执行。
    """
    # DB 接线：device 模块还原真实 DeviceService 并指向测试库；commit 计数 = DB 写计数
    db_writes = {"commits": 0}
    mcp_sessions = MagicMock()  # 工具调用路径的 get_session 计数（须恒 0）

    def counting_get_session():
        session = session_factory()
        orig_commit = session.commit

        def counting_commit():
            db_writes["commits"] += 1
            return orig_commit()

        session.commit = counting_commit
        return session

    monkeypatch.setattr(device_mod, "get_session", counting_get_session)
    monkeypatch.setattr(device_mod, "DeviceService", _REAL_DEVICE_SERVICE)
    monkeypatch.setattr(mcp_handler_module, "get_session", mcp_sessions)

    for device_id, is_default in devices:
        _seed_device(session_factory, USER_ID, device_id, is_default)

    stubs = {}
    conns = []
    for device_id, is_default in devices:
        if device_id == "dev1":
            stub = DeviceSettingsStub()  # 默认设备真值：60 / 100(default) / 10,20,30
        else:
            stub = DeviceSettingsStub(volume=7, brightness=8, rgb=(9, 9, 9))
        conns.append(await _make_device_conn(stub, device_id=device_id))
        stubs[device_id] = stub

    ws = _FakeWsServer(conns)
    handler = AiSettingsHandler({"server": {}}, websocket_server=ws)
    app = _make_app(handler)
    return SimpleNamespace(
        app=app,
        handler=handler,
        ws=ws,
        stubs=stubs,
        db_writes=db_writes,
        mcp_sessions=mcp_sessions,
    )


async def _request(app, method, path, json_body=None, token="tok"):
    """起真实 TestServer 发一次请求，返回 (状态码, JSON 体)。"""
    server = TestServer(app)
    client = TestClient(server)
    await client.start_server()
    try:
        headers = {"Authorization": f"Bearer {token}"} if token else {}
        resp = await client.request(method, path, json=json_body, headers=headers)
        try:
            body = await resp.json()
        except Exception:
            body = None
        return resp.status, body
    finally:
        await client.close()


@pytest.fixture
async def harness(session_factory, monkeypatch, patch_device_service, patch_sessions):
    """标准装配：两台绑定设备（dev2 非默认 / dev1 默认），各自独立设备桩。"""
    return await _build_harness(
        session_factory, monkeypatch, devices=[("dev2", False), ("dev1", True)]
    )


def _assert_no_db_writes(harness):
    """IT 各组「全程 DB 写调用数 0」断言单点：commit 计数 + 工具路径 get_session 计数。"""
    assert harness.db_writes["commits"] == 0
    assert harness.mcp_sessions.call_count == 0


# ===========================================================================
# IT-2 · TestAiSettingsFetchIT（IP-2 · AC-18 / AC-21 / AC-17 / AC-22）
# ===========================================================================
class TestRealReceiptParseUnit:
    """真实固件回执文本解析单测（IT-9 真实链路前置回归，缺陷驱动补测）。

    格式口径 = xiaozhi-esp32-embedded2 真机交付实现（xiaozhi_app.cc / mcp_tool.cc）：
    整型回执为纯整数或整数 + " (default)" 尾注；氛围灯 set 回执追加
    " (light=applied|held:session|no-lamp|failed)" 硬件生效状态尾注（数值本体在前）；
    设备侧失败回执为中文纯文本（非 isError），须解析失败转 SERVER_ERROR、不造值。
    """

    def test_volume_plain_integer(self):
        assert ai_settings_fetch._parse_int_text("60", label="音量") == 60

    def test_brightness_default_annotation(self):
        assert ai_settings_fetch._parse_int_text("100 (default)", label="亮度") == 100

    def test_rgb_plain_and_default_annotation(self):
        assert ai_settings_fetch._parse_rgb_text("10,20,30") == (10, 20, 30)
        assert ai_settings_fetch._parse_rgb_text("10,20,30 (default)") == (10, 20, 30)

    def test_rgb_set_receipt_light_annotation(self):
        """真实固件 set_ambient_light 回执："r,g,b (light=…)" —— 数值本体须被解析。"""
        assert ai_settings_fetch._parse_rgb_text("30,60,90 (light=applied)") == (30, 60, 90)
        assert ai_settings_fetch._parse_rgb_text("0,0,0 (light=no-lamp)") == (0, 0, 0)
        assert ai_settings_fetch._parse_rgb_text("5,6,7 (light=held:session)") == (5, 6, 7)

    def test_error_receipts_fail_not_fabricated(self):
        """设备侧失败回执（纯中文文本）⇒ ValueError → 上层转失败态，不得造值。"""
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_int_text("codec 未就绪", label="音量")
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_int_text("非法亮度值（须为 0-100 整数），原亮度保持", label="亮度")
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_rgb_text("氛围灯持久化失败，原值保持")

    def test_out_of_range_and_shape_rejected(self):
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_int_text("101", label="音量")
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_rgb_text("256,0,0")
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_rgb_text("1,2")
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_int_text("", label="音量")
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_rgb_text(None)

    def test_annotation_only_suffix_is_stripped_not_parsed_as_value(self):
        """尾注剥离只作用于尾部一组 "(…)"；正文含括号的非法文本仍拒绝。"""
        with pytest.raises(ValueError):
            ai_settings_fetch._parse_int_text("(default) 60", label="音量")


class TestAiSettingsFetchIT:
    async def test_AC18_get_aggregates_three_get_tools_once_each(self, harness):
        """断言①②：三读取工具各恰好 1 次，data 三值等于回包解析值、rgb 三通道对象。"""
        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")

        assert status == 200
        assert body["ok"] is True
        # data 形状 = TBL-4.F-1+ language（20261121：聚合响应并入设备上报语言，CHK-2/CHK-6）
        assert set(body["data"].keys()) == {"volume", "brightness", "rgb", "language"}
        assert body["data"]["volume"] == 60
        assert body["data"]["brightness"] == 100
        assert body["data"]["rgb"] == {"r": 10, "g": 20, "b": 30}

        # 三读取工具各恰好 1 次（下发给默认设备 dev1 的桩）
        stub = harness.stubs["dev1"]
        assert [name for name, _ in stub.calls] == [
            "device.get_volume",
            "device.get_brightness",
            "device.get_ambient_light",
        ]
        frames = _sent_tools_call_frames(_conn_of(harness, "dev1"))
        assert len(frames) == 3
        for frame in frames:
            assert frame["type"] == "mcp"
            assert frame["payload"]["jsonrpc"] == "2.0"
            assert frame["payload"]["params"]["arguments"] == {}

        # 非默认设备桩零调用（默认设备解析出的 id 与下发目标同一个，IP-7 装配同构）
        assert harness.stubs["dev2"].calls == []
        _assert_no_db_writes(harness)

    async def test_AC18_plain_and_default_suffix_receipts_both_parse(self, harness):
        """断言③：含 " (default)" 后缀与纯文本两种已交付回包格式都解析正确。"""
        # 初态未显式设置：brightness 回 "100 (default)"、ambient 回 "10,20,30"
        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")
        assert body["data"]["brightness"] == 100
        assert body["data"]["rgb"] == {"r": 10, "g": 20, "b": 30}

        # 设备侧曾显式设置：回纯文本 "88" / "1,2,3"（无后缀）
        harness.stubs["dev1"].configure(brightness=88, rgb=(1, 2, 3))
        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")
        assert status == 200 and body["ok"] is True
        assert body["data"]["brightness"] == 88
        assert body["data"]["rgb"] == {"r": 1, "g": 2, "b": 3}
        _assert_no_db_writes(harness)

    async def test_AC23_partial_read_failure_returns_server_error_no_partial_data(
        self, harness
    ):
        """断言④：任一读取失败 → 整体 SERVER_ERROR、无部分返回、不造缺项值。"""
        harness.stubs["dev1"].fail_tools.add("device.get_ambient_light")

        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")

        assert status == 200
        assert body["ok"] is False
        assert body["code"] == "SERVER_ERROR"
        assert body["message"] == "设备离线或不可达"
        assert "data" not in body  # 无部分返回：前两项已读到也不漏出半截响应
        # 失败前两次读取已发生，但整体失败、不排队不重试
        assert [n for n, _ in harness.stubs["dev1"].calls].count("device.get_volume") == 1
        _assert_no_db_writes(harness)

    @pytest.mark.parametrize(
        "receipt",
        [
            {"content": [{"type": "text", "text": "abc"}], "isError": False},
            {"content": [{"type": "text"}], "isError": False},
            {"content": [], "isError": False},
        ],
    )
    async def test_AC17_bad_receipt_text_returns_server_error(self, harness, receipt):
        """断言⑤：回包非法文本（非整数 / 缺 text）→ 失败态且不抛未捕获异常、不造值。"""
        harness.stubs["dev1"].override_receipts["device.get_volume"] = receipt

        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")

        assert status == 200
        assert body["ok"] is False
        assert body["code"] == "SERVER_ERROR"
        assert "data" not in body
        _assert_no_db_writes(harness)

    async def test_AC22_zero_state_server_restart_still_fetches_device_truth(
        self, session_factory, monkeypatch
    ):
        """IT-8 断言④前置（聚合侧）：三工具各 1 次后无任何服务端本地状态参与。"""
        harness = await _build_harness(
            session_factory, monkeypatch, devices=[("dev1", True)]
        )
        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")
        assert body["ok"] is True
        _assert_no_db_writes(harness)
        # 模块级零状态：不得存在以设备为键的状态缓存（静态扫描，非空 dict/list/set）
        for module in (ai_settings_fetch, ai_settings_handler_module):
            caches = [
                name
                for name, val in vars(module).items()
                if not name.startswith("_")
                and isinstance(val, (dict, list, set))
                and not isinstance(val, type)
            ]
            assert caches == [], f"{module.__name__} 存在模块级可变状态: {caches}"


# ===========================================================================
# IT-1 · TestAiSettingsWriteIT（IP-1 · AC-1 / AC-3 / AC-4 / AC-6 / AC-7 / AC-20；
#        并承接 IP-7 服务端侧三端闭环断言）
# ===========================================================================
class TestAiSettingsWriteIT:
    async def test_AC1_IP7_set_volume_chain_tool_arg_storage_and_confirmation_align(
        self, harness
    ):
        """断言①（音量路径）+ IP-7①：请求 v == 工具参数 == 桩内设备存储 == 响应确认值。"""
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 45}
        )

        assert status == 200
        assert body["ok"] is True
        assert body["data"] == {"volume": 45}  # TBL-4.F-2 设备确认值
        stub = harness.stubs["dev1"]
        assert stub.calls == [("device.set_volume", {"volume": 45})]
        assert stub.volume == 45  # 设备端存储已写入（桩内记账）
        assert harness.stubs["dev2"].calls == []
        _assert_no_db_writes(harness)

    async def test_AC4_IP7_set_brightness_chain_confirmed_value(self, harness):
        """断言①（亮度路径）：请求 v == 工具参数 == 设备存储 == 响应确认值。"""
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/brightness", {"v": 70}
        )

        assert status == 200
        assert body["ok"] is True
        assert body["data"] == {"brightness": 70}  # TBL-4.F-3
        stub = harness.stubs["dev1"]
        assert stub.calls == [("device.set_brightness", {"brightness": 70})]
        assert stub.brightness == 70
        _assert_no_db_writes(harness)

    async def test_AC7_IP7_set_rgb_chain_three_channels_as_one_whole(self, harness):
        """断言①（rgb 路径）：三通道整体一次调用，确认值为三元组整体。"""
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/rgb", {"r": 10, "g": 20, "b": 30}
        )

        assert status == 200
        assert body["ok"] is True
        assert body["data"] == {"rgb": {"r": 10, "g": 20, "b": 30}}  # TBL-4.F-4
        stub = harness.stubs["dev1"]
        assert stub.calls == [("device.set_ambient_light", {"r": 10, "g": 20, "b": 30})]
        assert stub.rgb == (10, 20, 30)
        _assert_no_db_writes(harness)

    async def test_AC15_write_then_read_back_via_get_tools_equals_written(self, harness):
        """AC-15（本组件读回验证段）：三值写入后经 device.get_* 读回，值与写入一致。

        设备端持久化与冷启动恢复的取证归独立组件批 1 host 测试（spec.md F-6 归属注记）；
        本组件按其验证手段「本组件 IT 经 device.get_* 工具读回断言」消费契约——
        写入 → 聚合读取工具读回 → 三值等于写入值，证明真源写在设备侧。
        """
        for path, body in (
            ("/xiaozhi/ai/settings/volume", {"v": 33}),
            ("/xiaozhi/ai/settings/brightness", {"v": 77}),
            ("/xiaozhi/ai/settings/rgb", {"r": 1, "g": 2, "b": 3}),
        ):
            status, body_resp = await _request(harness.app, "POST", path, body)
            assert status == 200 and body_resp["ok"] is True

        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")
        assert status == 200
        assert body["ok"] is True
        # 读回（device.get_volume / get_brightness / get_ambient_light）等于最后写入值
        assert body["data"]["volume"] == 33
        assert body["data"]["brightness"] == 77
        assert body["data"]["rgb"] == {"r": 1, "g": 2, "b": 3}
        # 读回走的也是设备端存储（桩内记账），服务端零缓存（TBL-2）
        stub = harness.stubs["dev1"]
        assert stub.volume == 33 and stub.brightness == 77 and stub.rgb == (1, 2, 3)
        _assert_no_db_writes(harness)

    async def test_AC3_offline_returns_server_error_no_dispatch_no_queue(self, harness):
        """断言③：设备离线 → SERVER_ERROR 失败态、下发数 0、不排队不重试不造值。"""
        harness.ws._connections = []  # 设备离线：连接索引清空

        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 30}
        )

        assert status == 200
        assert body["ok"] is False
        assert body["code"] == "SERVER_ERROR"
        assert body["message"] == "设备离线或不可达"
        assert "data" not in body
        assert harness.stubs["dev1"].calls == []  # 下发数 0

        # 不排队不重试：应答返回后静置事件循环，仍无任何补发
        for _ in range(10):
            await asyncio.sleep(0)
        assert harness.stubs["dev1"].calls == []
        assert harness.stubs["dev1"].volume == 60  # 设备端状态不变（三端状态均不变）
        _assert_no_db_writes(harness)

    async def test_AC3_no_default_device_bound_only_returns_server_error(
        self, session_factory, monkeypatch
    ):
        """无默认设备（仅绑非默认设备）→ SERVER_ERROR 失败态、零下发。"""
        harness = await _build_harness(
            session_factory, monkeypatch, devices=[("dev9", False)]
        )
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 30}
        )
        assert status == 200
        assert body["ok"] is False
        assert body["code"] == "SERVER_ERROR"
        assert body["message"] == "设备离线或不可达"
        assert harness.stubs["dev9"].calls == []
        _assert_no_db_writes(harness)

    async def test_AC20_two_consecutive_sets_converge_to_last_confirmed(self, harness):
        """断言⑤：连续两次设置各自独立完成，末次响应为末次设备确认值。"""
        status1, body1 = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 20}
        )
        status2, body2 = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 80}
        )

        assert body1["data"] == {"volume": 20}
        assert body2["data"] == {"volume": 80}
        stub = harness.stubs["dev1"]
        assert [args for _, args in stub.calls] == [{"volume": 20}, {"volume": 80}]
        assert stub.volume == 80  # 设备真值 = 最后一次写入
        _assert_no_db_writes(harness)

    async def test_AC16_set_path_zero_db_writes(self, harness):
        """断言④：三 set 路径全程 DB 写调用数 0（零存储红线）。"""
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 10})
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/brightness", {"v": 20})
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/rgb", {"r": 1, "g": 2, "b": 3})
        _assert_no_db_writes(harness)
        # 服务端不得留存：桩内设备真值变化后，服务端无任何表/列/迁移增量（静态核对见 IT-8）


# ===========================================================================
# IT-3 · TestAiSettingsEndpointGuardIT（IP-3 · AC-6 / AC-10 / AC-12 / AC-16）
# ===========================================================================
class TestAiSettingsEndpointGuardIT:
    @pytest.mark.parametrize(
        "path,body",
        [
            ("/xiaozhi/ai/settings/volume", {}),
            ("/xiaozhi/ai/settings/volume", {"other": 1}),
            ("/xiaozhi/ai/settings/brightness", {}),
            ("/xiaozhi/ai/settings/rgb", {"r": 1, "g": 2}),  # 缺 b（三通道缺一不可）
            ("/xiaozhi/ai/settings/language", {}),  # 缺 language
        ],
    )
    async def test_AC6_missing_param_invalid_param_zero_dispatch(self, harness, path, body):
        """断言①：缺参 → INVALID_PARAM 且下发数 0。"""
        status, body_resp = await _request(harness.app, "POST", path, body)

        assert status == 200
        assert body_resp["ok"] is False
        assert body_resp["code"] == "INVALID_PARAM"
        assert all(len(stub.calls) == 0 for stub in harness.stubs.values())
        _assert_no_db_writes(harness)

    @pytest.mark.parametrize(
        "path,body",
        [
            ("/xiaozhi/ai/settings/volume", {"v": "abc"}),
            ("/xiaozhi/ai/settings/volume", {"v": None}),
            ("/xiaozhi/ai/settings/volume", {"v": True}),
            ("/xiaozhi/ai/settings/brightness", {"v": [50]}),
            ("/xiaozhi/ai/settings/rgb", {"r": "10", "g": 20, "b": 30}),
            ("/xiaozhi/ai/settings/language", {"language": 123}),
        ],
    )
    async def test_AC6_type_error_invalid_param_zero_dispatch(self, harness, path, body):
        """断言①补充：类型非法 → INVALID_PARAM 且下发数 0。"""
        status, body_resp = await _request(harness.app, "POST", path, body)

        assert body_resp["ok"] is False
        assert body_resp["code"] == "INVALID_PARAM"
        assert all(len(stub.calls) == 0 for stub in harness.stubs.values())
        _assert_no_db_writes(harness)

    @pytest.mark.parametrize(
        "path,body,expected_arg",
        [
            ("/xiaozhi/ai/settings/volume", {"v": -1}, {"volume": 0}),
            ("/xiaozhi/ai/settings/volume", {"v": 101}, {"volume": 100}),
            ("/xiaozhi/ai/settings/volume", {"v": 0}, {"volume": 0}),
            ("/xiaozhi/ai/settings/volume", {"v": 100}, {"volume": 100}),
            ("/xiaozhi/ai/settings/brightness", {"v": -1}, {"brightness": 0}),
            ("/xiaozhi/ai/settings/brightness", {"v": 101}, {"brightness": 100}),
            (
                "/xiaozhi/ai/settings/rgb",
                {"r": -5, "g": 300, "b": 128},
                {"r": 0, "g": 255, "b": 128},
            ),
        ],
    )
    async def test_AC6_out_of_range_clamped_before_dispatch(self, harness, path, body, expected_arg):
        """断言②：v=-1/v=101 夹紧为 0/100 后下发（以实际下发的工具参数为准）。"""
        status, body_resp = await _request(harness.app, "POST", path, body)

        assert status == 200
        assert body_resp["ok"] is True
        stub = harness.stubs["dev1"]
        assert len(stub.calls) == 1
        assert stub.calls[0][1] == expected_arg  # 实际下发参数 = 夹紧后值
        _assert_no_db_writes(harness)

    @pytest.mark.parametrize("bad_language", ["korean", "NORMAL", "", "zh ", "fr"])
    async def test_AC12_non_enum_language_rejected_no_device_call(self, harness, bad_language):
        """断言③：非清单 language → INVALID_PARAM、无设备调用、无写入（AC-12）。"""
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/language", {"language": bad_language}
        )

        assert status == 200
        assert body["ok"] is False
        assert body["code"] == "INVALID_PARAM"
        assert all(len(stub.calls) == 0 for stub in harness.stubs.values())
        _assert_no_db_writes(harness)

    async def test_AC12_missing_token_unauthorized_zero_dispatch(self, harness):
        """断言④：无令牌 → 401 UNAUTHORIZED（中间件短路），不进 handler、零下发。"""
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 30}, token=None
        )

        assert status == 401
        assert body["ok"] is False
        assert body["code"] == "UNAUTHORIZED"
        assert all(len(stub.calls) == 0 for stub in harness.stubs.values())
        _assert_no_db_writes(harness)

    @pytest.mark.parametrize("language", ["zh", "en"])
    async def test_AC10_valid_language_dispatches_set_language_and_echoes_confirmed(self, harness, language):
        """断言⑤（20261121 改写）：合法 language → device.set_language 转发 1 次、确认值回填 data（AC-10）。"""
        status, body = await _request(
            harness.app, "POST", "/xiaozhi/ai/settings/language", {"language": language}
        )

        assert status == 200
        assert body["ok"] is True
        assert body["data"] == {"language": language}  # 确认值回填（非受理回显）
        stub = harness.stubs["dev1"]
        assert len(stub.calls) == 1
        assert stub.calls[0][1] == {"language": language}  # 下发载荷 = 所选语言
        assert stub.language == language  # 设备端 NVS 写入（桩内模拟）
        _assert_no_db_writes(harness)

    async def test_AC139_language_catalog_has_zh_en_three_fields(self, harness):
        """AC-139 前置（T47）：语言清单端点返回两项三字段（id/name/icon），零端上硬编码。"""
        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/languages", None)
        assert status == 200
        assert body["ok"] is True
        langs = body["data"]["languages"]
        assert [item["id"] for item in langs] == ["zh", "en"]
        for item in langs:
            assert set(item.keys()) == {"id", "name", "icon"}
            assert isinstance(item["name"], str) and item["name"]
            assert isinstance(item["icon"], str) and item["icon"]

    async def test_AC16_guard_rejections_zero_db_writes(self, harness):
        """断言⑥：拒绝路径全程 DB 写调用数 0。"""
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/volume", {})
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": "x"})
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/language", {"language": "xx"})
        await _request(harness.app, "POST", "/xiaozhi/ai/settings/volume", {"v": 30}, token=None)
        _assert_no_db_writes(harness)


# ===========================================================================
# IT-8 · TestZeroStorageReplayIT（IP-8 · AC-16 / AC-22）
# ===========================================================================
def _static_zero_storage_snapshot():
    """静态零存储快照：迁移文件清单 / ORM 元数据表 / schema.sql 内容摘要。"""
    server_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    migrations_dir = os.path.join(server_root, "sql", "migrations")
    schema_path = os.path.join(server_root, "sql", "schema.sql")
    with open(schema_path, "rb") as f:
        schema_sha = hashlib.sha256(f.read()).hexdigest()
    return {
        "migrations": sorted(os.listdir(migrations_dir)),
        "tables": sorted(user_models.Base.metadata.tables.keys()),
        "schema_sha": schema_sha,
    }


def _module_cache_scan(module):
    """模块级状态缓存扫描：非空可变全局（dict/list/set）即视为状态缓存候选。"""
    return [
        name
        for name, val in vars(module).items()
        if not name.startswith("_")
        and isinstance(val, (dict, list, set))
        and not isinstance(val, type)
    ]


class TestZeroStorageReplayIT:
    async def test_AC22_restart_replay_refetches_device_truth_without_local_state(
        self, session_factory, monkeypatch
    ):
        """IT-8 断言①③④：重启前后取值均来自设备真值；重启后无本地状态被读取，
        聚合取值恰好重走一次三工具调用。"""
        # ── 第一次进屏（重启前）：data 三值 = 设备桩真值 ──
        harness1 = await _build_harness(
            session_factory, monkeypatch, devices=[("dev1", True)]
        )
        status, body1 = await _request(harness1.app, "GET", "/xiaozhi/ai/settings")
        assert body1["ok"] is True
        assert body1["data"] == {"volume": 60, "brightness": 100, "rgb": {"r": 10, "g": 20, "b": 30}, "language": None}
        calls_after_first = len(harness1.stubs["dev1"].calls)
        assert calls_after_first == 3

        snapshot_before = _static_zero_storage_snapshot()

        # ── 服务端「进程重启」：全部进程内状态清空，不复用任何重启前对象 ──
        del harness1  # 丢弃旧 handler/app/连接/MCPClient
        stub = DeviceSettingsStub()  # 同一台物理设备：真值仍在设备端
        # 设备侧在服务端重启期间发生变化（P-3 场景）：重启后必须取到新真值而非旧值
        stub.configure(volume=25, brightness=66, rgb=(3, 4, 5))
        harness2 = await _build_harness_with_stub(session_factory, monkeypatch, stub)

        snapshot_after = _static_zero_storage_snapshot()

        # ── 重进屏：按需拉取重走，取到设备新真值 ──
        status, body2 = await _request(harness2.app, "GET", "/xiaozhi/ai/settings")

        assert status == 200
        assert body2["ok"] is True
        assert body2["data"] == {"volume": 25, "brightness": 66, "rgb": {"r": 3, "g": 4, "b": 5}, "language": None}
        # 断言④：聚合取值恰好重走一次三工具调用（新桩全新记账）
        assert [n for n, _ in stub.calls] == [
            "device.get_volume",
            "device.get_brightness",
            "device.get_ambient_light",
        ]
        # 断言②：重启后服务端新增表 / 列 / 迁移数均为 0（静态断言）
        assert snapshot_after["migrations"] == snapshot_before["migrations"]
        assert snapshot_after["tables"] == snapshot_before["tables"]
        assert snapshot_after["schema_sha"] == snapshot_before["schema_sha"]
        # 断言③：无本地状态被读取 —— 新旧模块均无模块级状态缓存
        for module in (ai_settings_fetch, ai_settings_handler_module):
            assert _module_cache_scan(module) == []
        _assert_no_db_writes(harness2)

    async def test_AC22_offline_after_restart_returns_failure_state(
        self, session_factory, monkeypatch
    ):
        """IT-8 断言⑤：设备离线时重启后取值为失败态（未知态来源），不返回旧值。"""
        harness1 = await _build_harness(
            session_factory, monkeypatch, devices=[("dev1", True)]
        )
        _, body1 = await _request(harness1.app, "GET", "/xiaozhi/ai/settings")
        assert body1["ok"] is True

        del harness1
        stub = DeviceSettingsStub()  # 设备真值仍在，但重启后未重新登记连接
        harness2 = await _build_harness_with_stub(
            session_factory, monkeypatch, stub, with_connection=False
        )

        status, body2 = await _request(harness2.app, "GET", "/xiaozhi/ai/settings")

        assert status == 200
        assert body2["ok"] is False
        assert body2["code"] == "SERVER_ERROR"
        assert body2["message"] == "设备离线或不可达"
        assert "data" not in body2  # 不以旧值/0 冒充（未知态来源）
        assert stub.calls == []

    async def test_AC16_no_new_tables_columns_migrations_after_feature(self):
        """IT-8 断言②独立核对：本特性零 DB 演进（静态断言，AC-16 判据）。

        - sql/migrations 全为既有文件（与 git HEAD 差异为零由全量回归保障）；
        - ORM 元数据不含 AI 设置相关新表；
        - 模型无新增设置状态列（t_devices 的 current_* 先例不沿用）。
        """
        snapshot = _static_zero_storage_snapshot()
        assert all("ai" not in name.lower() for name in snapshot["migrations"])
        assert all("ai" not in name.lower() for name in snapshot["tables"])
        device_columns = {c.name for c in user_models.Device.__table__.columns}
        assert not any("volume" in c or "brightness" in c or "ambient" in c for c in device_columns)


# ---------------------------------------------------------------------------
# 辅助：带指定设备桩的重放装配（IT-8 专用；连接/客户端/handler 全新）
# ---------------------------------------------------------------------------
async def _build_harness_with_stub(
    session_factory, monkeypatch, stub, with_connection=True
):
    db_writes = {"commits": 0}
    mcp_sessions = MagicMock()

    def counting_get_session():
        session = session_factory()
        orig_commit = session.commit

        def counting_commit():
            db_writes["commits"] += 1
            return orig_commit()

        session.commit = counting_commit
        return session

    monkeypatch.setattr(device_mod, "get_session", counting_get_session)
    monkeypatch.setattr(device_mod, "DeviceService", _REAL_DEVICE_SERVICE)
    monkeypatch.setattr(mcp_handler_module, "get_session", mcp_sessions)
    _seed_device(session_factory, USER_ID, "dev1", True)

    conns = [await _make_device_conn(stub, "dev1")] if with_connection else []
    ws = _FakeWsServer(conns)
    handler = AiSettingsHandler({"server": {}}, websocket_server=ws)
    return SimpleNamespace(
        app=_make_app(handler),
        handler=handler,
        ws=ws,
        stubs={"dev1": stub},
        db_writes=db_writes,
        mcp_sessions=mcp_sessions,
    )


# ---------------------------------------------------------------------------
# 回归（2026-11-12「设备在线但 AI 界面只读」缺陷）：同 device_id 陈旧连接加固
# ---------------------------------------------------------------------------

class TestStaleConnectionGuard:
    """陈旧连接加固三断言（BaseHandler.select_device_connection + 超时自愈）。

    缺陷背景：设备重连后，旧连接因服务端 ping_timeout=None（保活不判死）+
    link_idle_timeout 兜底，可在 _connections 残留数分钟；原 next() 首匹配选中
    半死连接 → MCP 工具调用 30s 超时 → 服务端 SERVER_ERROR → 移动端整屏只读。
    """

    async def test_closed_stale_conn_skipped_picks_fresh_conn(self, harness):
        """已确认关闭的旧连接被跳过：旧 dev1 连接 open=False，应选中后登记的新连接。"""
        stale_conn = next(c for c in harness.ws._connections if c.device_id == "dev1")
        stale_conn.websocket.open = False  # legacy API 已关闭标志（实例属性注入）
        fresh_stub = DeviceSettingsStub(volume=11, brightness=22, rgb=(33, 44, 55))
        fresh_conn = await _make_device_conn(fresh_stub, "dev1")
        harness.ws._connections.append(fresh_conn)

        conn, mcp_client = await harness.handler._resolve_default_conn(USER_ID)

        assert conn is fresh_conn
        assert mcp_client is fresh_conn.mcp_client

    async def test_two_alive_conns_picks_newest(self, harness):
        """两条存活连接：连接索引按握手顺序追加，应选最新建立的（末位）连接。"""
        old_conn = next(c for c in harness.ws._connections if c.device_id == "dev1")
        new_stub = DeviceSettingsStub(volume=1, brightness=2, rgb=(3, 4, 5))
        new_conn = await _make_device_conn(new_stub, "dev1")
        harness.ws._connections.append(new_conn)

        conn, _ = await harness.handler._resolve_default_conn(USER_ID)

        assert conn is not old_conn
        assert conn is new_conn

    async def test_mcp_timeout_heals_suspect_connection(self, harness, monkeypatch):
        """聚合取值 MCP 超时 → SERVER_ERROR 失败态 + 后台自愈关断可疑连接。"""

        async def timeout_fetch(conn, mcp_client, **kwargs):
            raise TimeoutError("工具调用请求超时")

        monkeypatch.setattr(ai_settings_handler_module, "fetch_device_settings", timeout_fetch)
        closed = []

        async def fake_close():
            closed.append(True)

        dev1_conn = next(c for c in harness.ws._connections if c.device_id == "dev1")
        dev1_conn.websocket.close = fake_close  # 桩注入：记录自愈关断

        status, body = await _request(harness.app, "GET", "/xiaozhi/ai/settings")

        assert status == 200
        assert body["ok"] is False
        assert body["code"] == "SERVER_ERROR"
        await asyncio.sleep(0)  # 让后台自愈任务跑完
        assert closed == [True]


class TestRegisterInvalidatesStaleConn:
    """AC-37：注册同 device_id 新连接时，旧连接被标记可疑（对本链路不可选）。

    缺陷（20261128）：设备重启以同一 device_id 重连，旧连接残留且 ready 粘滞；
    select_device_connection 在新连接 MCP 未就绪时回退选中旧连接 → 30s 超时。
    修复：register_connection 把同 device_id 旧连接 mark_suspect，公共判据跳过它。
    """

    @staticmethod
    def _make_server():
        """绑定生产 register_connection 方法的最小替身（同构连接索引 + logger）。"""
        import core.websocket_server as ws_mod

        srv = SimpleNamespace()
        srv._connections = []
        srv._connections_lock = asyncio.Lock()
        srv.logger = MagicMock()
        srv.logger.bind.return_value = MagicMock()
        # 绑定真实方法（不重写逻辑）
        srv.register_connection = ws_mod.WebSocketServer.register_connection.__get__(srv)
        return srv

    async def test_register_marks_same_device_old_conn_suspect(self):
        """同 device_id 旧连接被标记可疑；新连接自身不被标记。"""
        srv = self._make_server()
        old_conn = await _make_device_conn(DeviceSettingsStub(), "dev-reboot")
        assert await old_conn.mcp_client.is_suspect() is False  # 前置：旧连接原本健康

        new_conn = await _make_device_conn(DeviceSettingsStub(), "dev-reboot")
        await srv.register_connection(old_conn)
        await srv.register_connection(new_conn)  # 触发：同 device_id 重连

        assert await old_conn.mcp_client.is_suspect() is True   # 旧连接不可选
        assert await new_conn.mcp_client.is_suspect() is False  # 新连接不受影响
        assert srv._connections == [old_conn, new_conn]        # 物理索引不变（不删旧）

    async def test_register_other_device_conn_untouched(self):
        """不同 device_id 的连接互相不影响（避免误伤）。"""
        srv = self._make_server()
        conn_a = await _make_device_conn(DeviceSettingsStub(), "dev-a")
        await srv.register_connection(conn_a)

        conn_b = await _make_device_conn(DeviceSettingsStub(), "dev-b")
        await srv.register_connection(conn_b)

        assert await conn_a.mcp_client.is_suspect() is False
        assert await conn_b.mcp_client.is_suspect() is False

    async def test_select_skips_suspect_old_conn_returns_none_when_new_not_ready(self):
        """集成判据：旧连接已 suspect + 新连接未 ready → 选中 None（快速失败态）。"""
        srv = self._make_server()
        old_conn = await _make_device_conn(DeviceSettingsStub(), "dev-reboot")
        await srv.register_connection(old_conn)
        await srv.register_connection(old_conn)  # 同 id 再注册一次 → 旧连接 suspect

        # 新连接未 ready（mcp_client.ready=False）
        new_client = MCPClient()
        for tool in DEVICE_TOOLS:
            await new_client.add_tool(tool)
        # 不 set_ready
        new_conn = SimpleNamespace(
            features={"mcp": True}, device_id="dev-reboot", mcp_client=new_client
        )
        new_conn.websocket = _ReplayingWebSocket(new_conn, new_client, DeviceSettingsStub())
        await srv.register_connection(new_conn)

        handler = AiSettingsHandler({"server": {}}, websocket_server=srv)
        chosen = await handler.select_device_connection(srv, "dev-reboot", require_mcp=True)

        assert chosen is None  # 旧 suspect 跳过、新未 ready 跳过 → 无可用连接
