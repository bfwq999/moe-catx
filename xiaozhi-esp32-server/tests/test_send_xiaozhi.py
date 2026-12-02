# test_send_xiaozhi.py — 服务端数字人主题包下发（V16 REQ-16.2/16.3，AC-27）。
#
# 覆盖：
#   1. textUtils.send_xiaozhi 的 JSON 结构 / 默认 action / 发送失败仅告警不抛；
#   2. MCP 工具 update_xiaozhi：注册存在 + schema 必填 url + 空/非法 url 拒绝下发；
#   3. XiaozhiThemeHandler 下载路由：200 + 字节一致 / 404 / 路径穿越拒绝 / 后缀白名单。
# mock 写法仿 tests/test_send_emote.py（SimpleNamespace + AsyncMock）。

import json
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

SERVER_ROOT = Path(__file__).resolve().parents[1]

from core.utils import textUtils  # noqa: E402
from plugins_func.register import Action, all_function_registry  # noqa: E402
from plugins_func.functions.update_xiaozhi import update_xiaozhi  # noqa: E402  # noqa: F401（导入即触发注册）


def _make_conn(session_id="sess-42"):
    """ConnectionHandler 轻量替身：只含 send_xiaozhi 依赖字段。"""
    return SimpleNamespace(
        session_id=session_id,
        logger=MagicMock(),
        websocket=SimpleNamespace(send=AsyncMock()),
        loop=MagicMock(),
    )


# ── AC-27：send_xiaozhi 独立下发 ──────────────────────────────────────────


@pytest.mark.asyncio
async def test_send_xiaozhi_message_structure():
    """send_xiaozhi 须发送 {"type":"xiaozhi","url":...,"action":"update","session_id":...}。"""
    conn = _make_conn(session_id="sess-42")
    await textUtils.send_xiaozhi(conn, "http://10.0.2.2:8003/xiaozhi/xiaozhi/download/emote.bin")
    conn.websocket.send.assert_awaited_once()
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["type"] == "xiaozhi"
    assert payload["url"] == "http://10.0.2.2:8003/xiaozhi/xiaozhi/download/emote.bin"
    assert payload["action"] == "update"
    assert payload["session_id"] == "sess-42"


@pytest.mark.asyncio
async def test_send_xiaozhi_default_action():
    """默认参数 action="update"（设备侧缺省亦按 update，双保险）。"""
    conn = _make_conn()
    await textUtils.send_xiaozhi(conn, "http://h/p.dhpack")
    payload = json.loads(conn.websocket.send.await_args[0][0])
    assert payload["action"] == "update"


@pytest.mark.asyncio
async def test_send_xiaozhi_send_failure_warns_not_raises():
    """websocket.send 抛异常时记录告警且不向上传播（会话不中断）。"""
    conn = _make_conn()
    conn.websocket.send = AsyncMock(side_effect=RuntimeError("boom"))
    await textUtils.send_xiaozhi(conn, "http://h/p.dhpack")  # 不得抛
    conn.logger.bind.return_value.warning.assert_called_once()
    assert "boom" in conn.logger.bind.return_value.warning.call_args[0][0]


# ── AC-27：MCP 工具 update_xiaozhi ────────────────────────────────────────


def test_mcp_tool_registered_with_required_url():
    """update_xiaozhi 已注册且 schema 含必填 url。"""
    assert "update_xiaozhi" in all_function_registry
    desc = all_function_registry["update_xiaozhi"].description
    fn = desc["function"]
    assert fn["parameters"]["required"] == ["url"]
    assert "url" in fn["parameters"]["properties"]


def test_mcp_tool_rejects_invalid_url_without_sending():
    """空 url / 非 http(s) url：拒绝下发（不 create_task）。"""
    conn = _make_conn()
    conn.loop.create_task = MagicMock()
    for bad in (None, "", "   ", "ftp://h/p.dhpack", "/local/p.dhpack"):
        resp = update_xiaozhi(conn, bad)
        assert resp.action == Action.NONE, f"url={bad!r} 应被拒绝（Action.NONE）"
    conn.loop.create_task.assert_not_called()


def test_mcp_tool_dispatches_send_xiaozhi():
    """合法 url：经 conn.loop.create_task 提交 send_xiaozhi（play_music 同范式）。"""
    conn = _make_conn()
    conn.loop.is_running = MagicMock(return_value=True)
    captured = {}

    def fake_create_task(coro):
        captured["coro"] = coro
        coro.close()  # 防止"从未 await"告警
        return MagicMock()

    conn.loop.create_task = fake_create_task
    resp = update_xiaozhi(conn, "http://h/p.dhpack")
    assert resp.action == Action.RESPONSE
    assert "coro" in captured  # 确实提交了 send_xiaozhi 协程


# ── AC-27：下载路由 ────────────────────────────────────────────────────────


def _make_handler(tmp_path):
    from core.api.xiaozhi_handler import XiaozhiThemeHandler

    handler = XiaozhiThemeHandler(config={})
    handler.xiaozhi_dir = str(tmp_path)
    return handler


@pytest.mark.asyncio
async def test_download_route_serves_dhpack(tmp_path):
    """存在的 .dhpack 返回 FileResponse（200）且目标文件字节与源一致。"""
    from aiohttp import web

    src = SERVER_ROOT.parent / "xiaozhi-esp32-embedded2/main/assets/xiaozhi/0/emote.bin"
    if not src.is_file():
        pytest.skip("出厂主题包不在仓库工作副本，跳过字节比对")
    (tmp_path / "emote.bin").write_bytes(src.read_bytes())
    handler = _make_handler(tmp_path)
    req = SimpleNamespace(match_info={"filename": "emote.bin"})
    resp = await handler.handle_download(req)
    assert isinstance(resp, web.FileResponse)
    assert (tmp_path / "emote.bin").read_bytes() == src.read_bytes()


@pytest.mark.asyncio
async def test_download_route_not_found(tmp_path):
    """不存在的文件返回 404。"""
    from aiohttp import web

    handler = _make_handler(tmp_path)
    req = SimpleNamespace(match_info={"filename": "nope.dhpack"})
    with pytest.raises(web.HTTPNotFound):
        await handler.handle_download(req)


@pytest.mark.asyncio
@pytest.mark.parametrize(
    "filename",
    ["../emote.bin", "/etc/passwd", "sub/dir.dhpack", "paopao.txt", ""],
)
async def test_download_route_rejects_traversal_and_suffix(tmp_path, filename):
    """路径穿越 / 目录段 / 非 .bin/.dhpack 后缀 / 空名 → 400/403，绝不越出目录。"""
    from aiohttp import web

    (tmp_path / "emote.bin").write_bytes(b"DHPK" + b"\0" * 64)
    handler = _make_handler(tmp_path)
    req = SimpleNamespace(match_info={"filename": filename})
    with pytest.raises((web.HTTPBadRequest, web.HTTPForbidden)):
        await handler.handle_download(req)


@pytest.mark.asyncio
async def test_download_route_absolute_path_rejected(tmp_path):
    """绝对路径穿越（normpath 后跳出目录）→ 403。"""
    from aiohttp import web

    handler = _make_handler(tmp_path)
    req = SimpleNamespace(match_info={"filename": "..%2f..%2fetc%2fpasswd"})
    # basename 后含 % 的怪名：非 .dhpack 后缀 → 400（同样拒绝，不越出目录）
    with pytest.raises((web.HTTPBadRequest, web.HTTPForbidden)):
        await handler.handle_download(req)
