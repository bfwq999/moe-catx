# -*- coding: utf-8 -*-
"""IT-14（IP-14）集成测试：用户主动暂停意图的端到端服务端链路（20261127_sync-sleep-pause）。

真实依赖：真实 SleepAppHandler + 真实通知处理函数 + 真实响应体构造；设备边界以记录型
AsyncMock 固定（MCP 回包 / app WS 推送），验证「下发 → 设备态 → 上报门禁 → 泵联动」
闭环，不桩掉 handler 与通知处理任一环节。QEMU 固件运行观测属人工 UAT，不并入本类结论。
"""
import json
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

import core.api.sleep_app_handler as mod
import core.providers.tools.device_mcp.mcp_handler as report_mod
from core.api.sleep_app_handler import SleepAppHandler


def _notification(state, reason):
    return {"jsonrpc": "2.0", "method": "notifications/sleep-state-changed",
            "params": {"state": state, "scene_id": "rain", "reason": reason}}


@pytest.fixture
def env(monkeypatch):
    monkeypatch.setattr(mod, "call_mcp_tool", AsyncMock())
    monkeypatch.setattr(mod, "push_to_user", AsyncMock())
    monkeypatch.setattr(report_mod, "push_to_bound_users", AsyncMock())
    client = MagicMock()
    client.is_ready = AsyncMock(return_value=True)
    conn = SimpleNamespace(
        device_id="it-pause-dev-0001", mcp_client=client,
        sleep_state={"scene_id": "rain", "state": "playing", "reason": "start"},
        sleep_music_pump=MagicMock(), logger=MagicMock(),
    )
    return SleepAppHandler({}, None), conn


class TestSleepPauseSyncIT:
    @pytest.mark.asyncio
    async def test_IT14_AC1_pause_chain_order_and_user_state(self, env, monkeypatch):
        """AC-1 / ① 暂停：设备 pause → 泵 pause → 推帧；设备上报 paused/pause 写入用户暂停态。

        设备侧表盘停帧与音频 duck 由 QEMU 运行观测复核（人工 UAT），本用例断服务端接收口径。
        """
        handler, conn = env
        events = []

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

        await report_mod._handle_sleep_state_changed_notification(conn, _notification("paused", "pause"))
        assert conn.sleep_state["state"] == "paused"
        assert conn.sleep_state["reason"] == "pause"

    @pytest.mark.asyncio
    async def test_IT14_device_auto_resume_cannot_override_user_pause(self, env):
        """② 用户暂停期间设备迟到 playing/resume 上报不覆盖暂停态、不拉泵、不推播放帧。"""
        handler, conn = env
        await handler._pause(conn, 1)
        await report_mod._handle_sleep_state_changed_notification(conn, _notification("paused", "pause"))

        await report_mod._handle_sleep_state_changed_notification(conn, _notification("playing", "resume"))

        assert conn.sleep_state["state"] == "paused"
        assert conn.sleep_state["reason"] == "pause"
        conn.sleep_music_pump.resume.assert_not_called()
        report_mod.push_to_bound_users.assert_not_awaited()

    @pytest.mark.asyncio
    async def test_IT14_resume_chain_order(self, env, monkeypatch):
        """③ 恢复：用户主动恢复后设备 resume → 泵续播 → 推帧，设备后续上报通行。"""
        handler, conn = env
        await handler._pause(conn, 1)
        events = []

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
        await report_mod._handle_sleep_state_changed_notification(conn, _notification("playing", "resume"))
        assert conn.sleep_state["state"] == "playing"

    @pytest.mark.asyncio
    async def test_IT14_idempotency_and_legacy_degradation(self, env):
        """④ 重复指令幂等；旧设备无 MCP 时退化为服务端单独联动、不报错。"""
        handler, conn = env
        await handler._pause(conn, 1)
        await handler._pause(conn, 1)
        assert mod.call_mcp_tool.await_count == 1
        await handler._resume(conn, 1)
        await handler._resume(conn, 1)
        assert mod.call_mcp_tool.await_count == 2
        conn.mcp_client = None
        await handler._pause(conn, 1)
        assert conn.sleep_state["state"] == "paused"
