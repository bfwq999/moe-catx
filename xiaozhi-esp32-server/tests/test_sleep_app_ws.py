# -*- coding: utf-8 -*-
"""AC-5 派生单测：设备 sleep-state-changed 上行经既有 app WS seam 产 sleep 帧。

单测隔离推帧 seam 与连接对象，断言「状态维护 → 产帧 → 泵联动」三步齐全；
真实三端链路判定由 tests/it/test_sleep_real_three_end.py（IT-12）承载，
不以本文件冒充。
"""
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

import core.providers.tools.device_mcp.mcp_handler as mcp

PLAYING = {"params": {"state": "playing", "scene_id": "rain", "reason": "start"}}
STOPPED = {"params": {"state": "stopped", "scene_id": "rain", "reason": "timeout"}}
PAUSED = {"params": {"state": "paused", "scene_id": "rain", "reason": "button"}}


def _conn(device_id="dev1", pump=None):
    return SimpleNamespace(
        device_id=device_id,
        sleep_state={},
        sleep_music_pump=pump,
    )


@pytest.fixture
def push(monkeypatch):
    fn = AsyncMock(return_value=1)
    monkeypatch.setattr(mcp, "push_to_bound_users", fn)
    return fn


@pytest.mark.asyncio
async def test_AC_5_playing_notification_pushes_sleep_frame(push):
    """设备起播上行产帧：n=sleep、deviceId 必带、playing/noise 回填。"""
    conn = _conn()
    await mcp._handle_sleep_state_changed_notification(conn, PLAYING)
    assert push.await_count == 1
    device_id, event, frame = push.await_args.args
    assert device_id == "dev1" and event == "sleep"
    assert frame["deviceId"] == "dev1"
    assert frame["playing"] is True and frame["noise"] == "rain"
    assert conn.sleep_state == {"scene_id": "rain", "state": "playing", "reason": "start"}


@pytest.mark.asyncio
async def test_AC_5_stopped_without_pump_still_pushes(push):
    """无音乐泵时不得短路推送（原实现 pump is None 直接 return）。"""
    conn = _conn(pump=None)
    await mcp._handle_sleep_state_changed_notification(conn, STOPPED)
    assert push.await_count == 1
    frame = push.await_args.args[2]
    assert frame["playing"] is False and frame["remain"] == 0
    assert conn.sleep_state["state"] == "stopped"


@pytest.mark.asyncio
async def test_AC_5_paused_pushes_false_and_keeps_pump_linkage(push):
    """暂停帧为 playing=false，且既有停泵联动不被推送改动破坏。"""
    pump = MagicMock()
    conn = _conn(pump=pump)
    await mcp._handle_sleep_state_changed_notification(conn, PAUSED)
    assert push.await_args.args[2]["playing"] is False
    pump.pause.assert_called_once_with()


@pytest.mark.asyncio
async def test_AC_5_invalid_state_does_not_push(push):
    """非法状态既不改连接态也不产帧，避免伪造设备状态。"""
    conn = _conn()
    await mcp._handle_sleep_state_changed_notification(
        conn, {"params": {"state": "unknown", "scene_id": "rain"}}
    )
    assert push.await_count == 0
    assert conn.sleep_state == {}
