import asyncio
import json
import os
from urllib.parse import urlsplit

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.utils.util import get_local_ip, get_vision_url
from core.providers.tools.device_mcp import call_mcp_tool
from core.handle.sleepMusicPump import SleepMusicPump

TAG = __name__

# 设备端 MCP 工具原始名（user_only，不进 tools/list，服务端直调需 skip_has_tool=True）
MCP_SLEEP_START_TOOL = "self.sleep.start"
MCP_SLEEP_STOP_TOOL = "self.sleep.stop"

# 设备受理应答超时（秒）：设备会立即 ack，后台执行下载/切换（specs/sleep REQ-27 教训）
MCP_SLEEP_CALL_TIMEOUT = 15


class SleepHandler(BaseHandler):
    """睡眠场景（Sleep Sounds）接口：资源托管 + 播放/停止下发 + 状态汇聚。

    资源目录 data/sleep/index.json 登记场景（id/name/path/cover），
    各场景目录含 manifest.json（bg/music 等字段）。
    音乐经 SleepMusicPump 实时转码 Opus 下发；背景等文件由设备经 download 路由拉取。
    """

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.sleep_dir = os.path.join(os.getcwd(), "data", "sleep")
        self.ws_server = websocket_server
        self.device_service = DeviceService()

    # ---------- 基础工具 ----------

    def _current_user_id(self, request):
        auth = request.headers.get("Authorization", "")
        if auth.startswith("Bearer "):
            token = auth[7:].strip()
        else:
            token = auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    def _get_sleep_base_url(self) -> str:
        vision_url = get_vision_url(self.config)
        return vision_url.replace("/mcp/vision/explain", "/xiaozhi/sleep/download")

    def _get_sleep_base_url(self) -> str:
        """获取睡眠资源下载的基础 URL 前缀（设备据此拉取主题包 jpg/fxz）。

        组成：scheme + host 取自 vision_url（服务端对外可达地址），端口取配置的
        server.http_port，路径固定为 /xiaozhi/sleep/download。

        不依赖 vision_url 的**路径**（2026-10-23 实测修复）：配置里 vision_explain
        为空/不同时，按路径字符串替换会不命中而拼出错误 URL（如 `//host:port/rain/`）；
        端口也不沿用 vision_url 的端口（二者分属不同配置项，可能不一致，设备会连错）。
        """
        vision_url = get_vision_url(self.config)
        # vision_url 可能缺 scheme（形如 //host:port/...），补一个再解析
        raw = vision_url if "//" in vision_url else "//" + vision_url
        parts = urlsplit(raw)
        scheme = parts.scheme or "http"
        host = parts.hostname or get_local_ip() or "127.0.0.1"
        port = (self.config.get("server") or {}).get("http_port") or parts.port or 8003
        return f"{scheme}://{host}:{int(port)}/xiaozhi/sleep/download"

    def _load_index(self) -> dict:
        index_path = os.path.join(self.sleep_dir, "index.json")
        if not os.path.isfile(index_path):
            return {}
        try:
            with open(index_path, "r", encoding="utf-8") as f:
                return json.load(f)
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"读取睡眠索引失败: {e}")
            return {}

    def _resolve_scene_dir(self, scene_id: str):
        """依据 index.json 定位场景目录；返回 (abs_dir, entry) 或 (None, None)。"""
        for entry in self._load_index().get("assets", []):
            if entry.get("id") != scene_id:
                continue
            sub = entry.get("path") or scene_id
            abs_dir = os.path.join(self.sleep_dir, sub)
            if os.path.isdir(abs_dir):
                return abs_dir, entry
            return None, None
        return None, None

    def _load_manifest(self, abs_dir: str) -> dict:
        manifest_path = os.path.join(abs_dir, "manifest.json")
        if not os.path.isfile(manifest_path):
            return {}
        try:
            with open(manifest_path, "r", encoding="utf-8") as f:
                return json.load(f)
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"读取睡眠清单 {manifest_path} 失败: {e}")
            return {}

    def _resolve_music(self, abs_dir: str, base_url: str = "", scene_id: str = ""):
        """解析场景音乐，返回 (music_rel, music_url)。不可播时均为 None。

        判定链（2026-10-25）：manifest.json 缺失 → 无 music 字段 → 音乐文件不存在或
        越界穿越 → 均视为**不可播**（此前 play 才暴露该状态，移动端无法预知；
        现 list 一并下发，便于调用方前置过滤/提示）。
        """
        if not abs_dir:
            return None, None
        music_rel = self._load_manifest(abs_dir).get("music")
        if not isinstance(music_rel, str) or not music_rel.strip():
            return None, None
        music_rel = music_rel.strip()
        music_abs = os.path.normpath(os.path.join(abs_dir, music_rel))
        if not music_abs.startswith(abs_dir + os.sep) or not os.path.isfile(music_abs):
            return None, None
        music_url = f"{base_url}/{scene_id}/{music_rel}" if base_url and scene_id else ""
        return music_rel, music_url

    async def _resolve_default_device(self, user_id: int):
        """返回 (default_device, target_conn)；未绑定/离线时分别为 None。"""
        loop = asyncio.get_event_loop()
        devices_result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, set()
        )
        user_devices = (
            devices_result.get("devices") or [] if devices_result.get("success") else []
        )
        if not user_devices:
            return "NO_DEVICE", None, None
        default_device = next(
            (d for d in user_devices if d.get("is_default")), None
        )
        if default_device is None:
            return "NO_DEFAULT_DEVICE", None, None
        if self.ws_server is None:
            return "NO_WS_SERVER", default_device, None
        async with self.ws_server._connections_lock:
            connections = list(self.ws_server._connections)
        default_id = default_device.get("device_id")
        for conn in connections:
            if getattr(conn, "device_id", None) == default_id:
                return None, default_device, conn
        return "DEVICE_OFFLINE", default_device, None

    # ---------- HTTP 处理 ----------

    async def handle_list(self, request):
        """GET /xiaozhi/sleep/list：场景清单 + 当前播放状态。

        每项新增 pack / theme_pack_url（20261103_sleep-theme-package 重设计）：
        pack 为该场景的主题包容器文件名（单主题单文件容器 SLTP v1，
        data-model §5.1），theme_pack_url 为该容器的**直链**
        （/xiaozhi/sleep/download/{scene_id}/{pack}），设备据此单次下载整包
        （容器内含底图 / 动画资源 / 可选场景定义），校验通过后解包落备用槽并翻槽生效。

        每项新增 music / music_url / has_music（2026-10-25）：music 为该场景可播
        音乐的清单内文件名（不可播时为 null），music_url 为其下载直链（不可播时为
        null），has_music 为可播布尔。契约面只在 play 才暴露「场景无 music」之前，
        调用方无法预判；新增字段使移动端/服务端自身能在下发前过滤或提示。
        """
        base_url = self._get_sleep_base_url()
        items = []
        for entry in self._load_index().get("assets", []):
            scene_id = entry.get("id")
            if not scene_id:
                continue
            cover_rel = entry.get("cover", "")
            pkg_path = entry.get("path", "")
            if pkg_path and cover_rel.startswith(pkg_path + "/"):
                cover_rel = cover_rel[len(pkg_path) + 1:]
            abs_dir, _entry = self._resolve_scene_dir(scene_id)
            music_rel, music_url = self._resolve_music(abs_dir, base_url, scene_id)
            # 主题包容器文件名（20261103_sleep-theme-package）：单主题单文件容器 SLTP v1，
            # 设备据此单次下载整包（data-model §5.1）；缺省按约定名兜底。
            pack_name = entry.get("pack") or f"sleep_{scene_id}.sltp"
            items.append(
                {
                    "id": scene_id,
                    "name": entry.get("name", ""),
                    "path": entry.get("path", ""),
                    "cover": cover_rel,
                    "pack": pack_name,
                    "theme_pack_url": f"{base_url}/{scene_id}/{pack_name}",
                    "music": music_rel,
                    "music_url": music_url or None,
                    "has_music": music_url is not None and music_url != "",
                }
            )

        playing = None
        user_id = self._current_user_id(request)
        if user_id:
            try:
                err, _, conn = await self._resolve_default_device(user_id)
                if err is None and conn is not None:
                    state = getattr(conn, "sleep_state", None)
                    if state and state.get("state") in ("playing", "paused"):
                        playing = {
                            "scene_id": state.get("scene_id"),
                            "state": state.get("state"),
                        }
            except Exception as e:
                self.logger.bind(tag=TAG).warning(f"查询睡眠播放状态失败: {e}")

        resp = web.Response(
            text=json.dumps(
                {
                    "success": True,
                    "count": len(items),
                    "data": items,
                    "playing": playing,
                },
                ensure_ascii=False,
                separators=(",", ":"),
            ),
            content_type="application/json",
        )
        self._add_cors_headers(resp)
        return resp

    async def handle_download(self, request):
        """GET /xiaozhi/sleep/download/{scene_id}[/{filename}]：manifest 或场景内文件（防穿越）。"""
        try:
            scene_id = request.match_info.get("scene_id", "")
            filename = request.match_info.get("filename", "")
            abs_dir, _ = self._resolve_scene_dir(scene_id)
            if abs_dir is None:
                raise web.HTTPNotFound(text=f"scene '{scene_id}' not found")
            if not filename:
                manifest_path = os.path.join(abs_dir, "manifest.json")
                if not os.path.isfile(manifest_path):
                    raise web.HTTPNotFound(text="manifest not found")
                resp = web.FileResponse(path=manifest_path)
            else:
                fname = os.path.basename(filename)
                target = os.path.normpath(os.path.join(abs_dir, fname))
                if target != abs_dir and not target.startswith(abs_dir + os.sep):
                    raise web.HTTPForbidden(text="forbidden")
                if not os.path.isfile(target):
                    raise web.HTTPNotFound(text="file not found")
                resp = web.FileResponse(path=target)
        except web.HTTPError as e:
            resp = e
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"睡眠资源下载异常: {e}")
            resp = web.Response(text="download error", status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

    async def handle_asset(self, request):
        """GET /xiaozhi/sleep/asset/{scene_id}/{rel_path}：封面等静态资源（防穿越）。"""
        try:
            scene_id = request.match_info.get("scene_id", "")
            rel_path = request.match_info.get("rel_path", "")
            abs_dir, _ = self._resolve_scene_dir(scene_id)
            if abs_dir is None:
                raise web.HTTPNotFound(text=f"scene '{scene_id}' not found")
            target = os.path.normpath(os.path.join(abs_dir, rel_path))
            if target != abs_dir and not target.startswith(abs_dir + os.sep):
                raise web.HTTPForbidden(text="forbidden")
            if not os.path.isfile(target):
                raise web.HTTPNotFound(text="file not found")
            resp = web.FileResponse(path=target)
        except web.HTTPError as e:
            resp = e
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"睡眠资源访问异常: {e}")
            resp = web.Response(text="asset error", status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

    async def handle_play(self, request):
        """GET /xiaozhi/sleep/play/{scene_id}?duration=<分钟>：下发睡眠模式启动。"""
        try:
            user_id = self._current_user_id(request)
            if not user_id:
                return self._json(
                    {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                    status=401,
                )
            scene_id = request.match_info.get("scene_id", "")
            abs_dir, _ = self._resolve_scene_dir(scene_id)
            if abs_dir is None:
                return self._json(
                    {"success": False, "code": "SCENE_NOT_FOUND", "message": f"睡眠场景 '{scene_id}' 不存在"}
                )
            if not os.path.isfile(os.path.join(abs_dir, "manifest.json")):
                # 场景目录存在但无清单（如仅有 jpg/fxz 的无音乐场景）：与「清单内缺
                # music 字段」区分，便于排障（2026-10-25）。
                return self._json(
                    {
                        "success": False,
                        "code": "SCENE_MANIFEST_MISSING",
                        "message": f"场景 '{scene_id}' 缺少 manifest.json（未托管音乐资源）",
                    }
                )
            manifest = self._load_manifest(abs_dir)
            music_rel = manifest.get("music")
            if not music_rel:
                return self._json(
                    {"success": False, "code": "INVALID_PARAM", "message": "场景清单缺少 music 字段"}
                )
            music_abs = os.path.normpath(os.path.join(abs_dir, music_rel))
            if not music_abs.startswith(abs_dir + os.sep) or not os.path.isfile(music_abs):
                return self._json(
                    {
                        "success": False,
                        "code": "MUSIC_NOT_FOUND",
                        "message": f"场景音乐文件不存在: {music_rel}",
                    }
                )
            try:
                duration = int(request.query.get("duration", "0"))
            except ValueError:
                return self._json(
                    {"success": False, "code": "INVALID_PARAM", "message": "duration 须为整数分钟"}
                )
            if duration < 0:
                duration = 0

            err, default_device, conn = await self._resolve_default_device(user_id)
            if err == "NO_DEVICE":
                return self._json(
                    {"success": False, "code": "NO_DEVICE", "message": "您还没有绑定任何设备，请先添加设备"}
                )
            if err == "NO_DEFAULT_DEVICE":
                return self._json(
                    {"success": False, "code": "NO_DEFAULT_DEVICE", "message": "您尚未设置默认设备"}
                )
            if err == "NO_WS_SERVER":
                return self._json(
                    {"success": False, "code": "NO_WS_SERVER", "message": "未配置 WebSocket 服务器"},
                    status=500,
                )
            if err == "DEVICE_OFFLINE" or conn is None:
                name = (default_device or {}).get("device_name") or ""
                return self._json(
                    {"success": False, "code": "DEVICE_OFFLINE", "message": f"默认设备「{name}」未在线"}
                )

            mcp_client = getattr(conn, "mcp_client", None)
            if mcp_client is None or not await mcp_client.is_ready():
                return self._json(
                    {"success": False, "code": "DEVICE_NOT_READY", "message": "设备 MCP 尚未就绪，请稍候重试"}
                )

            base = self._get_sleep_base_url()  # .../xiaozhi/sleep/download
            download_url = f"{base}/{scene_id}/manifest.json"
            # 20261105 下载基址来源纠正：随调下发容器绝对直链 + 清单绝对地址，
            # 设备以 theme_pack_url 直链为下载地址权威（不再依赖设备编译期 OTA 基址拼装）。
            pack_url = f"{base}/{scene_id}/sleep_{scene_id}.sltp"
            list_url = base.replace("/xiaozhi/sleep/download", "/xiaozhi/sleep/list")
            # 先停旧泵，避免叠加
            await self._stop_local_pump(conn)
            await call_mcp_tool(
                conn, mcp_client, MCP_SLEEP_START_TOOL,
                {"url": download_url, "theme_pack_url": pack_url,
                 "list_url": list_url, "duration": duration},
                skip_has_tool=True, timeout=MCP_SLEEP_CALL_TIMEOUT,
            )
            # 设备已受理：起音乐转码泵并记播放状态
            pump = SleepMusicPump(conn, music_abs, scene_id)
            conn.sleep_music_pump = pump
            conn.sleep_state = {"scene_id": scene_id, "state": "playing", "reason": "start"}
            asyncio.create_task(self._pump_guard(pump))
            self.logger.bind(tag=TAG).info(
                f"已向设备 {conn.device_id} 下发睡眠模式 scene={scene_id} duration={duration}"
            )
            return self._json({"success": True, "code": "OK", "message": "已下发睡眠模式"})
        except Exception as e:
            err = str(e)
            if "不存在" in err or "Unknown tool" in err:
                return self._json(
                    {"success": False, "code": "DEVICE_NOT_SUPPORTED", "message": "设备未注册睡眠工具，请升级固件"}
                )
            self.logger.bind(tag=TAG).warning(f"下发睡眠模式失败: {e}")
            return self._json({"success": False, "code": "PUSH_FAILED", "message": f"下发失败: {err}"})

    async def _pump_guard(self, pump: SleepMusicPump):
        """后台起泵；失败时清理播放状态。"""
        try:
            await pump.start()
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"睡眠音乐泵启动失败: {e}")
            conn = pump.conn
            if getattr(conn, "sleep_music_pump", None) is pump:
                conn.sleep_music_pump = None
                conn.sleep_state = {"scene_id": pump.scene_id, "state": "stopped", "reason": "error"}

    async def handle_stop(self, request):
        """GET /xiaozhi/sleep/stop：下发退出睡眠模式。"""
        try:
            user_id = self._current_user_id(request)
            if not user_id:
                return self._json(
                    {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                    status=401,
                )
            err, default_device, conn = await self._resolve_default_device(user_id)
            if err is not None or conn is None:
                name = (default_device or {}).get("device_name") or ""
                code = err if err in ("NO_DEVICE", "NO_DEFAULT_DEVICE", "NO_WS_SERVER") else "DEVICE_OFFLINE"
                return self._json({"success": False, "code": code, "message": f"默认设备「{name}」不可达"})
            mcp_client = getattr(conn, "mcp_client", None)
            if mcp_client is None or not await mcp_client.is_ready():
                return self._json(
                    {"success": False, "code": "DEVICE_NOT_READY", "message": "设备 MCP 尚未就绪"}
                )
            await self._stop_local_pump(conn)
            await call_mcp_tool(
                conn, mcp_client, MCP_SLEEP_STOP_TOOL, {}, skip_has_tool=True,
                timeout=MCP_SLEEP_CALL_TIMEOUT,
            )
            conn.sleep_state = {
                "scene_id": (getattr(conn, "sleep_state", None) or {}).get("scene_id"),
                "state": "stopped", "reason": "manual",
            }
            return self._json({"success": True, "code": "OK", "message": "已下发停止睡眠"})
        except Exception as e:
            err = str(e)
            if "不存在" in err or "Unknown tool" in err:
                return self._json(
                    {"success": False, "code": "DEVICE_NOT_SUPPORTED", "message": "设备未注册睡眠工具"}
                )
            self.logger.bind(tag=TAG).warning(f"停止睡眠失败: {e}")
            return self._json({"success": False, "code": "PUSH_FAILED", "message": f"停止失败: {err}"})

    async def handle_theme_update(self, request):
        """GET /xiaozhi/sleep/theme/update/{scene_id}：向默认设备下发睡眠主题包（容器直链）。

        移动端「更换睡眠主题」入口 → 服务端下发 xiaozhi 消息
        {"type":"xiaozhi","action":"update_sleep_theme","url":<容器直链>} →
        设备下载-校验-解包-翻槽后热替换生效（无需重启，20261103_sleep-theme-package）。
        """
        try:
            user_id = self._current_user_id(request)
            if not user_id:
                return self._json(
                    {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                    status=401,
                )
            scene_id = request.match_info.get("scene_id", "")
            abs_dir, _ = self._resolve_scene_dir(scene_id)
            if abs_dir is None:
                return self._json(
                    {"success": False, "code": "SCENE_NOT_FOUND",
                     "message": f"睡眠场景 '{scene_id}' 不存在"}
                )
            # 容器直链（单主题单文件容器 SLTP v1，data-model §5.1）
            pack_name = None
            for entry in self._load_index().get("assets", []):
                if entry.get("id") == scene_id:
                    pack_name = entry.get("pack") or f"sleep_{scene_id}.sltp"
                    break
            if not pack_name:
                return self._json(
                    {"success": False, "code": "SCENE_NOT_FOUND",
                     "message": f"睡眠场景 '{scene_id}' 未登记主题包容器"}
                )
            pack_path = os.path.join(abs_dir, pack_name)
            if not os.path.isfile(pack_path):
                return self._json(
                    {"success": False, "code": "THEME_PACK_MISSING",
                     "message": f"睡眠场景 '{scene_id}' 的主题包容器缺失（{pack_name}）"}
                )
            pack_url = f"{self._get_sleep_base_url()}/{scene_id}/{pack_name}"

            err, default_device, conn = await self._resolve_default_device(user_id)
            if err == "NO_DEVICE":
                return self._json(
                    {"success": False, "code": "NO_DEVICE", "message": "您还没有绑定任何设备，请先添加设备"}
                )
            if err == "NO_DEFAULT_DEVICE":
                return self._json(
                    {"success": False, "code": "NO_DEFAULT_DEVICE", "message": "您尚未设置默认设备"}
                )
            if err == "NO_WS_SERVER":
                return self._json(
                    {"success": False, "code": "NO_WS_SERVER", "message": "未配置 WebSocket 服务器"},
                    status=500,
                )
            if err == "DEVICE_OFFLINE" or conn is None:
                name = (default_device or {}).get("device_name") or ""
                return self._json(
                    {"success": False, "code": "DEVICE_OFFLINE", "message": f"默认设备「{name}」未在线"}
                )

            from core.utils.textUtils import send_xiaozhi
            await send_xiaozhi(conn, pack_url, action="update_sleep_theme")
            return self._json(
                {"success": True, "code": "OK", "scene_id": scene_id, "url": pack_url,
                 "message": "已下发睡眠主题包，设备下载校验后自动生效"}
            )
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"下发睡眠主题包失败: {e}")
            return self._json(
                {"success": False, "code": "PUSH_FAILED", "message": f"下发失败: {e}"}
            )

    async def handle_status(self, request):
        """GET /xiaozhi/sleep/status：默认设备当前睡眠播放状态。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(
                {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                status=401,
            )
        err, _, conn = await self._resolve_default_device(user_id)
        state = {"state": "stopped", "scene_id": None}
        if err is None and conn is not None:
            s = getattr(conn, "sleep_state", None)
            if s and s.get("state") in ("playing", "paused"):
                state = {"state": s.get("state"), "scene_id": s.get("scene_id")}
        return self._json({"success": True, "code": "OK", **state})

    @staticmethod
    async def _stop_local_pump(conn):
        pump = getattr(conn, "sleep_music_pump", None)
        if pump is not None:
            try:
                await pump.stop()
            except Exception as e:
                pump.logger.bind(TAG).warning(f"停止旧音乐泵失败: {e}")
            conn.sleep_music_pump = None
