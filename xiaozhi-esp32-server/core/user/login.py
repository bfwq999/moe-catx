# -*- coding: utf-8 -*-
"""用户登录功能（独立模块）。"""
import os
import re
import secrets
import time

import jwt
from sqlalchemy.exc import IntegrityError

from config.logger import setup_logging
from core.user.database import get_session
from core.user.models import User
from core.user.password import hash_password, verify_password

TAG = __name__

DEFAULT_EXPIRE_SECONDS = 60 * 60 * 24 * 30  # 30 天
ALGORITHM = "HS256"

_PHONE_RE = re.compile(r"^\d{11}$")
_CODE_RE = re.compile(r"^\d{6}$")


class UserLogin:
    """用户登录业务逻辑，登录成功后签发 JWT。"""

    def __init__(
        self,
        config: dict = None,
        secret_key: str = None,
        expire_seconds: int = DEFAULT_EXPIRE_SECONDS,
    ):
        self.logger = setup_logging()
        self.expire_seconds = expire_seconds
        self.secret_key = (
            secret_key
            or (config or {}).get("auth", {}).get("jwt_secret")
            or os.getenv("XIAOZHI_JWT_SECRET")
            or "change-me-in-production"
        )

    def _issue_token(self, user: User) -> str:
        """为用户签发 JWT。"""
        payload = {
            "sub": str(user.id),
            "username": user.username,
            "exp": int(time.time()) + self.expire_seconds,
        }
        return jwt.encode(payload, self.secret_key, algorithm=ALGORITHM)

    def login_by_phone(self, phone: str, code: str) -> dict:
        """手机号 + 验证码登录，未注册手机号一次请求内完成注册（DEC-1）。

        Args:
            phone: 11 位数字手机号
            code: 6 位数字验证码（本期由服务端本地校验，任意 6 位数字有效）

        Returns:
            统一响应体：成功 {"ok": True, "data": {"token", "user", "registered"}}；
            失败 {"ok": False, "code", "message"}，无 data、不签发 token。
        """
        phone = (phone or "").strip()
        code = (code or "").strip()
        if not _PHONE_RE.match(phone) or not _CODE_RE.match(code):
            return {
                "ok": False,
                "code": "INVALID_PARAM",
                "message": "手机号需 11 位数字、验证码需 6 位数字",
            }

        try:
            with get_session() as session:
                user = session.query(User).filter(User.username == phone).first()
                registered = False
                if user is None:
                    # 登录即注册：口令为服务端内部不可登录随机值，零表结构变更（DEC-4）
                    user = User(
                        username=phone,
                        password_hash=hash_password(secrets.token_urlsafe(32)),
                        nickname=phone,
                        is_active=True,
                    )
                    try:
                        session.add(user)
                        session.commit()
                        session.refresh(user)
                        registered = True
                    except IntegrityError:
                        # 并发下已被其它请求建号，回查后按「已注册」处理
                        session.rollback()
                        user = session.query(User).filter(User.username == phone).first()
                        if user is None:
                            raise

                if not user.is_active:
                    return {
                        "ok": False,
                        "code": "UNAUTHORIZED",
                        "message": "账号已被禁用",
                    }

                token = self._issue_token(user)
                # 日志不打印手机号明文
                self.logger.bind(tag=TAG).info(f"用户登录成功: id={user.id}")
                return {
                    "ok": True,
                    "data": {
                        "token": token,
                        "user": user.to_dict(),
                        "registered": registered,
                    },
                }
        except Exception as exc:
            self.logger.bind(tag=TAG).error(f"登录失败: {type(exc).__name__}")
            return {
                "ok": False,
                "code": "SERVER_ERROR",
                "message": "登录失败，请稍后重试",
            }

    def send_sms_code(self, phone: str) -> dict:
        """发送短信验证码（接口预留）：本期零短信通道（moecat-auth AC-3 部分不做），
        端点契约先行落位——校验手机号格式后按「已受理」应答，验证码不下发；
        登录侧仍按任意 6 位数字有效口径校验（CHK-25 定稿）。真实通道接入后在此
        扩展生成/存储/有效期与限流，端点路径与响应形状保持不变。

        Returns:
            统一响应体：{"ok": True, "data": {"sent": True, "reserved": True}}；
            参数非法 {"ok": False, "code": "INVALID_PARAM", "message"}。
        """
        phone = (phone or "").strip()
        if not _PHONE_RE.match(phone):
            return {
                "ok": False,
                "code": "INVALID_PARAM",
                "message": "手机号需 11 位数字",
            }
        # 日志不打印手机号明文
        self.logger.bind(tag=TAG).info("发送验证码受理（预留通道，未下发短信）")
        return {"ok": True, "data": {"sent": True, "reserved": True}}

    def login(self, account: str, password: str) -> dict:
        """账号密码登录（既有能力保留，供未切换的消费方使用）。

        Returns:
            dict: {"success": bool, "message": str, "token": str|None, "user": dict|None}
        """
        account = (account or "").strip()
        if not account or not password:
            return {
                "success": False,
                "message": "账号和密码不能为空",
                "token": None,
                "user": None,
            }

        try:
            with get_session() as session:
                user = (
                    session.query(User)
                    .filter((User.username == account) | (User.email == account))
                    .first()
                )
                if user is None or not verify_password(password, user.password_hash):
                    return {
                        "success": False,
                        "message": "账号或密码错误",
                        "token": None,
                        "user": None,
                    }
                if not user.is_active:
                    return {
                        "success": False,
                        "message": "账号已被禁用",
                        "token": None,
                        "user": None,
                    }

                token = self._issue_token(user)
                self.logger.bind(tag=TAG).info(f"用户登录成功: {user.username}")
                return {
                    "success": True,
                    "message": "登录成功",
                    "token": token,
                    "user": user.to_dict(),
                }
        except Exception as exc:
            self.logger.bind(tag=TAG).error(f"登录失败: {type(exc).__name__}")
            return {
                "success": False,
                "message": "登录失败",
                "token": None,
                "user": None,
            }
