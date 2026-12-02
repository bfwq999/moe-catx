# -*- coding: utf-8 -*-
"""用户模块：注册 / 登录（基于 SQLAlchemy ORM）。

对外导出常用入口：
    from core.user import init_db, User, UserRegister, UserLogin
"""
from core.user.database import db, get_session, get_database_url, init_db
from core.user.login import UserLogin
from core.user.models import User
from core.user.password import hash_password, verify_password
from core.user.register import UserRegister

__all__ = [
    "db",
    "init_db",
    "get_session",
    "get_database_url",
    "User",
    "UserRegister",
    "UserLogin",
    "hash_password",
    "verify_password",
]
