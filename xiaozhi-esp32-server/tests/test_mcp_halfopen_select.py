# -*- coding: utf-8 -*-
"""半开连接选择加固（2026-11-14）：MCP 调用超时未回执 ⇒ 连接标记为可疑，
select_device_connection 在 require_mcp 时跳过可疑连接，避免每次请求都傻等
30s 直至超时、移动端整屏只读。

覆盖：
  ① mark_suspect ⇒ is_suspect 为真；resolve_call_result（收到回执）⇒ 解除可疑；
  ② select_device_connection(require_mcp=True) 倒序优先时，跳过可疑连接、选中存活连接；
  ③ 全部连接均可疑 ⇒ 返回 None（交由调用方快速失败，而非 30s 挂死）；
  ④ 回归：ready 且未可疑的连接仍可被正常选中。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_mcp_halfopen_select.py -v
"""

from types import SimpleNamespace

from core.api.base_handler import BaseHandler
from core.providers.tools.device_mcp import MCPClient


def _make_mcp_client(ready=True):
    c = MCPClient()
    c.ready = ready
    return c


def _make_conn(device_id, mcp_client, open_=True):
    return SimpleNamespace(
        device_id=device_id,
        websocket=SimpleNamespace(open=open_),
        mcp_client=mcp_client,
    )


def _make_ws_server(connections):
    # websocket_server 的连接索引结构：_connections_lock + _connections。
    return SimpleNamespace(
        _connections_lock=__import__("asyncio").Lock(),
        _connections=connections,
    )


async def test_suspect_marks_and_clears_on_resolve():
    c = _make_mcp_client()
    await c.mark_suspect(0.2)
    assert await c.is_suspect() is True
    # 收到任意回执 ⇒ 连接存活，解除可疑（半开已证伪）。
    await c.resolve_call_result(999, {"ok": True})
    assert await c.is_suspect() is False


async def test_select_skips_suspect_connection():
    handler = BaseHandler({})
    dead = _make_mcp_client()
    await dead.mark_suspect(120)
    conn_dead = _make_conn("dev-A", dead)
    live = _make_mcp_client()
    conn_live = _make_conn("dev-A", live)
    # 倒序优先：conn_dead 更新（在前），conn_live 较旧（在后）；
    # 选连接应跳过可疑的 dead，选中存活的 live。
    ws = _make_ws_server([conn_dead, conn_live])
    chosen = await handler.select_device_connection(ws, "dev-A", require_mcp=True)
    assert chosen is conn_live


async def test_select_returns_none_when_all_suspect():
    handler = BaseHandler({})
    dead = _make_mcp_client()
    await dead.mark_suspect(120)
    conn_dead = _make_conn("dev-A", dead)
    ws = _make_ws_server([conn_dead])
    chosen = await handler.select_device_connection(ws, "dev-A", require_mcp=True)
    assert chosen is None


async def test_select_still_picks_ready_nonsuspect_connection():
    handler = BaseHandler({})
    live = _make_mcp_client()
    conn_live = _make_conn("dev-A", live)
    ws = _make_ws_server([conn_live])
    chosen = await handler.select_device_connection(ws, "dev-A", require_mcp=True)
    assert chosen is conn_live
