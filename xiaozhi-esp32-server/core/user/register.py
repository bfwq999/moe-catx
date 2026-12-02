# -*- coding: utf-8 -*-
"""用户注册功能（独立模块）。"""
import re

from sqlalchemy.exc import IntegrityError

from config.logger import setup_logging
from core.user.database import get_session
from core.user.models import User
from core.user.password import hash_password

TAG = __name__

_USERNAME_RE = re.compile(r"^[A-Za-z0-9_]{3,32}$")
_EMAIL_RE = re.compile(r"^[^@\s]+@[^@\s]+\.[^@\s]+$")


class UserRegister:
    """用户注册业务逻辑。"""

    def __init__(self):
        self.logger = setup_logging()

    @staticmethod
    def _validate(username: str, password: str, email: str = None) -> str:
        """参数校验，返回错误信息（为空表示通过）。"""
        if not username or not password:
            return "用户名和密码不能为空"
        if not _USERNAME_RE.match(username):
            return "用户名需为 3-32 位字母、数字或下划线"
        if email and not _EMAIL_RE.match(email):
            return "邮箱格式不正确"
        return ""

    def register(
        self,
        username: str,
        password: str,
        email: str = None,
        nickname: str = None,
    ) -> dict:
        """注册新用户。

        Args:
            username: 用户名（3-32 位字母/数字/下划线）
            password: 明文密码
            email: 邮箱（可选，唯一）
            nickname: 昵称（可选）

        Returns:
            dict: {"success": bool, "message": str, "user": dict|None}
        """
        username = (username or "").strip()
        email = (email or "").strip() or None
        nickname = (nickname or "").strip() or None

        err = self._validate(username, password, email)
        if err:
            return {"success": False, "code": "INVALID_PARAM", "message": err, "user": None}

        user = User(
            username=username,
            email=email,
            nickname=nickname or username,
            password_hash=hash_password(password),
            is_active=True,
        )

        try:
            with get_session() as session:
                # 并发场景下的唯一性兜底检查
                exists = (
                    session.query(User)
                    .filter((User.username == username) | (User.email == email))
                    .first()
                    if email
                    else session.query(User)
                    .filter(User.username == username)
                    .first()
                )
                if exists:
                    if exists.username == username:
                        return {
                            "success": False,
                            "code": "CONFLICT",
                            "message": "用户名已存在",
                            "user": None,
                        }
                    return {
                        "success": False,
                        "code": "CONFLICT",
                        "message": "邮箱已被注册",
                        "user": None,
                    }

                session.add(user)
                session.commit()
                session.refresh(user)
                self.logger.bind(tag=TAG).info(f"新用户注册成功: {username}")
                return {
                    "success": True,
                    "message": "注册成功",
                    "user": user.to_dict(),
                }
        except IntegrityError:
            return {"success": False, "code": "CONFLICT", "message": "用户名或邮箱已存在", "user": None}
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"注册失败: {e}")
            return {"success": False, "message": f"注册失败: {str(e)}", "user": None}
