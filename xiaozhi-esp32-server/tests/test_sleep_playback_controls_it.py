# -*- coding: utf-8 -*-
"""IT-13（IP-13）集成测试：播放态控制四链路（owner 20261110_sleep-playback-controls）。

真实依赖：真实 SleepAppHandler + 真实 SleepMusicPump（真 ffmpeg 转码进程）+ 磁盘真实
场景资源（data/sleep/rain|fireplace）；替身只固定设备边界——MCP 工具调用以记录型
AsyncMock 承接、设备 WS 以 AsyncMock 承接，不桩掉泵与 handler 任一真实环节。
设备侧真实三端链路（QEMU）沿用 IT-12 fixture 条件项，不满足记 SKIPPED(env) 且不并入
本类结论（integration-test.md IP-13 口径；禁止 sim 顶替 IT-12）。

断言对应 IT-13 六组中的服务端侧四组：
① 暂停真停泵 + 取消计时 + 推帧不含 remain + 设备未收到 self.sleep.stop（AC-23）；
② 恢复同一泵续播（同 ffmpeg 进程 = 流位置连续）+ 不重发 start + 按剩余重建计时（AC-24）；
③ 播放态改白噪重发 start 且新真实场景、旧泵已停（AC-25）；
④ 终止下发 self.sleep.stop 且推 remain=档位总秒数（AC-26）；
⑥ 暂停期间改主题/定时档与重复恢复不破坏状态机（幂等）；
（⑤ 请求失败回滚与屏内提示为移动端侧，见 xiaozhi-esp32-mobile/__tests__/it/SleepPlaybackControlsIT.test.tsx）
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
BASE_URL = "http://10.0.2.2:18203/xiaozhi/sleep/download"
KEY = (1, "it-dev-0001")


def _request(user_id=1, body=None):
    req = MagicMock()
    req.get = MagicMock(return_value=user_id)
    req.json = AsyncMock(return_value=body or {})
    return req


def _mk_conn():
    client = MagicMock()
    client.is_ready = AsyncMock(return_value=True)
    return SimpleNamespace(
        device_id="it-dev-0001",
        mcp_client=client,
        sleep_state={"scene_id": "rain", "state": "stopped"},
        sleep_music_pump=None,
        websocket=AsyncMock(),
        sample_rate=16000,
        conn_from_mqtt_gateway=False,
        session_id="it-session-0001",
        logger=MagicMock(),
    )


def _mcp_tools():
    return [c.args[2] for c in mod.call_mcp_tool.await_args_list]


def _pushes():
    return [c.args[2] for c in mod.push_to_user.await_args_list]


def _ws_texts(conn):
    texts = []
    for c in conn.websocket.send.call_args_list:
        arg = c.args[0]
        if isinstance(arg, str):
            texts.append(arg)
    return texts


async def _wait_pump_started(conn, timeout=5.0):
    """等真泵拉起（pump_guard 后台 start）；ffmpeg 未起即失败，绝不静默。"""
    loop = asyncio.get_event_loop()
    deadline = loop.time() + timeout
    while loop.time() < deadline:
        pump = conn.sleep_music_pump
        if pump is not None and pump.proc is not None:
            return pump
        await asyncio.sleep(0.05)
    raise AssertionError("真实音乐泵未在超时内启动（ffmpeg 未拉起）")


class TestSleepPlaybackControlsIT:
    @pytest.fixture
    async def env(self, monkeypatch):
        h = SleepAppHandler({}, None)
        monkeypatch.setattr(h, "_get_sleep_base_url", lambda: BASE_URL)
        monkeypatch.setattr(h, "_resolve_scene_dir", lambda sid: (REAL_SCENE_DIR, {"id": sid}))
        monkeypatch.setattr(h, "_load_index", lambda: {"assets": [
            {"id": "rain", "pack": "sleep_rain.sltp"},
            {"id": "fireplace", "pack": "sleep_fireplace.sltp"},
        ]})
        # 真实 _stop_local_pump / _pump_guard / 真泵 / 真 send_xiaozhi：不 mock（IP-13 装配同构）
        monkeypatch.setattr(mod, "call_mcp_tool", AsyncMock(return_value={"accepted": True}))
        monkeypatch.setattr(mod, "push_to_user", AsyncMock(return_value=1))
        monkeypatch.setattr(mod, "_TIMER_TASKS", {})
        monkeypatch.setattr(mod, "_TIMER_MINUTES", {})
        monkeypatch.setattr(mod, "_TIMER_DEADLINES", {})
        monkeypatch.setattr(mod, "_SELECTED_THEME", {})
        conn = _mk_conn()
        monkeypatch.setattr(
            h, "_resolve_default_device",
            AsyncMock(return_value=(None, {"device_id": conn.device_id}, conn)),
        )
        yield SimpleNamespace(h=h, conn=conn)
        # 自清：真泵停掉（杀 ffmpeg）、计时任务取消，不留残留进程
        pump = getattr(conn, "sleep_music_pump", None)
        if pump is not None and not pump.stopped:
            await pump.stop()
        for task in list(mod._TIMER_TASKS.values()):
            task.cancel()

    @pytest.mark.asyncio
    async def test_IT_13_1_pause_pauses_real_pump_and_skips_device_stop(self, env):
        """断言①：暂停调用真泵 pause、取消计时、推帧不含 remain、设备未收到 self.sleep.stop。"""
        conn = env.conn
        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["ok"] is True
        pump = await _wait_pump_started(conn)
        assert pump.proc.returncode is None, "起播后 ffmpeg 应真实运行"

        resp = await env.h.handle_app_timer(_request(body={"minutes": 5}))
        assert json.loads(resp.text)["ok"] is True

        resp = await env.h.handle_app_play(_request(body={"playing": False}))
        assert json.loads(resp.text)["data"]["state"] == "paused"
        # 真泵挂起：paused Event 被清除（转码循环阻塞、ffmpeg 不取消）
        assert pump.paused.is_set() is False
        assert KEY not in mod._TIMER_TASKS, "暂停须取消服务端计时任务"
        assert conn.sleep_state["state"] == "paused"
        payload = _pushes()[-1]
        assert payload["playing"] is False and "remain" not in payload
        # 设备未收到 self.sleep.stop（暂停 ≠ 停止：MCP 只有一次起播 start）
        assert _mcp_tools() == ["self.sleep.start"]

    @pytest.mark.asyncio
    async def test_IT_13_2_resume_same_pump_continuous_stream_and_timer_rebuild(self, env):
        """断言②：恢复同一真泵续播（同 ffmpeg 进程）、不重发 start、按剩余重建计时。"""
        conn = env.conn
        await env.h.handle_app_play(_request(body={"playing": True}))
        pump = await _wait_pump_started(conn)
        await env.h.handle_app_timer(_request(body={"minutes": 5}))
        await env.h.handle_app_play(_request(body={"playing": False}))
        pid_before = pump.proc.pid

        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["data"]["state"] == "playing"
        # 同一泵实例 + 同一 ffmpeg 进程 = 音乐流位置连续（不从头）
        assert conn.sleep_music_pump is pump
        assert pump.paused.is_set() is True
        assert pump.proc.pid == pid_before
        assert pump.proc.returncode is None
        # 不重发起播：MCP 仅初始一次 self.sleep.start
        assert _mcp_tools().count("self.sleep.start") == 1
        assert _pushes()[-1]["playing"] is True and "remain" not in _pushes()[-1]
        # 按剩余重建计时任务（服务端唯一计时真源）
        assert KEY in mod._TIMER_TASKS

    @pytest.mark.asyncio
    async def test_IT_13_3_noise_switch_while_playing_swaps_real_pump(self, env):
        """断言③：播放态改白噪重发 self.sleep.start（新真实场景）且旧泵已停。"""
        conn = env.conn
        await env.h.handle_app_play(_request(body={"playing": True}))
        old_pump = await _wait_pump_started(conn)

        resp = await env.h.handle_app_noise(_request(body={"noise": "fireplace"}))
        body = json.loads(resp.text)
        assert body["ok"] is True and body["data"]["scene_id"] == "fireplace"
        # 重发 self.sleep.start 且 manifest 指向新真实场景
        tools = _mcp_tools()
        assert tools.count("self.sleep.start") == 2
        second_args = mod.call_mcp_tool.await_args_list[-1].args
        assert second_args[3]["url"].endswith("/fireplace/manifest.json")
        # 旧泵已停（真泵 proc 终止），新泵接管
        assert old_pump.stopped is True and old_pump.proc is None
        new_pump = conn.sleep_music_pump
        assert new_pump is not old_pump and new_pump.scene_id == "fireplace"
        assert conn.sleep_state["scene_id"] == "fireplace"
        payload = _pushes()[-1]
        assert payload["playing"] is True and payload["noise"] == "fireplace"
        assert "remain" not in payload

    @pytest.mark.asyncio
    async def test_IT_13_4_stop_sends_device_stop_and_pushes_full_minutes(self, env):
        """断言④：终止真实下发 self.sleep.stop 且推 remain=档位总秒数。"""
        conn = env.conn
        await env.h.handle_app_play(_request(body={"playing": True}))
        pump = await _wait_pump_started(conn)
        await env.h.handle_app_timer(_request(body={"minutes": 5}))

        resp = await env.h.handle_app_stop(_request(body={}))
        assert json.loads(resp.text)["data"]["state"] == "stopped"
        assert _mcp_tools()[-1] == "self.sleep.stop"
        payload = _pushes()[-1]
        assert payload["playing"] is False and payload["remain"] == 300
        assert conn.sleep_state["state"] == "stopped"
        assert pump.stopped is True, "终止须停真泵"
        assert KEY not in mod._TIMER_TASKS

    @pytest.mark.asyncio
    async def test_IT_13_5_pause_boundaries_keep_state_machine(self, env):
        """断言⑥：暂停期间改主题（只记录不下发）/ 点定时档、重复恢复，状态机不被破坏。"""
        conn = env.conn
        await env.h.handle_app_play(_request(body={"playing": True}))
        pump = await _wait_pump_started(conn)
        await env.h.handle_app_play(_request(body={"playing": False}))
        assert conn.sleep_state["state"] == "paused"

        # 暂停期间改主题：只记录，不向设备发 update_sleep_theme
        before = len(_ws_texts(conn))
        resp = await env.h.handle_app_theme(_request(body={"theme": "fireplace"}))
        body = json.loads(resp.text)
        assert body["ok"] is True and body["data"]["auto_pushed"] is False
        texts_after = _ws_texts(conn)[before:]
        assert not any("update_sleep_theme" in t for t in texts_after)
        assert conn.sleep_state["state"] == "paused"

        # 暂停期间点定时档：计时任务更新，状态机保持 paused
        resp = await env.h.handle_app_timer(_request(body={"minutes": 5}))
        assert json.loads(resp.text)["ok"] is True
        assert KEY in mod._TIMER_TASKS and conn.sleep_state["state"] == "paused"

        # 重复恢复：幂等，不重起播（仍只有一次 start）
        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["data"]["state"] == "playing"
        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["ok"] is True
        assert _mcp_tools().count("self.sleep.start") == 1
        assert conn.sleep_state["state"] == "playing"
        assert pump.paused.is_set() is True

    @pytest.mark.asyncio
    async def test_IT_13_7_start_scene_source_and_pack_scene_identity(self, env):
        """断言⑦（F-9/AC-13，20261112_sleep-switch-effective）：起播场景来源与 pack≡scene。

        四分支全部用移动端真实请求形状驱动：无选择起播回落默认 rain；非播放态白噪
        映射后再起播取最近选择；播放中改主题（视觉热替换）后停止再起播跟随主题场景；
        显式 noise 起播优先且主题包仍与场景同 id。任一分支 theme_pack_url 与 manifest
        url 场景不一致即名实错配（设备端将退纯时钟）。
        """
        conn = env.conn

        def _last_start_urls():
            for c in reversed(mod.call_mcp_tool.await_args_list):
                if c.args[2] == "self.sleep.start":
                    return c.args[3]["url"], c.args[3]["theme_pack_url"]
            raise AssertionError("未找到 self.sleep.start 下发记录")

        # ① 无任何选择：真实形状起播回落默认 rain，pack≡scene
        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["ok"] is True
        await _wait_pump_started(conn)
        url, pack = _last_start_urls()
        assert url.endswith("/rain/manifest.json") and pack.endswith("/rain/sleep_rain.sltp")

        # ② 停止 → 非播放态白噪映射 fireplace（真实形状）→ 再起播取最近选择
        await env.h.handle_app_stop(_request(body={}))
        resp = await env.h.handle_app_noise(_request(body={"noise": "fireplace"}))
        assert json.loads(resp.text)["ok"] is True
        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["ok"] is True
        await _wait_pump_started(conn)
        url, pack = _last_start_urls()
        assert url.endswith("/fireplace/manifest.json") and pack.endswith("/fireplace/sleep_fireplace.sltp")
        assert conn.sleep_state["scene_id"] == "fireplace"

        # ③ 播放中改主题（rain：视觉热替换 + 记录选择）→ 停止 → 再起播跟随主题场景
        resp = await env.h.handle_app_theme(_request(body={"theme": "rain"}))
        assert json.loads(resp.text)["data"]["auto_pushed"] is True
        await env.h.handle_app_stop(_request(body={}))
        resp = await env.h.handle_app_play(_request(body={"playing": True}))
        assert json.loads(resp.text)["ok"] is True
        await _wait_pump_started(conn)
        url, pack = _last_start_urls()
        assert url.endswith("/rain/manifest.json") and pack.endswith("/rain/sleep_rain.sltp")

        # ④ 显式 noise 优先：即使存量选择为 rain，也起播 fireplace 且 pack 同场景
        await env.h.handle_app_stop(_request(body={}))
        resp = await env.h.handle_app_play(_request(body={"playing": True, "noise": "fireplace"}))
        assert json.loads(resp.text)["ok"] is True
        await _wait_pump_started(conn)
        url, pack = _last_start_urls()
        assert url.endswith("/fireplace/manifest.json") and pack.endswith("/fireplace/sleep_fireplace.sltp")
