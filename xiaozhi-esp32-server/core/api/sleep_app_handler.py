# -*- coding: utf-8 -*-
"""移动端睡眠语义端点（20261108_sleep-real-e2e，F-9/AC-1~12）。

五个 POST 端点对移动端返回统一响应体 {ok,code,message,data}，内部转调既有
真实能力：默认设备解析、MCP self.sleep.start/stop 下发、音乐转码泵、主题包
容器直链下发、app WS sleep 帧推送。既有 /xiaozhi/sleep/* 与 BaseHandler._json
保持零改动。

本文件的状态（计时任务、所选主题）只存进程内存，不落库、不改 DDL；播放态
唯一真源是设备连接对象上的 conn.sleep_state。
"""
import asyncio
import os

from core.api.sleep_handler import (
    MCP_SLEEP_CALL_TIMEOUT,
    MCP_SLEEP_START_TOOL,
    MCP_SLEEP_STOP_TOOL,
    SleepHandler,
)
from core.api.moecat_home_forward import push_to_user
from core.handle.sleepMusicPump import SleepMusicPump
from core.providers.tools.device_mcp import call_mcp_tool
from core.utils.textUtils import send_xiaozhi

TAG = __name__

# 20261127_sync-sleep-pause：用户主动暂停/恢复的设备端控制工具（user_only，服务端直调）
MCP_SLEEP_PAUSE_TOOL = "self.sleep.pause"
MCP_SLEEP_RESUME_TOOL = "self.sleep.resume"

# 服务端计时任务 / 所选主题：键为 (user_id, device_id)，断连或新指令时覆盖清理。
# 20261110_sleep-playback-controls（DEC-1 A / DEC-4 A）：暂停需挂起计时、恢复按剩余重建、
# 终止推帧需档位总秒数，故计时真源扩为三张表——任务句柄 / 档位分钟数 / 绝对截止时刻
# （事件循环单调时钟），均为进程内存、不落库。
_TIMER_TASKS = {}
_TIMER_MINUTES = {}
_TIMER_DEADLINES = {}
_SELECTED_THEME = {}


async def _sleep(seconds):
    """服务端计时等待；单独成函数便于单测隔离，生产仍走真实事件循环时钟。"""
    await asyncio.sleep(seconds)

_DEVICE_ERRORS = {
    "NO_DEVICE": "您还没有绑定任何设备，请先添加设备",
    "NO_DEFAULT_DEVICE": "您尚未设置默认设备",
    "NO_WS_SERVER": "未配置 WebSocket 服务器",
    "DEVICE_OFFLINE": "默认设备未在线",
}


class SleepAppHandler(SleepHandler):
    """移动端语义请求处理：统一响应体 + 真实三端下发。"""

    # ---------- 统一响应体（只在新增端点使用） ----------

    def _ok(self, data=None, message="OK", status=200):
        return self._json(
            {"ok": True, "code": "OK", "message": message, "data": data or {}},
            status=status,
        )

    def _fail(self, code, message, status=200):
        return self._json({"ok": False, "code": code, "message": message}, status=status)

    def _user_id(self, request):
        """优先取统一鉴权中间件注入的用户标识，单测直调时回退到 JWT 解析。"""
        try:
            uid = request.get("user_id")
        except (AttributeError, TypeError):
            uid = None
        if uid:
            return int(uid)
        return self._current_user_id(request)

    @staticmethod
    async def _body(request):
        try:
            body = await request.json()
            return body if isinstance(body, dict) else {}
        except Exception:
            return {}

    async def _device(self, user_id):
        """返回 (conn, device, 错误码)；错误码非空即如实返回，不造设备连接。"""
        err, device, conn = await self._resolve_default_device(user_id)
        if err is not None or conn is None:
            code = err if err in _DEVICE_ERRORS else "DEVICE_OFFLINE"
            return None, device, code
        return conn, device, None

    async def _push(self, user_id, device_id, **fields):
        """经既有 app WS seam 推 sleep 帧；移动端按帧增量回填睡眠分区。"""
        payload = {"deviceId": device_id}
        payload.update(fields)
        await push_to_user(user_id, "sleep", payload)

    def _registered_ids(self):
        return [e.get("id") for e in self._load_index().get("assets", [])]

    def _pack_url(self, scene_id):
        """按 index.json 的真实 pack 字段拼容器绝对直链。"""
        base = self._get_sleep_base_url()
        pack_name = f"sleep_{scene_id}.sltp"
        for entry in self._load_index().get("assets", []):
            if entry.get("id") == scene_id:
                pack_name = entry.get("pack") or pack_name
                break
        return f"{base}/{scene_id}/{pack_name}"

    def _music_abs(self, scene_id):
        """返回 (场景目录, 真实音乐绝对路径, 错误码)；清单不真实即失败。"""
        abs_dir, _ = self._resolve_scene_dir(scene_id)
        if abs_dir is None:
            return None, None, "SCENE_NOT_FOUND"
        manifest = self._load_manifest(abs_dir)
        music_rel = manifest.get("music")
        if not isinstance(music_rel, str) or not music_rel.strip():
            return abs_dir, None, "SCENE_MANIFEST_MISSING"
        music_abs = os.path.normpath(os.path.join(abs_dir, music_rel.strip()))
        if not music_abs.startswith(abs_dir + os.sep) or not os.path.isfile(music_abs):
            return abs_dir, None, "MUSIC_NOT_FOUND"
        return abs_dir, music_abs, None

    @staticmethod
    def _playing(conn):
        return (getattr(conn, "sleep_state", None) or {}).get("state") == "playing"

    @staticmethod
    def _paused(conn):
        return (getattr(conn, "sleep_state", None) or {}).get("state") == "paused"

    def _remain_seconds(self, key):
        """按计时截止时刻算当前剩余秒数；无计时档（含持续播放档）返回 None。"""
        deadline = _TIMER_DEADLINES.get(key)
        if deadline is None:
            return None
        return max(0, int(round(deadline - asyncio.get_event_loop().time())))

    async def _cancel_timer(self, key):
        old = _TIMER_TASKS.pop(key, None)
        current = asyncio.current_task()
        # 计时任务到点自停时不能取消自己，否则会把 CancelledError 抛回调用方
        if old is not None and old is not current and not old.done():
            old.cancel()

    async def _rebuild_timer(self, key, remain_seconds):
        """恢复播放时按剩余秒数重建计时任务（DEC-4 A：服务端为唯一计时真源）。"""
        await self._cancel_timer(key)
        if remain_seconds is None or remain_seconds <= 0:
            # 无计时档（持续播放 minutes=0 不建任务）或剩余已尽：不重建
            _TIMER_DEADLINES.pop(key, None)
            return
        _TIMER_DEADLINES[key] = asyncio.get_event_loop().time() + remain_seconds
        _TIMER_TASKS[key] = asyncio.create_task(self._timer_fire(key, remain_seconds))

    async def _timer_fire(self, key, seconds):
        """服务端计时到点真实下发 self.sleep.stop（设备与移动端均不自行计时）。"""
        try:
            await _sleep(seconds)
            user_id, device_id = key
            conn, _, code = await self._device(user_id)
            if code is None and conn.device_id == device_id:
                await self._real_stop(conn, user_id, reason="timer")
        except asyncio.CancelledError:
            pass
        finally:
            _TIMER_TASKS.pop(key, None)

    async def _dispatch_device_control(self, conn, tool):
        """下发用户暂停/恢复意图到设备端；设备或 MCP 不可用时降级为服务端单独联动（AC-5）。"""
        mcp_client = getattr(conn, "mcp_client", None)
        if mcp_client is None or not await mcp_client.is_ready():
            self.logger.bind(tag=TAG).warning(
                f"设备 MCP 不可用，{tool} 降级为服务端单独联动"
            )
            return False
        try:
            await call_mcp_tool(
                conn, mcp_client, tool, {}, skip_has_tool=True,
                timeout=MCP_SLEEP_CALL_TIMEOUT,
            )
            return True
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"设备控制下发失败 {tool}: {e}")
            return False

    async def _pause(self, conn, user_id):
        """AC-23 真暂停：设备暂停 → 泵 pause() + 取消计时（记录剩余）+ state=paused + 推帧不带 remain。

        20261127_sync-sleep-pause（DEC-2）：先 await 设备应答再停泵推帧，杜绝迟到上报覆盖。
        """
        key = (user_id, conn.device_id)
        state = (getattr(conn, "sleep_state", None) or {}).get("state")
        if state != "playing":
            # 幂等：非播放态（已暂停 / 未播放）不重复暂停、不破坏状态机
            return self._ok({"state": state or "stopped"}, "当前非播放态，暂停请求已忽略")
        await self._dispatch_device_control(conn, MCP_SLEEP_PAUSE_TOOL)
        pump = getattr(conn, "sleep_music_pump", None)
        if pump is not None:
            pump.pause()
        remain_seconds = self._remain_seconds(key)
        await self._cancel_timer(key)
        conn.sleep_state = {
            "scene_id": (getattr(conn, "sleep_state", None) or {}).get("scene_id"),
            "state": "paused", "reason": "pause", "remain_seconds": remain_seconds,
        }
        # 暂停帧不带 remain：移动端剩余保持（data-model §7.6 暂停行）
        await self._push(user_id, conn.device_id, playing=False)
        self.logger.bind(tag=TAG).info(
            f"移动端语义暂停：用户 {user_id} 设备 {conn.device_id} 剩余 {remain_seconds}s"
        )
        return self._ok({"state": "paused"}, "已暂停")

    async def _resume(self, conn, user_id):
        """AC-24 恢复：同一泵 resume() 续播 + 按剩余重建计时；返回 None 表示回落起播链路。"""
        key = (user_id, conn.device_id)
        state = (getattr(conn, "sleep_state", None) or {}).get("state")
        pump = getattr(conn, "sleep_music_pump", None)
        if state == "playing":
            # 幂等：播放中重复恢复不重起播（IT-13 断言⑥）
            return self._ok({"state": "playing"}, "已在播放中")
        if state != "paused" or pump is None:
            return None
        await self._dispatch_device_control(conn, MCP_SLEEP_RESUME_TOOL)
        pump.resume()
        remain_seconds = (getattr(conn, "sleep_state", None) or {}).get("remain_seconds")
        await self._rebuild_timer(key, remain_seconds)
        conn.sleep_state = {
            "scene_id": (getattr(conn, "sleep_state", None) or {}).get("scene_id"),
            "state": "playing", "reason": "resume",
        }
        # 恢复帧不带 remain：剩余保持（data-model §7.6 恢复行）
        await self._push(user_id, conn.device_id, playing=True)
        self.logger.bind(tag=TAG).info(
            f"移动端语义恢复：用户 {user_id} 设备 {conn.device_id} 从暂停点续播"
        )
        return self._ok(
            {"state": "playing", "scene_id": conn.sleep_state["scene_id"]}, "已恢复播放"
        )

    async def _real_stop(self, conn, user_id, reason="manual"):
        """复用既有真实停止链路：停泵 + MCP 下发 + 状态维护 + app WS 帧。

        AC-26（20261110_sleep-playback-controls）：推帧 remain 由 0 改为当前档位
        总秒数（终止按 AC-6 重置，不再把暂停/终止混为「清零」）；档位未同步给
        服务端（未设定时即起播）时缺省不带 remain，移动端保持本地档位总秒数。
        """
        mcp_client = getattr(conn, "mcp_client", None)
        if mcp_client is None or not await mcp_client.is_ready():
            return "DEVICE_NOT_READY"
        await self._stop_local_pump(conn)
        await call_mcp_tool(
            conn, mcp_client, MCP_SLEEP_STOP_TOOL, {}, skip_has_tool=True,
            timeout=MCP_SLEEP_CALL_TIMEOUT,
        )
        key = (user_id, conn.device_id)
        await self._cancel_timer(key)
        _TIMER_DEADLINES.pop(key, None)
        minutes = _TIMER_MINUTES.pop(key, None)
        conn.sleep_state = {
            "scene_id": (getattr(conn, "sleep_state", None) or {}).get("scene_id"),
            "state": "stopped", "reason": reason,
        }
        if minutes is not None:
            await self._push(user_id, conn.device_id, playing=False, remain=minutes * 60)
        else:
            await self._push(user_id, conn.device_id, playing=False)
        return None

    # ---------- 五个语义端点 ----------

    async def handle_app_play(self, request):
        """POST /xiaozhi/app/sleep/play：暂停 / 恢复 / 起播三合一（AC-1/9/11/23/24）。

        DEC-1 A：playing=false 为真暂停（不再转停止链路）；DEC-4 A：paused 泵存在时
        playing=true 为从暂停点续播（不重发 self.sleep.start）；其余沿用既有起播链路。
        """
        user_id = self._user_id(request)
        if not user_id:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
        body = await self._body(request)
        conn, _, code = await self._device(user_id)
        if code:
            return self._fail(code, _DEVICE_ERRORS.get(code, "设备不可达"))
        if body.get("playing") is False:
            return await self._pause(conn, user_id)
        if self._paused(conn):
            resumed = await self._resume(conn, user_id)
            if resumed is not None:
                return resumed
        if self._playing(conn):
            # 幂等：播放中重复「播放」不重起播（AC-24 重复恢复幂等；移动端 toggle 只在
            # 暂停/停止态发 playing=true，该分支仅兜异常时序）
            return self._ok({"state": "playing"}, "已在播放中")
        # 起播场景来源（20261112_sleep-switch-effective / F-9/AC-13，server-api §1.10）：
        # 显式 body.noise（兼容既有显式调用）→ 最近一次映射/选定场景（/noise 与 /theme
        # 同写单维度选择态）→ 默认 rain。移动端真实形状 {playing} 不带 noise，起播必须
        # 跟随用户最近选择，否则 manifest 与主题包名实错配、设备端退纯时钟。
        scene_id = str(body.get("noise") or _SELECTED_THEME.get((user_id, conn.device_id)) or "rain")
        _, music_abs, err = self._music_abs(scene_id)
        if err:
            return self._fail(err, f"睡眠场景 '{scene_id}' 无真实音乐资源")
        return await self._start_scene(conn, user_id, scene_id, music_abs)

    async def _start_scene(self, conn, user_id, scene_id, music_abs):
        """既有真实起播链路（起播与播放态换场景共用，AC-1/AC-25）：MCP start + 换泵。"""
        mcp_client = getattr(conn, "mcp_client", None)
        if mcp_client is None or not await mcp_client.is_ready():
            return self._fail("DEVICE_NOT_READY", "设备 MCP 尚未就绪")

        # 主题三态之一：起播时随 self.sleep.start 下发主题包容器直链。
        # pack≡scene（20261112_sleep-switch-effective / F-9/AC-13）：设备端「主题=场景
        # 单维度」，主题包按场景 id 命名落盘——直链恒取起播场景 id，与 manifest 同源，
        # 杜绝 manifest=场景A、pack=场景B 的名实错配（错配时设备找不到资源退纯时钟）。
        base = self._get_sleep_base_url()
        await self._stop_local_pump(conn)
        await call_mcp_tool(
            conn, mcp_client, MCP_SLEEP_START_TOOL,
            {
                "url": f"{base}/{scene_id}/manifest.json",
                "theme_pack_url": self._pack_url(scene_id),
                "list_url": base.replace("/xiaozhi/sleep/download", "/xiaozhi/sleep/list"),
                "duration": 0,
            },
            skip_has_tool=True, timeout=MCP_SLEEP_CALL_TIMEOUT,
        )
        pump = SleepMusicPump(conn, music_abs, scene_id)
        conn.sleep_music_pump = pump
        conn.sleep_state = {"scene_id": scene_id, "state": "playing", "reason": "start"}
        asyncio.create_task(self._pump_guard(pump))
        await self._push(user_id, conn.device_id, playing=True, noise=scene_id, theme=scene_id)
        self.logger.bind(tag=TAG).info(
            f"移动端语义起播：用户 {user_id} 设备 {conn.device_id} 场景 {scene_id} 主题 {scene_id}"
        )
        return self._ok(
            {"state": "playing", "scene_id": scene_id, "theme": scene_id},
            "已下发睡眠模式",
        )

    async def handle_app_stop(self, request):
        """POST /xiaozhi/app/sleep/stop：真实停止（AC-4）。"""
        user_id = self._user_id(request)
        if not user_id:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
        conn, _, code = await self._device(user_id)
        if code:
            return self._fail(code, _DEVICE_ERRORS.get(code, "设备不可达"))
        err = await self._real_stop(conn, user_id)
        if err:
            return self._fail(err, "设备 MCP 尚未就绪")
        return self._ok({"state": "stopped", "reason": "manual"}, "已下发停止睡眠")

    async def handle_app_theme(self, request):
        """POST /xiaozhi/app/sleep/theme：主题三态（AC-9）。

        播放中改主题自动重新下发；未播放只记录不自动下发；起播时由 play 随调下发。
        """
        user_id = self._user_id(request)
        if not user_id:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
        body = await self._body(request)
        theme = str(body.get("theme") or "").strip()
        if not theme or theme not in self._registered_ids():
            return self._fail("SCENE_NOT_FOUND", f"主题 '{theme}' 未在真实清单登记")
        conn, _, code = await self._device(user_id)
        if code:
            return self._fail(code, _DEVICE_ERRORS.get(code, "设备不可达"))
        key = (user_id, conn.device_id)
        _SELECTED_THEME[key] = theme
        auto_pushed = False
        if self._playing(conn):
            # AC-25：播放态改主题重新下发主题包；send_xiaozhi 内部吞错不上抛，
            # handler 层校验以「调用未异常」为准（真实热替换生效归设备端与 IT-12 条件项）
            try:
                await send_xiaozhi(conn, self._pack_url(theme), action="update_sleep_theme")
                auto_pushed = True
            except Exception as e:
                self.logger.bind(tag=TAG).warning(f"主题包下发失败: {e}")
        await self._push(user_id, conn.device_id, theme=theme)
        return self._ok(
            {"theme": theme, "auto_pushed": auto_pushed, "playing": auto_pushed},
            "播放中已自动下发主题" if auto_pushed else "未播放，主题已记录且不自动下发",
        )

    async def handle_app_timer(self, request):
        """POST /xiaozhi/app/sleep/timer：服务端计时并控制睡眠时间（AC-10）。"""
        user_id = self._user_id(request)
        if not user_id:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
        body = await self._body(request)
        try:
            minutes = int(body.get("minutes", 0))
        except (TypeError, ValueError):
            return self._fail("INVALID_PARAM", "minutes 须为整数分钟")
        if minutes <= 0:
            return self._fail("INVALID_PARAM", "minutes 须为正整数分钟")
        conn, _, code = await self._device(user_id)
        if code:
            return self._fail(code, _DEVICE_ERRORS.get(code, "设备不可达"))
        key = (user_id, conn.device_id)
        await self._cancel_timer(key)
        _TIMER_MINUTES[key] = minutes
        _TIMER_DEADLINES[key] = asyncio.get_event_loop().time() + minutes * 60
        _TIMER_TASKS[key] = asyncio.create_task(self._timer_fire(key, minutes * 60))
        remain = minutes * 60
        await self._push(user_id, conn.device_id, remain=remain)
        return self._ok({"minutes": minutes, "remain": remain}, "服务端已开始计时")

    async def handle_app_noise(self, request):
        """POST /xiaozhi/app/sleep/noise：映射到两个真实场景之一（AC-11/25）。

        AC-25（20261110_sleep-playback-controls）：播放态点白噪音按真实场景重发起播
        链路（重发 self.sleep.start、换泵），设备端即时切换；非播放态维持只映射不下发。
        """
        user_id = self._user_id(request)
        if not user_id:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
        body = await self._body(request)
        noise = str(body.get("noise") or "").strip()
        registered = self._registered_ids()
        scene_id = noise if noise in registered else registered[0]
        _, music_abs, err = self._music_abs(scene_id)
        if err or not music_abs:
            return self._fail(err or "SCENE_NOT_FOUND", f"场景 '{scene_id}' 缺真实资源")
        conn, _, code = await self._device(user_id)
        if code:
            return self._fail(code, _DEVICE_ERRORS.get(code, "设备不可达"))
        # 白噪切换连带切主题（20261112 纠正）：设备端主题=场景单维度，主题包按
        # url 推导的场景 id 命名落盘，若主题≠场景会造成资源名实错配；故切换白噪
        # 时同步覆盖所选主题，后续起播/播放态换场景均跟随。
        _SELECTED_THEME[(user_id, conn.device_id)] = scene_id
        if self._playing(conn):
            return await self._start_scene(conn, user_id, scene_id, music_abs)
        return self._ok({"scene_id": scene_id, "has_music": True}, "已映射到真实场景")
