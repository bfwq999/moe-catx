# -*- coding: utf-8 -*-
"""AC-1/6/7/9/10 派生单测：移动端睡眠语义端点的统一响应体与真实下发编排。

单测隔离设备连接（mock），但场景资源一律取磁盘真实文件；真实三端链路的
判定由 tests/it/test_sleep_real_three_end.py（IT-12）承载，不以本文件冒充。
"""
import asyncio
import json
import os
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

import core.api.sleep_app_handler as mod
from core.api.sleep_app_handler import SleepAppHandler

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REAL_SCENE_DIR = os.path.join(SERVER_ROOT, "data", "sleep", "rain")
BASE_URL = "http://10.0.2.2:8003/xiaozhi/sleep/download"


def _request(user_id=1, body=None):
    req = MagicMock()
    req.get = MagicMock(return_value=user_id)
    req.json = AsyncMock(return_value=body or {})
    return req


def _conn(playing=False):
    client = MagicMock()
    client.is_ready = AsyncMock(return_value=True)
    return SimpleNamespace(
        device_id="dev1",
        mcp_client=client,
        sleep_state={"scene_id": "rain", "state": "playing" if playing else "stopped"},
        sleep_music_pump=None,
    )


@pytest.fixture
def handler(monkeypatch):
    h = SleepAppHandler({}, None)
    monkeypatch.setattr(h, "_get_sleep_base_url", lambda: BASE_URL)
    monkeypatch.setattr(h, "_resolve_scene_dir", lambda sid: (REAL_SCENE_DIR, {"id": sid}))
    monkeypatch.setattr(h, "_load_index", lambda: {"assets": [
        {"id": "rain", "pack": "sleep_rain.sltp"},
        {"id": "fireplace", "pack": "sleep_fireplace.sltp"},
    ]})
    monkeypatch.setattr(h, "_stop_local_pump", AsyncMock())
    monkeypatch.setattr(h, "_pump_guard", AsyncMock())
    monkeypatch.setattr(mod, "SleepMusicPump", lambda *a, **k: MagicMock())
    monkeypatch.setattr(mod, "call_mcp_tool", AsyncMock(return_value={"accepted": True}))
    monkeypatch.setattr(mod, "send_xiaozhi", AsyncMock())
    monkeypatch.setattr(mod, "push_to_user", AsyncMock(return_value=1))
    monkeypatch.setattr(mod, "_TIMER_TASKS", {})
    monkeypatch.setattr(mod, "_SELECTED_THEME", {})
    return h


def _parse(resp):
    return json.loads(resp.text)


@pytest.mark.asyncio
async def test_AC_1_play_returns_unified_body_and_real_downlink(handler, monkeypatch):
    """起播返回统一响应体，且真实调用 MCP 下发并带主题包容器直链。"""
    conn = _conn()
    monkeypatch.setattr(handler, "_resolve_default_device",
                        AsyncMock(return_value=(None, {"device_id": "dev1"}, conn)))
    resp = await handler.handle_app_play(_request(body={"playing": True, "noise": "rain"}))
    body = _parse(resp)
    assert resp.status == 200
    assert isinstance(body["ok"], bool) and body["ok"] is True
    assert body["code"] == "OK" and isinstance(body["message"], str)
    assert body["data"]["state"] == "playing" and body["data"]["scene_id"] == "rain"
    args = mod.call_mcp_tool.await_args.args
    assert args[2] == "self.sleep.start"
    assert args[3]["theme_pack_url"].endswith("/rain/sleep_rain.sltp")
    assert conn.sleep_state["state"] == "playing"


@pytest.mark.asyncio
async def test_AC_7_without_login_returns_401_unified_body(handler):
    """无登录态真实 401，且不下发任何设备消息。"""
    resp = await handler.handle_app_play(_request(user_id=None, body={"playing": True}))
    body = _parse(resp)
    assert resp.status == 401
    assert body == {"ok": False, "code": "UNAUTHORIZED", "message": body["message"]}
    mod.call_mcp_tool.assert_not_awaited()


@pytest.mark.asyncio
async def test_AC_6_device_offline_returns_real_error_code(handler, monkeypatch):
    """设备离线如实返回失败码，不伪造成功、不改播放状态。"""
    monkeypatch.setattr(handler, "_resolve_default_device",
                        AsyncMock(return_value=("DEVICE_OFFLINE", {"device_name": "测试设备"}, None)))
    resp = await handler.handle_app_play(_request(body={"playing": True}))
    body = _parse(resp)
    assert body["ok"] is False and body["code"] == "DEVICE_OFFLINE"
    mod.call_mcp_tool.assert_not_awaited()


@pytest.mark.asyncio
async def test_AC_9_theme_three_states(handler, monkeypatch):
    """未播放不自动下发；播放中改主题自动下发；起播随调下发所选主题。"""
    stopped = _conn(playing=False)
    monkeypatch.setattr(handler, "_resolve_default_device",
                        AsyncMock(return_value=(None, {}, stopped)))
    resp = await handler.handle_app_theme(_request(body={"theme": "fireplace"}))
    assert _parse(resp)["data"] == {"theme": "fireplace", "auto_pushed": False, "playing": False}
    mod.send_xiaozhi.assert_not_awaited()

    playing = _conn(playing=True)
    monkeypatch.setattr(handler, "_resolve_default_device",
                        AsyncMock(return_value=(None, {}, playing)))
    resp = await handler.handle_app_theme(_request(body={"theme": "fireplace"}))
    assert _parse(resp)["data"]["auto_pushed"] is True
    mod.send_xiaozhi.assert_awaited_once()
    assert mod.send_xiaozhi.await_args.args[1].endswith("/fireplace/sleep_fireplace.sltp")

    # AC-24（20261110_sleep-playback-controls）：播放中重复 play 幂等不重起播，
    # 故「起播随调下发所选主题」改由停止态起播验证。
    # 20261112_sleep-switch-effective（F-9/AC-13 / server-api §1.10，pack≡scene）：
    # 主题=场景单维度，起播用真实形状 {playing}（无 noise）跟随最近选择，
    # 主题包直链恒与 manifest 场景同 id；显式 noise 分支由
    # test_sleep_playback_controls.py 的 20261112 显式用例单列覆盖。
    playing.sleep_state["state"] = "stopped"
    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["data"]["theme"] == "fireplace"
    args = mod.call_mcp_tool.await_args.args
    assert args[3]["theme_pack_url"].endswith("/fireplace/sleep_fireplace.sltp")
    assert args[3]["url"].endswith("/fireplace/manifest.json")


@pytest.mark.asyncio
async def test_AC_10_timer_is_server_side_and_fires_stop(handler, monkeypatch):
    """定时由服务端计时：创建任务、返回真实剩余秒数，到点真实下发 stop。"""
    conn = _conn(playing=True)
    monkeypatch.setattr(handler, "_resolve_default_device",
                        AsyncMock(return_value=(None, {}, conn)))
    slept = AsyncMock()
    monkeypatch.setattr(mod, "_sleep", slept)

    resp = await handler.handle_app_timer(_request(body={"minutes": 1}))
    body = _parse(resp)["data"]
    assert body == {"minutes": 1, "remain": 60}
    assert (1, "dev1") in mod._TIMER_TASKS

    task = mod._TIMER_TASKS[(1, "dev1")]
    await task  # asyncio.sleep 被打桩，立即到点
    slept.assert_awaited_once_with(60)
    assert conn.sleep_state["state"] == "stopped" and conn.sleep_state["reason"] == "timer"
    assert any(a.args[2] == "self.sleep.stop" for a in mod.call_mcp_tool.await_args_list)


@pytest.mark.asyncio
async def test_AC_10_invalid_minutes_rejected(handler):
    resp = await handler.handle_app_timer(_request(body={"minutes": 0}))
    assert _parse(resp)["code"] == "INVALID_PARAM"
    assert mod._TIMER_TASKS == {}
