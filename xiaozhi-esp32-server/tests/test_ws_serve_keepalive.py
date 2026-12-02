# -*- coding: utf-8 -*-
"""WebSocketServer.start() keepalive 参数防回归单测。

对应缺陷（20261110 byebye 后 ~25s 静默断线）：
    websockets.serve 未显式传 keepalive 参数时，库默认 ping_interval=20 /
    ping_timeout=20 —— 设备端（QEMU / 弱网）在应用切换重载突发期（如 byebye 后
    回 kClock 的皮肤重载）可能丢一次 PONG，20s 判死即以 1011
    "keepalive ping timeout" 静默 abort（仅 DEBUG 日志）。

修复契约：
    start() 必须以 ping_interval=20, ping_timeout=None 调用 websockets.serve ——
    保留保活 PING（链路保温），不因单次 PONG 超时杀连接；死链由 connection.py
    既有 _check_timeout（link_idle_timeout_seconds）兜底。

运行：
    cd xiaozhi-esp32-server
    python -m pytest tests/test_ws_serve_keepalive.py -v
"""
import asyncio
from types import SimpleNamespace
from unittest.mock import MagicMock

import pytest

import core.websocket_server as ws_mod


class _FakeServe:
    """记录 serve() 入参的假 context manager（不监听端口、不触网）。"""

    def __init__(self, captured: dict):
        self._captured = captured

    def __call__(self, handler, host, port, **kwargs):
        self._captured.update(handler=handler, host=host, port=port, kwargs=kwargs)
        return self

    async def __aenter__(self):
        return object()

    async def __aexit__(self, *exc):
        return False


async def test_start_passes_relaxed_keepalive_to_serve(monkeypatch):
    """start() 显式传 ping_interval=20 / ping_timeout=None（缺陷回归判据）。"""
    captured = {}
    monkeypatch.setattr(ws_mod.websockets, "serve", _FakeServe(captured))

    # 轻量替身：start() 只用 config["server"] 与两个回调，绕开重构造依赖。
    fake = SimpleNamespace(
        config={"server": {"ip": "0.0.0.0", "port": 18099}},
        _handle_connection=MagicMock(),
        _http_response=MagicMock(),
    )

    task = asyncio.create_task(ws_mod.WebSocketServer.start(fake))
    try:
        for _ in range(200):
            if captured:
                break
            await asyncio.sleep(0.01)
        assert captured, "serve() 未被调用（start 未进入监听上下文）"

        assert captured["handler"] == fake._handle_connection
        assert captured["host"] == "0.0.0.0"
        assert captured["port"] == 18099
        # 缺陷回归判据：keepalive 参数必须显式存在，且 ping_timeout 放宽为 None。
        assert captured["kwargs"].get("process_request") == fake._http_response
        assert captured["kwargs"].get("ping_interval") == 20
        assert captured["kwargs"].get("ping_timeout") is None
    finally:
        task.cancel()
        with pytest.raises(asyncio.CancelledError):
            await task
