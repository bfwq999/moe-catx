# -*- coding: utf-8 -*-
"""JWT 工具：解析登录接口签发的用户令牌，提取当前用户身份。

与 core.user.login.UserLogin 使用同一套密钥与算法（HS256），
保证服务端各处对 token 的签发 / 校验一致。
"""
import os

import jwt

ALGORITHM = "HS256"


def get_jwt_secret(config: dict = None) -> str:
    """获取 JWT 签名密钥，优先级：config > 环境变量 > 默认值。"""
    return (
        (config or {}).get("auth", {}).get("jwt_secret")
        or os.getenv("XIAOZHI_JWT_SECRET")
        or "change-me-in-production"
    )


def decode_token(token: str, config: dict = None) -> dict:
    """解码并校验 JWT，返回 payload（含 sub=用户ID）。

    Raises:
        jwt.PyJWTError: token 无效或已过期
    """
    secret = get_jwt_secret(config)
    return jwt.decode(token, secret, algorithms=[ALGORITHM])
