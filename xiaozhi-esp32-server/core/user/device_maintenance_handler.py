# -*- coding: utf-8 -*-
"""设备维护 App 接口（20261202_device-info-align 第二轮，moecat-device server 份 S-4）。

路由：GET /xiaozhi/device/firmware、POST /xiaozhi/device/upgrade、
POST /xiaozhi/device/factory-reset。统一响应体 + JWT 鉴权 + 设备归属校验；
命令下发复用 WebSocketServer.send_to_device + future 等待（10s，7a 采纳）。
"""
import asyncio
import glob
import json
import os
import re
from typing import Optional

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.api.maintenance_forward import (
    clear_pending,
    get_upgrade_status,
    register_pending,
)
from core.api.ota_handler import _is_higher_version
from core.user.jwt_util import decode_token

TAG = __name__
COMMAND_TIMEOUT = 10.0  # 7a 全按推荐：命令应答超时 10s


class DeviceMaintenanceHandler(BaseHandler):
    """版本查询 / 立即升级 / 恢复出厂三个 App 接口。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.websocket_server = websocket_server

    def _current_user_id(self, request) -> Optional[int]:
        auth = request.headers.get("Authorization", "")
        token = auth[7:].strip() if auth.startswith("Bearer ") else auth.strip()
        if not token:
            return None
        try:
            sub = decode_token(token, self.config).get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    def _device_for_user(self, device_id: str, user_id: int):
        """返回 (model, firmware_version)；设备不属于当前用户返回 None。"""
        if not device_id or user_id is None:
            return None
        try:
            from core.user.database import get_session
            from core.user.models import Device

            with get_session() as session:
                row = (
                    session.query(Device.model, Device.firmware_version)
                    .filter(Device.device_id == device_id, Device.user_id == user_id)
                    .first()
                )
                return (row[0], row[1]) if row else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"查询设备固件信息失败: {e}")
            return None

    def _latest_version(self, model: Optional[str]) -> Optional[str]:
        """按型号取固件仓库最高版本（与 ota_handler 文件命名口径一致）。"""
        if not model:
            return None
        bin_dir = self.config.get("firmware_bin_dir") or self.config.get("bin_dir") or "data/bin"
        versions = []
        for path in glob.glob(os.path.join(bin_dir, "*.bin")):
            m = re.match(r"^" + re.escape(model) + r"_([0-9][A-Za-z0-9.\-_]*)\.bin$", os.path.basename(path))
            if m:
                versions.append(m.group(1))
        return max(versions, key=lambda v: [int(x) for x in re.findall(r"\d+", v)] or [0]) if versions else None

    async def handle_firmware(self, request):
        user_id = self._current_user_id(request)
        if user_id is None:
            return web.json_response({"ok": False, "message": "未登录或登录态已失效"}, status=401)
        device_id = request.query.get("device_id", "")
        row = self._device_for_user(device_id, user_id)
        if row is None:
            return web.json_response(
                {"ok": False, "code": "DEVICE_NOT_FOUND", "message": "设备不存在或不属于当前用户"},
                status=404,
            )
        model, current = row
        latest = self._latest_version(model)
        has_update = bool(
            current and latest and latest != current and _is_higher_version(latest, current)
        )
        return web.json_response(
            {
                "ok": True,
                "data": {
                    "current_version": current,
                    "latest_version": latest,
                    "has_update": has_update,
                },
            }
        )

    async def _issue_command(self, request, cmd: str, result_status: str) -> web.Response:
        user_id = self._current_user_id(request)
        if user_id is None:
            return web.json_response({"ok": False, "message": "未登录或登录态已失效"}, status=401)
        try:
            body = await request.json()
        except Exception:
            return web.json_response({"ok": False, "message": "请求体需为 JSON"})
        device_id = str(body.get("device_id", ""))
        if self._device_for_user(device_id, user_id) is None:
            return web.json_response(
                {"ok": False, "code": "DEVICE_NOT_FOUND", "message": "设备不存在或不属于当前用户"},
                status=404,
            )
        server = self.websocket_server
        if server is None or device_id not in await server.get_online_device_ids():
            return web.json_response({"ok": False, "code": "DEVICE_OFFLINE", "message": "设备不在线"})

        loop = asyncio.get_running_loop()
        future = loop.create_future()
        register_pending(device_id, future)
        try:
            sent = await server.send_to_device(
                device_id, json.dumps({"type": cmd, "payload": {}}, ensure_ascii=False)
            )
            if not sent:
                return web.json_response({"ok": False, "code": "DEVICE_OFFLINE", "message": "设备不在线"})
            result = await asyncio.wait_for(future, timeout=COMMAND_TIMEOUT)
        except asyncio.TimeoutError:
            return web.json_response({"ok": False, "code": "DEVICE_NO_RESPONSE", "message": "设备未应答"})
        finally:
            clear_pending(device_id, future)

        if result == "accepted":
            if cmd == "ota_trigger":
                from core.api.maintenance_forward import set_upgrade_status

                set_upgrade_status(device_id, "triggered")
            return web.json_response({"ok": True, "data": {"status": result_status}})
        if result == "rejected":
            return web.json_response({"ok": False, "code": "DEVICE_REJECTED", "message": "设备拒绝命令"})
        return web.json_response({"ok": False, "code": "DEVICE_RESET_FAILED", "message": "设备执行失败"})

    async def handle_upgrade(self, request):
        return await self._issue_command(request, "ota_trigger", "triggered")

    async def handle_factory_reset(self, request):
        return await self._issue_command(request, "factory_reset", "issued")

    def handle_options(self, request):
        return web.Response(status=204)
