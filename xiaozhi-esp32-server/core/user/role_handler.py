# -*- coding: utf-8 -*-
"""小智角色 HTTP 接口（20261115_xiaozhi-role F-19，server-api §1.10/§1.11）。

路由前缀：/xiaozhi/app/roles
    GET  /xiaozhi/app/roles        角色清单（仅 enabled，需登录）
    POST /xiaozhi/app/roles/bind   设备绑定/更换/解绑角色（需登录）

鉴权：Authorization: Bearer <JWT>（同 DeviceHandler 模式）。
响应体：统一响应体 {ok, code?, message?, data?}（moecat-app server 份 §4.1
既有码表，零新增码：INVALID_PARAM / UNAUTHORIZED / NOT_FOUND / SERVER_ERROR）。
绑定成功且设备在线时，把最新人设文本热更新到其所有在线连接
（复用 device_handler._push_role_to_live 同构口径，AC-121）。
"""
from typing import Optional

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.jwt_util import decode_token
from core.user.role_service import RoleService, resolve_device_persona

TAG = __name__


class RoleHandler(BaseHandler):
    """小智角色 HTTP 接口处理器。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.role_service = RoleService()
        self.websocket_server = websocket_server

    def _current_user_id(self, request) -> Optional[int]:
        """从 Authorization 头解析 JWT，返回当前用户 ID；失败返回 None。"""
        auth = request.headers.get("Authorization", "")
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

    def _unauthorized(self):
        return self._json(
            {"ok": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
            status=401,
        )

    def _bad_request(self, message: str):
        return self._json(
            {"ok": False, "code": "INVALID_PARAM", "message": message}, status=400
        )

    async def handle_list(self, request):
        """GET /xiaozhi/app/roles —— 角色清单（AC-105/AC-111）。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._unauthorized()
        result = self.role_service.list_roles()
        if not result.get("success"):
            return self._json(
                {"ok": False, "code": "SERVER_ERROR", "message": result.get("message", "查询失败")},
                status=500,
            )
        return self._json({"ok": True, "data": {"roles": result["roles"]}})

    async def handle_bind(self, request):
        """POST /xiaozhi/app/roles/bind —— 设备绑定角色（AC-106/AC-107）。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._unauthorized()
        try:
            body = await request.json()
        except Exception:
            return self._bad_request("请求体需为 JSON")
        if not isinstance(body, dict):
            return self._bad_request("请求体需为 JSON")

        device_id = (body.get("device_id") or "").strip()
        role_id = body.get("role_id")
        if not device_id:
            return self._bad_request("设备ID不能为空")
        # role_id 合法性：整数或 null（其余一律 400，AC-106）
        if role_id is not None and not isinstance(role_id, int):
            return self._bad_request("role_id 需为整数或 null")

        result = self.role_service.bind_role(user_id, device_id, role_id)
        if not result.get("success"):
            status = 404 if result.get("code") == "NOT_FOUND" else 400
            return self._json(
                {
                    "ok": False,
                    "code": result.get("code", "INVALID_PARAM"),
                    "message": result.get("message", "操作失败"),
                },
                status=status,
            )

        # 在线设备热更新人设（AC-121）：按绑定后的设备状态解析人设文本并推送
        self._push_persona_to_live(device_id)
        return self._json(
            {
                "ok": True,
                "data": {
                    "device_id": device_id,
                    "role_id": (result.get("device") or {}).get("role_id"),
                },
            }
        )

    def _push_persona_to_live(self, device_id: str) -> None:
        """把最新人设文本热更新到该设备的所有在线连接（同构 device_handler 口径）。"""
        ws = self.websocket_server
        if ws is None:
            return
        try:
            persona = resolve_device_persona(device_id) or ""
            for conn in getattr(ws, "_connections", []):
                if getattr(conn, "device_id", None) == device_id and hasattr(
                    conn, "apply_device_role"
                ):
                    try:
                        conn.apply_device_role(persona)
                    except Exception as e:
                        self.logger.bind(tag=TAG).warning(f"热更新设备角色失败: {e}")
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析设备人设失败: {e}")
