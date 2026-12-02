# -*- coding: utf-8 -*-
"""设备时区设置语义端点（20261114_device-timezone，clock-theme xiaozhi-server-api.md §1.5）。

移动端 HTTP 路由：
    POST /xiaozhi/timezone   —— 请求体 {"timezone_offset": <int 分钟，东为正>}；
        JWT→用户→默认设备，把 timezone_offset 写入 t_devices.timezone_offset，
        对在线默认设备经 xiaozhi 通道下发 self.device.set_timezone（立即生效）；
        设备离线 → 仅落库、上线补发（sync_device_timezone_on_ready，仿闹钟 sync）。

响应契约（§1.5 冻结，legacy 形状与 clock_handler 同口径，经移动端 comm normalize 归一）：
    成功 {"success": true, "timezone_offset": <int>}
    失败 {"success": false, "code": ..., "message": ...}
        UNAUTHORIZED（HTTP 401）/ NO_DEVICE / NO_DEFAULT_DEVICE / BAD_REQUEST（HTTP 200）

设备上线补发（F-3 AC-32）：
    设备 MCP 就绪钩子（core/providers/tools/device_mcp/mcp_handler.py 工具列表获取完成后，
    惰性导入本模块防循环依赖，沿 sync_user_alarms_on_ready 同款编排）调用
    sync_device_timezone_on_ready(conn)：按 conn.device_id 读 t_devices.timezone_offset
    （缺省 480），经 xiaozhi 通道下发一次；任何失败仅记日志、不阻断设备 MCP 就绪流程。
"""
import asyncio
import json

from core.api.base_handler import BaseHandler
from core.user.database import get_session
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.user.models import Device

TAG = __name__
_MODULE_LOGGER = None


def _module_logger():
    """惰性取模块级 logger（import 期不触发 setup_logging 副作用）。"""
    global _MODULE_LOGGER
    if _MODULE_LOGGER is None:
        from config.logger import setup_logging

        _MODULE_LOGGER = setup_logging()
    return _MODULE_LOGGER


def log_timezone_downlink_failure(tag: str, device_id: str, reason: str):
    """时区下发失败告警单点（沿闹钟 log_alarm_downlink_failure 口径）。"""
    _module_logger().bind(tag=tag).warning(
        f"设备时区下发失败 device={device_id}: {reason}"
    )


class TimezoneHandler(BaseHandler):
    """设备时区设置端点：保存落库 + 在线下发（AC-32）+ 上线补发编排。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        # 保留 websocket_server 引用，用于解析默认设备在线连接（下发链）
        self.ws_server = websocket_server
        self.device_service = DeviceService()

    # ------------------------------------------------------------------
    # legacy 响应体（§1.5 冻结契约）：成功 {"success": true, ...}；
    # 失败 {"success": false, "code", "message"}；仅 UNAUTHORIZED 为 HTTP 401。
    # ------------------------------------------------------------------

    def _ok(self, data=None):
        body = {"success": True}
        body.update(data or {})
        return self._json(body)

    def _fail(self, code, message):
        status = 401 if code == "UNAUTHORIZED" else 200
        return self._json({"success": False, "code": code, "message": message}, status=status)

    # ------------------------------------------------------------------
    # 用户 / 请求体 / 设备解析（沿 RemindHandler 同款口径，生产同构）
    # ------------------------------------------------------------------

    def _user_id(self, request):
        """优先取统一鉴权中间件注入的 user_id，单测/直调时回退 JWT 解析。"""
        try:
            uid = request.get("user_id")
        except (AttributeError, TypeError):
            uid = None
        if uid:
            try:
                return int(uid)
            except (TypeError, ValueError):
                return None
        auth = (
            request.headers.get("Authorization", "")
            if hasattr(request, "headers")
            else ""
        )
        token = auth[7:].strip() if auth.startswith("Bearer ") else auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    @staticmethod
    async def _body(request) -> dict:
        """解析 JSON 请求体；非法/空体按空对象处理（缺参路径统一报 BAD_REQUEST）。"""
        try:
            data = await request.json()
        except Exception:
            return {}
        return data if isinstance(data, dict) else {}

    async def _default_device(self, user_id: int):
        """解析当前用户默认设备（复用 DeviceService.list_devices，生产同构）。

        返回 (device_id, device_name, code, msg)；code 非 None 即失败
        （NO_DEVICE / NO_DEFAULT_DEVICE，沿用既有 RemindHandler 口径文案）。
        """
        loop = asyncio.get_event_loop()
        devices_result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, set()
        )
        user_devices = (
            devices_result.get("devices") or [] if devices_result.get("success") else []
        )
        if len(user_devices) == 0:
            return None, None, "NO_DEVICE", "您还没有绑定任何设备，请先添加设备"
        default_device = next((d for d in user_devices if d.get("is_default")), None)
        if default_device is None:
            return None, None, "NO_DEFAULT_DEVICE", "您尚未设置默认设备，请先设置默认设备"
        return default_device.get("device_id"), (
            default_device.get("device_name") or default_device.get("device_id")
        ), None, None

    def _find_connection(self, device_id: str):
        """在已连接设备中找默认设备连接（同步快照取连接列表）；未在线返回 None。"""
        if self.ws_server is None:
            return None
        connections = list(getattr(self.ws_server, "_connections", []))
        for conn in connections:
            if getattr(conn, "device_id", None) == device_id:
                return conn
        return None

    # ------------------------------------------------------------------
    # 保存端点（§1.5：POST /xiaozhi/timezone）
    # ------------------------------------------------------------------

    async def handle_save(self, request):
        """POST /xiaozhi/timezone：保存设备时区偏移并下发在线默认设备（AC-32）。

        失败语义：未携带/失效令牌 → UNAUTHORIZED（HTTP 401）；无默认设备 →
        NO_DEVICE / NO_DEFAULT_DEVICE；timezone_offset 越界或非法 → BAD_REQUEST
        （不写库、不下发）；设备离线 → 仅落库、上线补发。
        """
        # 惰性导入（plugins_func 侧与 core.api 双向解耦，防循环依赖）
        from plugins_func.functions.set_device_timezone import (
            is_valid_timezone_offset,
            send_device_timezone,
        )

        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        payload = await self._body(request)
        offset = payload.get("timezone_offset")
        if not is_valid_timezone_offset(offset):
            # 越界/非法：不写库、不下发（AC-32 / AC-33 同口径）
            return self._fail("BAD_REQUEST", "timezone_offset 非法（需为 [-86400, 86400] 内整数分钟，东为正）")

        device_id, _name, code, msg = await self._default_device(user_id)
        if code is not None:
            return self._fail(code, msg)

        # 落库（t_devices.timezone_offset，迁移 V20261114112947 列；data-model.md §5.3.4）
        session = get_session()
        try:
            device = session.query(Device).filter_by(device_id=device_id).first()
            if device is None:
                return self._fail("NO_DEVICE", "您还没有绑定任何设备，请先添加设备")
            device.timezone_offset = offset
            session.commit()
        except Exception as e:
            session.rollback()
            self.logger.bind(tag=TAG).error(f"保存设备时区失败: {e}")
            return self._fail("ERROR", f"保存设备时区失败: {e}")
        finally:
            session.close()

        # 在线下发（在线设备经 xiaozhi 通道下发一次；离线仅落库待上线补发）
        sent = False
        conn = self._find_connection(device_id)
        if conn is not None:
            try:
                sent = await send_device_timezone(conn, offset)
            except Exception as e:
                log_timezone_downlink_failure(TAG, device_id, f"保存下发编排异常: {e}")
        if not sent:
            self.logger.bind(tag=TAG).info(
                f"设备 {device_id} 离线或下发失败，已落库待上线补发 offset={offset}"
            )
        return self._ok({"timezone_offset": offset})


async def sync_device_timezone_on_ready(conn) -> bool:
    """设备 MCP 就绪钩子（AC-32 · T54）：服务端为配置真相，就绪后补发一次时区。

    经 conn.device_id 解析归属设备（与 sync_user_alarms_on_ready 同源口径），读取
    t_devices.timezone_offset（缺省 480）并经 xiaozhi 通道下发
    self.device.set_timezone 帧；任何失败仅记日志、不阻断设备 MCP 就绪流程；
    由 core/providers/tools/device_mcp/mcp_handler.py 工具列表获取完成后调用
    （惰性导入方，防循环依赖）。每设备每次上线恰一次（就绪钩子每连接恰触发一次）。
    """
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        return False
    try:
        from plugins_func.functions.set_device_timezone import build_set_timezone_frame

        session = get_session()
        try:
            device = session.query(Device).filter_by(device_id=device_id).first()
        finally:
            session.close()
        if device is None:
            _module_logger().bind(tag=TAG).info(
                f"设备 MCP 就绪但未绑定用户，跳过时区补发 device={device_id}"
            )
            return False
        offset = device.timezone_offset if device.timezone_offset is not None else 480
        frame = build_set_timezone_frame(offset)
        await conn.websocket.send(json.dumps(frame))
        _module_logger().bind(tag=TAG).info(
            f"设备上线补发时区设置 device={device_id} offset={offset}"
        )
        return True
    except Exception as e:
        # 就绪钩子兜底：补发异常不阻断设备 MCP 就绪流程
        _module_logger().bind(tag=TAG).warning(
            f"设备上线时区补发失败（不阻断就绪流程）device={device_id}: {e}"
        )
        return False
