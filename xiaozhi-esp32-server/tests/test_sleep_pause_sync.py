# -*- coding: utf-8 -*-
"""20261127_sync-sleep-pause 单元测试：用户主动暂停意图端到端同步（AC-3/4/5/6 + AC-2 服务端门禁）。

仅验证服务端编排：设备工具下发时序、泵联动、旧设备降级、幂等与设备迟到上报门禁。
不起服务、不占端口、不读写运行库；测试替身只固定设备边界。
"""
import json
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

import core.api.sleep_app_handler as mod
from core.api.sleep_app_handler import SleepAppHandler
import core.providers.tools.device_mcp.mcp_handler as report_mod


def _conn(state="playing"):
    client = MagicMock()
    client.is_ready = AsyncMock(return_value=True)
    pump = MagicMock()
    return SimpleNamespace(
        device_id="pause-dev-0001",
        mcp_client=client,
        sleep_state={"scene_id": "rain", "state": state,
                     "reason": "pause" if state == "paused" else "start"},
        sleep_music_pump=pump,
        logger=MagicMock(),
    )


@pytest.fixture
def handler(monkeypatch):
    monkeypatch.setattr(mod, "call_mcp_tool", AsyncMock())
    monkeypatch.setattr(mod, "push_to_user", AsyncMock())
    return SleepAppHandler({}, None)


@pytest.mark.asyncio
async def test_AC3_pause_dispatches_device_before_pump_and_push(handler, monkeypatch):
    """AC-3：暂停先 await 设备 pause 应答，再停泵与推帧，状态 reason=pause。"""
    events = []
    conn = _conn()

    async def fake_call(*args, **kwargs):
        events.append("device-pause")
        assert args[2] == "self.sleep.pause"

    async def fake_push(*args, **kwargs):
        events.append("push")

    monkeypatch.setattr(mod, "call_mcp_tool", fake_call)
    monkeypatch.setattr(mod, "push_to_user", fake_push)
    conn.sleep_music_pump.pause.side_effect = lambda: events.append("pump-pause")

    result = await handler._pause(conn, 1)

    assert json.loads(result.text)["ok"] is True
    assert events == ["device-pause", "pump-pause", "push"]
    assert conn.sleep_state["state"] == "paused"
    assert conn.sleep_state["reason"] == "pause"


@pytest.mark.asyncio
async def test_AC4_resume_dispatches_device_before_pump_and_push(handler, monkeypatch):
    """AC-4：恢复先 await 设备 resume 应答，再泵续播与推帧。"""
    events = []
    conn = _conn(state="paused")

    async def fake_call(*args, **kwargs):
        events.append("device-resume")
        assert args[2] == "self.sleep.resume"

    async def fake_push(*args, **kwargs):
        events.append("push")

    monkeypatch.setattr(mod, "call_mcp_tool", fake_call)
    monkeypatch.setattr(mod, "push_to_user", fake_push)
    conn.sleep_music_pump.resume.side_effect = lambda: events.append("pump-resume")

    result = await handler._resume(conn, 1)

    assert json.loads(result.text)["ok"] is True
    assert events == ["device-resume", "pump-resume", "push"]
    assert conn.sleep_state["state"] == "playing"
    assert conn.sleep_state["reason"] == "resume"


@pytest.mark.asyncio
async def test_AC5_legacy_device_degrades_without_mcp(handler, monkeypatch):
    """AC-5：旧设备/MCP 不可用时服务端退化为既有仅停泵行为、不报错。"""
    conn = _conn()
    conn.mcp_client = None
    monkeypatch.setattr(mod, "push_to_user", AsyncMock())

    result = await handler._pause(conn, 1)

    assert json.loads(result.text)["ok"] is True
    assert conn.sleep_state["state"] == "paused"
    conn.sleep_music_pump.pause.assert_called_once()
    mod.call_mcp_tool.assert_not_awaited()


@pytest.mark.asyncio
async def test_AC6_repeated_pause_and_resume_are_idempotent(handler):
    """AC-6：重复暂停/恢复不重复下发、不重复起播。"""
    conn = _conn()
    monkeypatch = pytest.MonkeyPatch()
    monkeypatch.setattr(mod, "push_to_user", AsyncMock())
    try:
        await handler._pause(conn, 1)
        await handler._pause(conn, 1)
        assert mod.call_mcp_tool.await_count == 1
        await handler._resume(conn, 1)
        await handler._resume(conn, 1)
        assert mod.call_mcp_tool.await_count == 2
    finally:
        monkeypatch.undo()


@pytest.mark.asyncio
async def test_AC2_device_auto_resume_cannot_override_user_pause(monkeypatch):
    """AC-2：用户暂停期间设备迟到上报 playing/resume 不覆盖暂停态、不拉泵。"""
    conn = _conn(state="paused")
    monkeypatch.setattr(report_mod, "push_to_bound_users", AsyncMock())
    payload = {"jsonrpc": "2.0", "method": "notifications/sleep-state-changed",
               "params": {"state": "playing", "scene_id": "rain", "reason": "resume"}}

    await report_mod._handle_sleep_state_changed_notification(conn, payload)

    assert conn.sleep_state["state"] == "paused"
    assert conn.sleep_state["reason"] == "pause"
    conn.sleep_music_pump.resume.assert_not_called()
