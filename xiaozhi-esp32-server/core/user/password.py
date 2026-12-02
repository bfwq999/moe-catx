# -*- coding: utf-8 -*-
"""密码哈希与校验（基于标准库，无第三方依赖）。

使用 PBKDF2-HMAC-SHA256 + 随机盐，存储格式：
    pbkdf2:sha256:<iterations>$<salt_hex>$<hash_hex>
后续如需更强安全性，可平滑替换为 bcrypt / argon2（仅改本文件）。
"""
import hashlib
import hmac
import os

ALGORITHM = "sha256"
ITERATIONS = 100_000


def hash_password(password: str) -> str:
    """对明文密码进行加盐哈希。

    Args:
        password: 明文密码

    Returns:
        str: 可存储的哈希串
    """
    salt = os.urandom(16)
    dk = hashlib.pbkdf2_hmac(ALGORITHM, password.encode("utf-8"), salt, ITERATIONS)
    return f"pbkdf2:{ALGORITHM}:{ITERATIONS}${salt.hex()}${dk.hex()}"


def verify_password(password: str, stored: str) -> bool:
    """校验明文密码与存储哈希是否匹配。

    Args:
        password: 待校验明文密码
        stored: 存储的哈希串

    Returns:
        bool: 匹配返回 True
    """
    try:
        header, salt_hex, hash_hex = stored.split("$")
        _, algo, iterations_s = header.split(":")
        dk = hashlib.pbkdf2_hmac(
            algo,
            password.encode("utf-8"),
            bytes.fromhex(salt_hex),
            int(iterations_s),
        )
        return hmac.compare_digest(dk.hex(), hash_hex)
    except Exception:
        return False
