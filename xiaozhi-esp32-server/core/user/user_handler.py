# -*- coding: utf-8 -*-
"""用户注册 / 登录的 aiohttp HTTP 接口（统一响应体）。

路由前缀：/xiaozhi/user
    POST /xiaozhi/user/register   注册（既有端点，前端本条不调用）
    POST /xiaozhi/user/login      登录（手机号 + 验证码，登录即注册）
    POST /xiaozhi/user/sms        发送短信验证码（接口预留，本期零短信通道）
"""
import asyncio

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.login import UserLogin
from core.user.register import UserRegister

TAG = __name__


class UserHandler(BaseHandler):
    """用户 HTTP 接口处理器。

    `_json` 统一收口到 BaseHandler（CHK-19① 定稿），本类不再自定义序列化。
    """

    def __init__(self, config: dict):
        super().__init__(config)
        self.register_service = UserRegister()
        self.login_service = UserLogin(config=config)

    def _ok(self, data: dict, status: int = 200) -> web.Response:
        """成功响应：{"ok": true, "data": ...}。"""
        return self._json({"ok": True, "data": data}, status=status)

    def _fail(self, code: str, message: str, status: int = 400) -> web.Response:
        """失败响应：{"ok": false, "code", "message"}，无 data。"""
        return self._json({"ok": False, "code": code, "message": message}, status=status)

    async def handle_register(self, request):
        """用户注册接口（响应体映射为统一形状，不留 success 兼容字段）。"""
        try:
            try:
                body = await request.json()
            except Exception:
                return self._fail("INVALID_PARAM", "请求体需为 JSON")

            username = body.get("username")
            password = body.get("password")
            email = body.get("email")
            nickname = body.get("nickname")

            if not username or not password:
                return self._fail("INVALID_PARAM", "缺少 username 或 password")

            loop = asyncio.get_event_loop()
            result = await loop.run_in_executor(
                None,
                self.register_service.register,
                username,
                password,
                email,
                nickname,
            )
            if not result.get("success"):
                code_value = result.get("code", "INVALID_PARAM")
                status = 409 if code_value == "CONFLICT" else 400
                return self._fail(code_value, result.get("message", "注册失败"), status=status)
            return self._ok({"user": result["user"]})
        except Exception as exc:
            self.logger.bind(tag=TAG).error(f"注册接口异常: {type(exc).__name__}")
            return self._fail("SERVER_ERROR", "服务器错误", status=500)

    async def handle_login(self, request):
        """手机号 + 验证码登录接口（登录即注册）。"""
        try:
            try:
                body = await request.json()
            except Exception:
                return self._fail("INVALID_PARAM", "请求体需为 JSON")

            phone = body.get("phone")
            code = body.get("code")

            loop = asyncio.get_event_loop()
            result = await loop.run_in_executor(
                None, self.login_service.login_by_phone, phone, code
            )
            if result.get("ok"):
                return self._ok(result["data"])
            code_value = result.get("code", "SERVER_ERROR")
            status = 401 if code_value == "UNAUTHORIZED" else (
                500 if code_value == "SERVER_ERROR" else 400
            )
            return self._fail(code_value, result.get("message", "登录失败"), status=status)
        except Exception as exc:
            self.logger.bind(tag=TAG).error(f"登录接口异常: {type(exc).__name__}")
            return self._fail("SERVER_ERROR", "服务器错误", status=500)

    async def handle_send_code(self, request):
        """发送短信验证码接口（预留）：校验手机号格式后按已受理应答，不下发短信。"""
        try:
            try:
                body = await request.json()
            except Exception:
                return self._fail("INVALID_PARAM", "请求体需为 JSON")

            phone = body.get("phone")

            loop = asyncio.get_event_loop()
            result = await loop.run_in_executor(
                None, self.login_service.send_sms_code, phone
            )
            if result.get("ok"):
                return self._ok(result["data"])
            return self._fail(
                result.get("code", "SERVER_ERROR"),
                result.get("message", "发送失败"),
            )
        except Exception as exc:
            self.logger.bind(tag=TAG).error(f"发送验证码接口异常: {type(exc).__name__}")
            return self._fail("SERVER_ERROR", "服务器错误", status=500)
