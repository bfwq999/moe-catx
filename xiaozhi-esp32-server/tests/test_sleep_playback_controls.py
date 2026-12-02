# -*- coding: utf-8 -*-
"""F-8/AC-23~27 派生单测：播放态控制修正（owner 20261110_sleep-playback-controls）。

覆盖暂停（AC-23）/ 恢复（AC-24）/ 播放态白噪与主题切换（AC-25）/ 终止推帧重置
（AC-26）/ 暂停与恢复的边界幂等（IT-13 断言⑥ 的单测侧）。单测隔离设备连接
（mock），场景资源取磁盘真实文件；跨端链路判定由
tests/test_sleep_playback_controls_it.py（IT-13）承载，不以本文件冒充。
"""
import asyncio
import json
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

import core.api.sleep_app_handler as mod
from core.api.sleep_app_handler import SleepAppHandler

SERVER_ROOT = None  # 由 conftest.py 的 sys.path 注入后按 __file__ 推导
import os

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REAL_SCENE_DIR = os.path.join(SERVER_ROOT, "data", "sleep", "rain")
BASE_URL = "http://10.0.2.2:8003/xiaozhi/sleep/download"


def _request(user_id=1, body=None):
    req = MagicMock()
    req.get = MagicMock(return_value=user_id)
    req.json = AsyncMock(return_value=body or {})
    return req


def _pump():
    pump = MagicMock()
    pump.pause = MagicMock()
    pump.resume = MagicMock()
    return pump


def _conn(state="stopped", pump=None, remain_seconds=None):
    client = MagicMock()
    client.is_ready = AsyncMock(return_value=True)
    sleep_state = {"scene_id": "rain", "state": state, "reason": state}
    if remain_seconds is not None:
        sleep_state["remain_seconds"] = remain_seconds
    return SimpleNamespace(
        device_id="dev1",
        mcp_client=client,
        sleep_state=sleep_state,
        sleep_music_pump=pump,
    )


def _playing_conn(pump=None):
    return _conn(state="playing", pump=pump)


def _parse(resp):
    return json.loads(resp.text)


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
    monkeypatch.setattr(mod, "_TIMER_MINUTES", {})
    monkeypatch.setattr(mod, "_TIMER_DEADLINES", {})
    monkeypatch.setattr(mod, "_SELECTED_THEME", {})
    return h


def _bind_device(handler, monkeypatch, conn):
    monkeypatch.setattr(
        handler, "_resolve_default_device",
        AsyncMock(return_value=(None, {"device_id": conn.device_id}, conn)),
    )


def _last_push_payload():
    assert mod.push_to_user.await_count > 0, "应至少推送一帧 sleep"
    return mod.push_to_user.await_args.args[2]


# ---------- AC-23 暂停 ----------

@pytest.mark.asyncio
async def test_AC_23_pause_pauses_pump_keeps_remain_and_cancels_timer(handler, monkeypatch):
    """点暂停：泵 pause()、计时任务取消、state=paused、推 playing=false 且不带 remain。"""
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    monkeypatch.setattr(mod, "_sleep", AsyncMock())

    resp = await handler.handle_app_timer(_request(body={"minutes": 5}))
    assert _parse(resp)["data"]["remain"] == 300
    timer_task = mod._TIMER_TASKS[(1, "dev1")]

    resp = await handler.handle_app_play(_request(body={"playing": False}))
    body = _parse(resp)
    assert resp.status == 200 and body["ok"] is True
    assert body["data"]["state"] == "paused"
    conn.sleep_music_pump.pause.assert_called_once()
    # 计时任务被取消且移出登记表（服务端为唯一计时真源，暂停即挂起计时）
    assert (1, "dev1") not in mod._TIMER_TASKS
    with pytest.raises(asyncio.CancelledError):
        await timer_task
    assert timer_task.cancelled()
    assert conn.sleep_state["state"] == "paused"
    assert conn.sleep_state["scene_id"] == "rain"
    # 暂停帧：playing=false 且不带 remain（未带字段保持原值，AC-17 增量语义）
    payload = _last_push_payload()
    assert payload["playing"] is False
    assert "remain" not in payload


@pytest.mark.asyncio
async def test_AC_23_pause_when_not_playing_is_idempotent(handler, monkeypatch):
    """非播放态（stopped/paused）收到暂停请求：幂等不破坏状态机，不动泵。"""
    pump = _pump()
    conn = _conn(state="stopped", pump=pump)
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_play(_request(body={"playing": False}))
    assert _parse(resp)["ok"] is True
    assert conn.sleep_state["state"] == "stopped"
    pump.pause.assert_not_called()

    paused = _conn(state="paused", pump=pump)
    _bind_device(handler, monkeypatch, paused)
    resp = await handler.handle_app_play(_request(body={"playing": False}))
    assert _parse(resp)["ok"] is True
    assert paused.sleep_state["state"] == "paused"
    pump.pause.assert_not_called()


# ---------- AC-24 恢复 ----------

@pytest.mark.asyncio
async def test_AC_24_resume_continues_same_pump_without_restart(handler, monkeypatch):
    """暂停态点播放：pump.resume() 续播；不重发 self.sleep.start、不重建泵。"""
    pump = _pump()
    conn = _conn(state="paused", pump=pump, remain_seconds=120)
    _bind_device(handler, monkeypatch, conn)

    resp = await handler.handle_app_play(_request(body={"playing": True}))
    body = _parse(resp)
    assert body["ok"] is True and body["data"]["state"] == "playing"
    assert body["data"]["scene_id"] == "rain"
    pump.resume.assert_called_once()
    # 不重发 self.sleep.start（恢复 = 从暂停点续播，DEC-4 A）；
    # 20261127_sync-sleep-pause 新契约：只下发 self.sleep.resume 同步用户恢复意图到设备
    assert [c.args[2] for c in mod.call_mcp_tool.await_args_list] == ["self.sleep.resume"]
    assert conn.sleep_state["state"] == "playing"
    # 恢复帧：playing=true 且不带 remain（剩余保持）
    payload = _last_push_payload()
    assert payload["playing"] is True
    assert "remain" not in payload


@pytest.mark.asyncio
async def test_AC_24_resume_rebuilds_timer_by_remain(handler, monkeypatch):
    """恢复时按剩余秒数重建计时任务：剩余 120s → 到点真实下发 stop。"""
    pump = _pump()
    conn = _conn(state="paused", pump=pump, remain_seconds=120)
    _bind_device(handler, monkeypatch, conn)
    slept = AsyncMock()
    monkeypatch.setattr(mod, "_sleep", slept)

    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["ok"] is True
    timer_task = mod._TIMER_TASKS.get((1, "dev1"))
    assert timer_task is not None, "恢复应按 remain 重建计时任务"
    await timer_task
    slept.assert_awaited_once_with(120)
    assert conn.sleep_state["state"] == "stopped" and conn.sleep_state["reason"] == "timer"


@pytest.mark.asyncio
async def test_AC_24_resume_idempotent_when_already_playing(handler, monkeypatch):
    """播放中重复恢复：幂等不重起播（IT-13 断言⑥）。"""
    pump = _pump()
    conn = _playing_conn(pump=pump)
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["ok"] is True
    conn.sleep_music_pump and pump.resume.assert_not_called()
    mod.call_mcp_tool.assert_not_awaited()
    assert conn.sleep_state["state"] == "playing"


@pytest.mark.asyncio
async def test_AC_24_resume_falls_back_to_start_chain_when_no_pump(handler, monkeypatch):
    """暂停态但无泵（异常残留）：恢复请求沿用既有起播链路兜底。"""
    conn = _conn(state="paused", pump=None)
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_play(_request(body={"playing": True}))
    body = _parse(resp)
    assert body["ok"] is True and body["data"]["state"] == "playing"
    args = mod.call_mcp_tool.await_args.args
    assert args[2] == "self.sleep.start"


# ---------- AC-26 终止真实停止与推帧重置 ----------

@pytest.mark.asyncio
async def test_AC_26_stop_pushes_full_minutes_remain_and_real_stop(handler, monkeypatch):
    """点终止：停泵 + MCP self.sleep.stop + 取消计时 + 推 remain=档位总秒数。"""
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    monkeypatch.setattr(mod, "_sleep", AsyncMock())
    await handler.handle_app_timer(_request(body={"minutes": 5}))

    resp = await handler.handle_app_stop(_request(body={}))
    body = _parse(resp)
    assert body["ok"] is True and body["data"]["state"] == "stopped"
    # 真实停止：MCP self.sleep.stop 真实下发
    args = mod.call_mcp_tool.await_args.args
    assert args[2] == "self.sleep.stop"
    handler._stop_local_pump.assert_awaited_once()
    # 推帧：playing=false 且 remain=当前档位总秒数（AC-6 重置口径，不再清零）
    payload = _last_push_payload()
    assert payload["playing"] is False and payload["remain"] == 300
    assert conn.sleep_state["state"] == "stopped"
    assert (1, "dev1") not in mod._TIMER_TASKS


@pytest.mark.asyncio
async def test_AC_26_stop_without_timer_omits_remain(handler, monkeypatch):
    """未设定时即终止：档位未同步给服务端，推帧缺省不带 remain（移动端保持本地档位总秒数）。"""
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_stop(_request(body={}))
    assert _parse(resp)["ok"] is True
    payload = _last_push_payload()
    assert payload["playing"] is False
    assert "remain" not in payload


@pytest.mark.asyncio
async def test_AC_26_stop_failure_never_fakes_stopped(handler, monkeypatch):
    """设备 MCP 未就绪：终止如实失败，不伪造已停止（状态不动、零推帧）。"""
    conn = _playing_conn(pump=_pump())
    conn.mcp_client.is_ready = AsyncMock(return_value=False)
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_stop(_request(body={}))
    body = _parse(resp)
    assert body["ok"] is False and body["code"] == "DEVICE_NOT_READY"
    assert conn.sleep_state["state"] == "playing"
    mod.push_to_user.assert_not_awaited()


# ---------- 边界穷尽（IT-13 断言⑥ 单测侧） ----------

@pytest.mark.asyncio
async def test_AC_23_pause_endless_playback_without_timer(handler, monkeypatch):
    """持续播放档（minutes=0，无计时任务）暂停：无剩余可记，照常真暂停。"""
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_play(_request(body={"playing": False}))
    assert _parse(resp)["data"]["state"] == "paused"
    conn.sleep_music_pump.pause.assert_called_once()
    assert conn.sleep_state["remain_seconds"] is None
    assert "remain" not in _last_push_payload()


@pytest.mark.asyncio
async def test_AC_24_resume_endless_playback_no_timer_rebuilt(handler, monkeypatch):
    """持续播放档恢复：不重建计时任务（无剩余语义），照常续播。"""
    pump = _pump()
    conn = _conn(state="paused", pump=pump, remain_seconds=None)
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["data"]["state"] == "playing"
    pump.resume.assert_called_once()
    assert (1, "dev1") not in mod._TIMER_TASKS


@pytest.mark.asyncio
async def test_AC_23_AC_24_timer_and_theme_during_pause_keep_state_machine(handler, monkeypatch):
    """暂停期间点定时档 / 改主题：状态机不被破坏（保持 paused；主题只记录不下发）。"""
    pump = _pump()
    conn = _conn(state="paused", pump=pump, remain_seconds=600)
    _bind_device(handler, monkeypatch, conn)
    monkeypatch.setattr(mod, "_sleep", AsyncMock())

    resp = await handler.handle_app_timer(_request(body={"minutes": 5}))
    assert _parse(resp)["ok"] is True
    assert (1, "dev1") in mod._TIMER_TASKS
    assert conn.sleep_state["state"] == "paused"

    resp = await handler.handle_app_theme(_request(body={"theme": "fireplace"}))
    body = _parse(resp)
    assert body["ok"] is True and body["data"]["auto_pushed"] is False
    assert conn.sleep_state["state"] == "paused"
    pump.pause.assert_not_called()
    pump.resume.assert_not_called()


# ---------- AC-25 播放态白噪 / 主题即时切换 ----------

@pytest.mark.asyncio
async def test_AC_25_noise_switch_while_playing_restarts_scene(handler, monkeypatch):
    """播放态点白噪音：重发 self.sleep.start（新真实场景）+ 换泵，设备端即时切换。"""
    old_pump = _pump()
    conn = _playing_conn(pump=old_pump)
    _bind_device(handler, monkeypatch, conn)

    resp = await handler.handle_app_noise(_request(body={"noise": "fireplace"}))
    body = _parse(resp)
    assert body["ok"] is True and body["data"]["scene_id"] == "fireplace"
    # 重发 self.sleep.start 且 manifest 指向新场景
    args = mod.call_mcp_tool.await_args.args
    assert args[2] == "self.sleep.start"
    assert args[3]["url"].endswith("/fireplace/manifest.json")
    # 旧泵已停（经既有 _stop_local_pump 链路）并换新泵
    handler._stop_local_pump.assert_awaited_once()
    assert conn.sleep_music_pump is not old_pump
    assert conn.sleep_state["state"] == "playing"
    assert conn.sleep_state["scene_id"] == "fireplace"
    # 推帧：playing=true + 新场景（剩余不动，不带 remain）
    payload = _last_push_payload()
    assert payload["playing"] is True and payload["noise"] == "fireplace"
    assert "remain" not in payload


@pytest.mark.asyncio
async def test_AC_25_noise_switch_keeps_server_timer(handler, monkeypatch):
    """播放态换白噪音不破坏服务端计时（剩余不动）：计时任务句柄保持不变。"""
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    monkeypatch.setattr(mod, "_sleep", AsyncMock())
    await handler.handle_app_timer(_request(body={"minutes": 5}))
    task_before = mod._TIMER_TASKS[(1, "dev1")]

    await handler.handle_app_noise(_request(body={"noise": "fireplace"}))
    assert mod._TIMER_TASKS.get((1, "dev1")) is task_before


@pytest.mark.asyncio
async def test_AC_25_20261112_noise_switch_theme_follows_scene(handler, monkeypatch):
    """20261112 修复：切白噪时主题连带跟随场景（设备端主题=场景单维度）。

    所选主题表被覆盖为白噪场景；随后的 self.sleep.start 下发的 theme_pack_url
    与 url 场景一致，不再出现主题包按白噪场景 id 命名落盘的错配。
    """
    # 预置一个与白噪不同的主题（模拟用户此前选过 fireplace），切白噪 rain 后须被覆盖
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    mod._SELECTED_THEME[(1, "dev1")] = "fireplace"

    await handler.handle_app_noise(_request(body={"noise": "rain"}))
    assert mod._SELECTED_THEME[(1, "dev1")] == "rain"
    # 本次下发的主题包直链与场景一致（不再沿用旧主题 fireplace 的包）
    args = mod.call_mcp_tool.await_args.args
    assert args[3]["theme_pack_url"].endswith("/rain/sleep_rain.sltp")
    assert args[3]["url"].endswith("/rain/manifest.json")


@pytest.mark.asyncio
async def test_AC_13_20261112_play_real_shape_uses_last_selected_scene(handler, monkeypatch):
    """F-9/AC-13：真实形状起播（{playing} 无 noise）取最近一次映射场景。

    非播放态先切白噪 fireplace（只映射），随后按移动端真实请求形状起播——
    起播场景须为 fireplace（而非恒回落 rain），且 theme_pack_url 与 manifest
    同场景 id（pack≡scene），不再名实错配导致设备端退纯时钟。
    """
    conn = _conn(state="stopped")
    _bind_device(handler, monkeypatch, conn)
    await handler.handle_app_noise(_request(body={"noise": "fireplace"}))
    assert mod.call_mcp_tool.await_args is None, "非播放态白噪只映射，不应下发设备"

    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["ok"] is True
    args = mod.call_mcp_tool.await_args.args
    assert args[3]["url"].endswith("/fireplace/manifest.json")
    assert args[3]["theme_pack_url"].endswith("/fireplace/sleep_fireplace.sltp")
    assert conn.sleep_state["scene_id"] == "fireplace"


@pytest.mark.asyncio
async def test_AC_13_20261112_play_real_shape_falls_back_to_default_scene(handler, monkeypatch):
    """F-9/AC-13：无任何选择时真实形状起播回落默认场景 rain，pack≡scene。"""
    conn = _conn(state="stopped")
    _bind_device(handler, monkeypatch, conn)

    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["ok"] is True
    args = mod.call_mcp_tool.await_args.args
    assert args[3]["url"].endswith("/rain/manifest.json")
    assert args[3]["theme_pack_url"].endswith("/rain/sleep_rain.sltp")


@pytest.mark.asyncio
async def test_AC_13_20261112_play_explicit_noise_wins_and_pack_matches_scene(handler, monkeypatch):
    """F-9/AC-13：显式 body.noise 优先，且 theme_pack_url 恒与场景同 id（pack≡scene）。

    存量选择为 rain、显式指定 fireplace 起播——主题包不得再沿用存量选择，
    否则设备端按场景 id 命名落盘出现名实错配。
    """
    conn = _conn(state="stopped")
    _bind_device(handler, monkeypatch, conn)
    mod._SELECTED_THEME[(1, "dev1")] = "rain"

    resp = await handler.handle_app_play(_request(body={"playing": True, "noise": "fireplace"}))
    assert _parse(resp)["ok"] is True
    args = mod.call_mcp_tool.await_args.args
    assert args[3]["url"].endswith("/fireplace/manifest.json")
    assert args[3]["theme_pack_url"].endswith("/fireplace/sleep_fireplace.sltp")


@pytest.mark.asyncio
async def test_AC_13_20261112_theme_then_play_follows_theme_scene(handler, monkeypatch):
    """F-9/AC-13：播放中切主题（视觉热替换）后停止再起播，跟随主题场景。

    「主题=场景单维度」：播放态切主题记录选择，停止后再起播（真实形状）
    场景与主题包均跟随，起播即正确呈现所选主题，不退纯时钟。
    """
    conn = _conn(state="playing", pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    await handler.handle_app_theme(_request(body={"theme": "fireplace"}))
    assert mod._SELECTED_THEME[(1, "dev1")] == "fireplace"

    # 设备侧已停止（模拟用户点终止后设备真实停止）
    conn.sleep_state = {"scene_id": "fireplace", "state": "stopped", "reason": "manual"}
    conn.sleep_music_pump = None

    resp = await handler.handle_app_play(_request(body={"playing": True}))
    assert _parse(resp)["ok"] is True
    args = mod.call_mcp_tool.await_args.args
    assert args[3]["url"].endswith("/fireplace/manifest.json")
    assert args[3]["theme_pack_url"].endswith("/fireplace/sleep_fireplace.sltp")


@pytest.mark.asyncio
async def test_AC_25_noise_when_not_playing_maps_only(handler, monkeypatch):
    """非播放态（stopped/paused）点白噪音：维持只映射不下发，泵与状态机不动。"""
    pump = _pump()
    for state in ("stopped", "paused"):
        conn = _conn(state=state, pump=pump)
        _bind_device(handler, monkeypatch, conn)
        resp = await handler.handle_app_noise(_request(body={"noise": "fireplace"}))
        body = _parse(resp)
        assert body["ok"] is True and body["data"]["scene_id"] == "fireplace"
        assert body["data"]["has_music"] is True
        mod.call_mcp_tool.assert_not_awaited()
        assert conn.sleep_state["state"] == state
    pump.pause.assert_not_called()
    pump.resume.assert_not_called()


@pytest.mark.asyncio
async def test_AC_25_theme_while_playing_result_verified(handler, monkeypatch):
    """播放态改主题补真实下发结果校验：下发异常时 auto_pushed 如实为 False，不 500。"""
    conn = _playing_conn(pump=_pump())
    _bind_device(handler, monkeypatch, conn)
    resp = await handler.handle_app_theme(_request(body={"theme": "fireplace"}))
    assert _parse(resp)["data"]["auto_pushed"] is True
    assert mod.send_xiaozhi.await_args.args[1].endswith("/fireplace/sleep_fireplace.sltp")

    mod.send_xiaozhi = AsyncMock(side_effect=RuntimeError("ws closed"))
    monkeypatch.setattr(mod, "send_xiaozhi", mod.send_xiaozhi)
    resp = await handler.handle_app_theme(_request(body={"theme": "rain"}))
    body = _parse(resp)
    assert body["ok"] is True and body["data"]["auto_pushed"] is False


