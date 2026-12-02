"""AI 设置端点（specs/specs/moecat-ai API-1）：按需拉取 + 响应回填、零存储。

对外契约（API-1，20261121_ai-settings-relocate 改写）：
  GET  /xiaozhi/ai/settings            聚合取值（volume/brightness/rgb + language）
  POST /xiaozhi/ai/settings/volume     {v:number} 0–100 夹紧 → device.set_volume
  POST /xiaozhi/ai/settings/brightness {v:number} 0–100 夹紧 → device.set_brightness
  POST /xiaozhi/ai/settings/rgb        {r,g,b} 各 0–255 夹紧 → device.set_ambient_light
  POST /xiaozhi/ai/settings/language   {language:string} 清单枚举校验 → device.set_language
  GET  /xiaozhi/ai/languages           语言清单（data/ai_languages.json 静态定义，20261121 新增 §1.15）

方言端点 POST /xiaozhi/ai/settings/dialect 已删除（CHK-5 落定：直接删除不做兼容，
方言能力由聊天输出语言替代，见 server-api §1.15）。

失败语义（API-1）：缺参 / 类型非法 / 非枚举 → INVALID_PARAM 且不下发工具调用；
无默认设备 / 设备离线 / 工具不存在 / 回执 isError / 回包解析失败 / 超时 →
SERVER_ERROR +「设备离线或不可达」（CHK-8：不新增 DEVICE_OFFLINE 码）；不排队、
不重试、不落库、不造值（AC-3 / AC-23）。鉴权复用全局 JWT 中间件注入的
request["user_id"]，handler 不另写第二套解析。

零存储红线（TBL-2 / AC-16 / AC-22 / AC-142）：本 handler 全程无 DB 读写、无缓存、
无文件写入；语言值唯一真源在设备端 NVS（服务端连接上下文中的 client_language
为 hello 帧上报的运行时镜像，随连接消失，非持久化）。单次请求内的局部变量随请求
结束消失，进程重启后由按需拉取重新取得设备真值。
"""

import asyncio

from aiohttp import web

from core.api.ai_languages import get_language_ids, load_ai_languages
from core.api.base_handler import BaseHandler
from core.providers.tools.device_mcp.ai_settings_fetch import (
    fetch_device_settings,
    set_device_ambient_light,
    set_device_brightness,
    set_device_language,
    set_device_volume,
)
from core.user.device import DeviceService

TAG = __name__

# 统一失败语义（API-1 / CHK-8）：设备侧一切失败共用 SERVER_ERROR + 同一 message
OFFLINE_MESSAGE = "设备离线或不可达"

_PERCENT_LOW, _PERCENT_HIGH = 0, 100
_CHANNEL_LOW, _CHANNEL_HIGH = 0, 255


class _InvalidParam(Exception):
    """端点参数校验失败（缺参 / 类型非法 / 非枚举），转 INVALID_PARAM 失败态。"""


class AiSettingsHandler(BaseHandler):
    """AI 设置端点：移动端取值 / 设置意图 ↔ 设备工具调用的零存储纯转发管道。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.ws_server = websocket_server
        self.device_service = DeviceService()

    # ───────────────────────── 响应辅助 ─────────────────────────
    def _fail(self, code: str, message: str, status: int = 200):
        """统一失败响应体 {ok:false, code, message}（码表单源见 moecat-app server 份 §4.1）。"""
        return self._json({"ok": False, "code": code, "message": message}, status)

    # ───────────────────────── 内部工具 ─────────────────────────
    async def _resolve_default_conn(self, user_id: int):
        """默认设备与在线连接解析（复用 _resolve_default_conn_async 同构范式）。

        返回 (conn, mcp_client)；解析不出默认设备或设备不在线返回 (None, None)，
        失败语义由调用方统一转 SERVER_ERROR（API-1 / CHK-8，不用 NO_DEVICE 等细码）。
        连接选择走 BaseHandler.select_device_connection（require_mcp=True）：
        最新连接优先 + 存活粗判 + MCP 就绪检查，规避同 device_id 陈旧半死连接。
        """
        if self.ws_server is None:
            return None, None
        loop = asyncio.get_running_loop()
        devices_result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, set()
        )
        user_devices = (
            devices_result.get("devices") or [] if devices_result.get("success") else []
        )
        default_device = next((d for d in user_devices if d.get("is_default")), None)
        if default_device is None:
            return None, None
        default_id = default_device.get("device_id")
        target_conn = await self.select_device_connection(
            self.ws_server, default_id, require_mcp=True
        )
        if target_conn is None:
            # 诊断埋点：标记本次取值未选中任何连接（默认设备离线 / 无默认设备 /
            # 候选连接被就绪或可疑判据跳过）。仅观测，不改变失败语义。
            self.logger.bind(tag=TAG).info(
                f"[AI-SETTINGS-DIAG] 未选中连接 default_id={default_id} user_id={user_id}"
            )
            return None, None
        # 诊断埋点：记录本次取值选中的具体连接及其 MCP 状态，用于对照设备回执
        # 与超时日志，判定是「选错连接」还是「选对但设备不回执」。仅观测。
        diag_mcp = getattr(target_conn, "mcp_client", None)
        diag_suspect = await diag_mcp.is_suspect() if diag_mcp is not None else None
        self.logger.bind(tag=TAG).info(
            f"[AI-SETTINGS-DIAG] 选中连接 default_id={default_id} "
            f"conn_id={id(target_conn)} ready={getattr(diag_mcp, 'ready', None)} "
            f"suspect={diag_suspect} tools={len(getattr(diag_mcp, 'tools', {}) or {})}"
        )
        return target_conn, diag_mcp

    async def _read_body(self, request) -> dict:
        """解析 JSON 请求体；非对象 / 坏 JSON → _InvalidParam（类型非法口径）。"""
        try:
            body = await request.json()
        except Exception:
            raise _InvalidParam("请求体须为 JSON 对象")
        if not isinstance(body, dict):
            raise _InvalidParam("请求体须为 JSON 对象")
        return body

    def _coerce_percent(self, value, name: str) -> int:
        """整数入参校验与夹紧（AC-6）：缺参/类型错 → _InvalidParam；越界夹紧到 0–100。"""
        if value is None or isinstance(value, bool):
            raise _InvalidParam(f"缺少或非法参数: {name}")
        if isinstance(value, float):
            if not value.is_integer():
                raise _InvalidParam(f"参数须为整数: {name}")
            value = int(value)
        if not isinstance(value, int):
            raise _InvalidParam(f"参数须为数字: {name}")
        return max(_PERCENT_LOW, min(_PERCENT_HIGH, value))

    def _coerce_channel(self, value, name: str) -> int:
        """RGB 单通道入参校验与夹紧（AC-6）：越界夹紧到 0–255。"""
        if value is None or isinstance(value, bool):
            raise _InvalidParam(f"缺少或非法参数: {name}")
        if isinstance(value, float):
            if not value.is_integer():
                raise _InvalidParam(f"参数须为整数: {name}")
            value = int(value)
        if not isinstance(value, int):
            raise _InvalidParam(f"参数须为数字: {name}")
        return max(_CHANNEL_LOW, min(_CHANNEL_HIGH, value))

    def _device_fail(self) -> "web.Response":
        return self._fail("SERVER_ERROR", OFFLINE_MESSAGE)

    def _heal_suspect_connection(self, conn) -> None:
        """MCP 调用超时后的链路自愈：后台关闭可疑连接，收敛陈旧连接残留窗口。

        30s 无回执的连接对本链路已不可用：多半是设备重启后的半开 TCP（服务端
        ping_timeout=None 保活不判死，死链由 connection.py link_idle_timeout 兜底
        关闭，期间残留数分钟，每次请求都 30s 挂死）。只关传输层，连接主循环随后
        走既有收尾路径（注销连接索引 + 资源清理），设备侧自行重连。调度为后台
        任务，不阻塞当前响应；对活跃但偶发慢响应的设备，重连代价可接受
        （本次请求本已失败，不重试不排队）。
        """
        if conn is None:
            return
        ws = getattr(conn, "websocket", None)
        close = getattr(ws, "close", None)
        if not callable(close):
            return

        async def _close():
            try:
                # websockets 14.x（本服务设备连接所用库）：Connection.close 只收
                # (code, reason)，没有 fail()/close_timeout 参数；半开 TCP 的等待
                # 时长由实例属性 close_timeout（默认 10s）控制，且 close() 执行时
                # 实时读取该属性——故先缩短到 1s 再 close，加速收敛不长时间挂起。
                try:
                    ws.close_timeout = 1
                except AttributeError:
                    pass
                await close()
            except Exception as e:
                self.logger.bind(tag=TAG).warning(
                    f"关闭超时可疑连接失败: {type(e).__name__}: {e}"
                )

        asyncio.get_running_loop().create_task(_close())

    # ───────────────────────── GET 聚合取值 ─────────────────────────
    async def handle_get_settings(self, request):
        """GET /xiaozhi/ai/settings —— 进屏聚合取值（AC-18 / AC-21）。

        向默认设备依次调用三个读取工具各 1 次并聚合返回；任一失败整体失败态，
        无部分返回、不造值（AC-23）。20261121 增量（CHK-2 落定）：响应增 language
        字段（CHK-6：不新增端点，与音量/亮度同帧聚合）——值取连接上下文
        client_language（hello 帧上报的运行时镜像，AC-143 按设备取用）；设备未上报
        时为 null（未知态语义，移动端呈无选中卡）。
        """
        conn = None  # 提前声明：超时自愈分支需引用（解析前异常时不触发关闭）
        try:
            user_id = request.get("user_id")
            if not user_id:
                return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
            conn, mcp_client = await self._resolve_default_conn(user_id)
            if conn is None or mcp_client is None:
                return self._device_fail()
            settings = await fetch_device_settings(conn, mcp_client)
            # 语言值不走设备工具读取：hello 帧上报镜像即真值（§1.25 读取段）
            settings["language"] = getattr(conn, "client_language", None)
            return self._json({"ok": True, "data": settings})
        except TimeoutError:
            # 超时 = 链路不可用（多为半开 TCP）：先触发自愈再统一失败态（不重试不排队）
            self.logger.bind(tag=TAG).warning("AI 设置聚合取值失败: TimeoutError")
            self._heal_suspect_connection(conn)
            return self._device_fail()
        except (RuntimeError, ValueError) as e:
            self.logger.bind(tag=TAG).warning(f"AI 设置聚合取值失败: {type(e).__name__}")
            return self._device_fail()
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"AI 设置聚合取值异常: {type(e).__name__}: {e}")
            return self._fail("SERVER_ERROR", "服务内部错误", status=500)

    # ───────────────────────── POST 单项设置 ─────────────────────────
    async def _handle_set(self, request, flow):
        """set 端点公共骨架：鉴权 → 参数校验（拒绝即零下发）→ 默认设备 → 工具调用。

        校验失败（_InvalidParam）发生在任何设备调用之前（工具调用数 0，IT-3）；
        设备侧失败（RuntimeError/ValueError/TimeoutError）统一转 SERVER_ERROR 失败态，
        不排队不重试（AC-3）。
        """
        conn = None  # 提前声明：超时自愈分支需引用（解析前异常时不触发关闭）
        try:
            user_id = request.get("user_id")
            if not user_id:
                return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
            body = await self._read_body(request)
            conn, mcp_client = await self._resolve_default_conn(user_id)
            if conn is None or mcp_client is None:
                return self._device_fail()
            data = await flow(conn, mcp_client, body)
            return self._json({"ok": True, "data": data})
        except _InvalidParam as e:
            return self._fail("INVALID_PARAM", str(e))
        except TimeoutError:
            # 超时 = 链路不可用（多为半开 TCP）：先触发自愈再统一失败态（不重试不排队）
            self.logger.bind(tag=TAG).warning("AI 设置下发失败（设备侧）")
            self._heal_suspect_connection(conn)
            return self._device_fail()
        except (RuntimeError, ValueError):
            self.logger.bind(tag=TAG).warning("AI 设置下发失败（设备侧）")
            return self._device_fail()
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"AI 设置下发异常: {type(e).__name__}: {e}")
            return self._fail("SERVER_ERROR", "服务内部错误", status=500)

    async def handle_set_volume(self, request):
        """POST /xiaozhi/ai/settings/volume —— 音量设置（AC-1/AC-3，确认值回填）。"""
        return await self._handle_set(request, self._set_volume_flow)

    async def handle_set_brightness(self, request):
        """POST /xiaozhi/ai/settings/brightness —— 亮度设置（AC-4/AC-6，确认值回填）。"""
        return await self._handle_set(request, self._set_brightness_flow)

    async def handle_set_rgb(self, request):
        """POST /xiaozhi/ai/settings/rgb —— 氛围灯三通道整体设置（AC-7/AC-8）。"""
        return await self._handle_set(request, self._set_rgb_flow)

    async def _set_volume_flow(self, conn, mcp_client, body) -> dict:
        v = self._coerce_percent(body.get("v"), "v")
        confirmed = await set_device_volume(conn, mcp_client, v)
        return {"volume": confirmed}

    async def _set_brightness_flow(self, conn, mcp_client, body) -> dict:
        v = self._coerce_percent(body.get("v"), "v")
        confirmed = await set_device_brightness(conn, mcp_client, v)
        return {"brightness": confirmed}

    async def _set_rgb_flow(self, conn, mcp_client, body) -> dict:
        r = self._coerce_channel(body.get("r"), "r")
        g = self._coerce_channel(body.get("g"), "g")
        b = self._coerce_channel(body.get("b"), "b")
        confirmed = await set_device_ambient_light(conn, mcp_client, r, g, b)
        return {"rgb": {"r": confirmed[0], "g": confirmed[1], "b": confirmed[2]}}

    # ───────────────────────── GET 语言清单（20261121 §1.15） ─────────────────────────
    async def handle_get_languages(self, request):
        """GET /xiaozhi/ai/languages —— 语言清单（静态定义读取，零业务态）。

        返回 data/ai_languages.json 声明的清单，每项 {id, name, icon}（AC-139 前置：
        移动端语言卡 name/icon 数据源，端上零硬编码）。鉴权复用全局中间件。
        """
        try:
            user_id = request.get("user_id")
            if not user_id:
                return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)
            return self._json({"ok": True, "data": {"languages": load_ai_languages()}})
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"语言清单读取异常: {type(e).__name__}: {e}")
            return self._fail("SERVER_ERROR", "服务内部错误", status=500)

    # ───────────────────────── POST 语言设置（20261121 §1.15） ─────────────────────────
    async def handle_set_language(self, request):
        """POST /xiaozhi/ai/settings/language —— 聊天输出语言设置（AC-10/AC-12/AC-143）。

        清单枚举校验（非清单值 INVALID_PARAM 零下发）→ device.set_language 工具调用
        写设备 NVS → 确认值回填响应 data；同时更新连接上下文 client_language 使当前
        会话即时生效（prompt 渲染取设备上报值，T50）。服务端零持久化（AC-142）。
        """
        return await self._handle_set(request, self._set_language_flow)

    async def _set_language_flow(self, conn, mcp_client, body) -> dict:
        language = body.get("language")
        if not isinstance(language, str) or language not in get_language_ids():
            raise _InvalidParam("语言取值非法")
        confirmed = await set_device_language(conn, mcp_client, language)
        # 当前连接上下文同步（运行时镜像，随连接消失；设备下次 hello 亦会携带）
        setattr(conn, "client_language", confirmed)
        return {"language": confirmed}
