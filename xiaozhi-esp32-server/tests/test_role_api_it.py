# -*- coding: utf-8 -*-
"""IT-17（IP-17 断言①②，服务端段）：移动端角色端点契约 ↔ 设备角色落库。

真实依赖（同构 test_remind_real_link_it.py）：生产装配 SimpleHttpServer
（同一 create_auth_middleware + 同一路由表 + 同一迁移链）运行在内核分配的
动态端口；独立临时文件库；真实 JWT 签发-校验；真实 HTTP 请求驱动统一响应体
与 t_devices.role_id 落库。
断言：
① 清单接口返回字段齐全且仅 enabled 项、未登录 401（AC-105/AC-111）
② 绑定接口写 role_id、越界枚举 400 INVALID_PARAM、越权设备 404（AC-106/AC-107）
隔离纪律：端口 bind 0 动态保留；/tmp 独立临时库；测毕关停清理。
运行：cd xiaozhi-esp32-server && pytest tests/test_role_api_it.py -v
"""
import asyncio
import os
import socket
import tempfile
import time

import jwt as pyjwt
import pytest
from aiohttp import ClientSession

import core.api.alarm_handler as ah
import core.user.jwt_util as jwt_util
from core.http_server import SimpleHttpServer
from core.user import database as db_mod
from core.user.device import DeviceService
from core.user.models import Device, User

TEST_SECRET = "xiaozhi-role-api-it-secret"


def _reserve_free_port() -> int:
    """内核动态保留空闲端口（bind 0 → 读回 → 释放），不落常驻服务端口段。"""
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]
    finally:
        sock.close()


def _token(sub: str) -> str:
    """真实 JWT 签发（HS256，与登录签发同算法/密钥口径）。"""
    return pyjwt.encode(
        {"sub": sub, "username": f"u{sub}", "exp": int(time.time()) + 3600},
        TEST_SECRET,
        algorithm="HS256",
    )


async def _wait_port_ready(port: int, timeout_s: float = 15.0) -> None:
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        try:
            reader, writer = await asyncio.open_connection("127.0.0.1", port)
            writer.close()
            await writer.wait_closed()
            return
        except OSError:
            await asyncio.sleep(0.2)
    raise RuntimeError("测试服务端未就绪")


# 模块加载期保存真实实现（conftest 桩在 fixture 期才生效）
_REAL_DECODE_TOKEN = jwt_util.decode_token
_REAL_DEVICE_SERVICE = DeviceService


class TestRoleApiIT:
    """IP-17 服务端段（断言①②）：真实服务端统一响应体与真实落库。"""

    @pytest.mark.asyncio
    async def test_IT17_AC105_AC106_AC107_role_api_contract(self, monkeypatch, roles_json):
        # ---- 环境准备：动态端口 + 独立临时库 + 生产装配 ----
        port = _reserve_free_port()
        assert port not in (8000, 8003, 8013)
        fd, db_path = tempfile.mkstemp(suffix=".db")
        os.close(fd)
        os.remove(db_path)
        config = {
            "server": {"ip": "127.0.0.1", "http_port": port,
                       "auth_key": TEST_SECRET, "auth": {}},
            "auth": {"jwt_secret": TEST_SECRET},
            "database": {"url": f"sqlite:///{db_path}"},
        }
        # 还原 conftest 对真实链路的打桩（真实 JWT / 真实会话 / 真实 DeviceService）
        monkeypatch.setattr(jwt_util, "decode_token", _REAL_DECODE_TOKEN)
        monkeypatch.setattr(ah, "decode_token", _REAL_DECODE_TOKEN)
        monkeypatch.setattr(ah, "get_session", db_mod.get_session)
        import core.providers.tools.device_mcp.mcp_handler as mcp_handler_mod

        monkeypatch.setattr(mcp_handler_mod, "get_session", db_mod.get_session)
        monkeypatch.setattr("core.user.device.DeviceService", _REAL_DEVICE_SERVICE)

        server_holder = SimpleHttpServer(config, websocket_server=None)
        server_task = None
        session = None
        try:
            server_task = asyncio.get_event_loop().create_task(
                server_holder.start())
            await _wait_port_ready(port)

            # 种子：两用户 + 各一台设备；角色文件替身把「老周」停用（验证仅 enabled 口径，
            # 文件模式 D-CHA-03：角色定义经临时 roles.json 注入，无 t_roles 表）
            with db_mod.get_session() as s:
                s.add(User(id=1, username="role-it-a", password_hash="x",
                           nickname="角色IT-A"))
                s.add(User(id=2, username="role-it-b", password_hash="x",
                           nickname="角色IT-B"))
                s.add(Device(user_id=1, device_id="dev-role-it-1",
                             device_name="A的设备", is_default=True))
                s.add(Device(user_id=2, device_id="dev-role-it-2",
                             device_name="B的设备", is_default=True))
                s.commit()
            roles_json.update("老周", enabled=False)

            token_a, token_b = _token("1"), _token("2")
            session = ClientSession()
            base = f"http://127.0.0.1:{port}"

            # ---- 断言①：未登录 401 统一响应体（AC-111）----
            async with session.get(f"{base}/xiaozhi/app/roles") as resp:
                body = await resp.json()
            assert resp.status == 401
            assert body["ok"] is False and body["code"] == "UNAUTHORIZED"
            assert "data" not in body

            # ---- 断言①：清单字段齐全且仅 enabled 项（AC-105）----
            async with session.get(
                f"{base}/xiaozhi/app/roles",
                headers={"Authorization": f"Bearer {token_a}"},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200 and body["ok"] is True
            roles = body["data"]["roles"]
            names = {r["name"] for r in roles}
            assert "老周" not in names, "停用角色不应出现在清单"
            assert "梅姨" in names
            assert len(roles) == 7, "8 预置种子 - 1 停用 = 7"
            for r in roles:
                assert {"id", "name", "gender", "age_tier",
                        "personality_tags", "persona_note"} <= set(r.keys())

            # 取一个启用角色的 id 供绑定
            role_id = next(r["id"] for r in roles if r["name"] == "梅姨")

            # ---- 断言②：合法绑定写 t_devices.role_id（AC-106/AC-107）----
            async with session.post(
                f"{base}/xiaozhi/app/roles/bind",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"device_id": "dev-role-it-1", "role_id": role_id},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["role_id"] == role_id
            rows = await _fetch_rows(
                db_path, "SELECT role_id FROM t_devices "
                         "WHERE device_id='dev-role-it-1'")
            assert rows and rows[0].role_id == role_id

            # ---- 断言②：解绑（role_id=null）落库 NULL ----
            async with session.post(
                f"{base}/xiaozhi/app/roles/bind",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"device_id": "dev-role-it-1", "role_id": None},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200 and body["ok"] is True
            assert body["data"]["role_id"] is None
            rows = await _fetch_rows(
                db_path, "SELECT role_id FROM t_devices "
                         "WHERE device_id='dev-role-it-1'")
            assert rows[0].role_id is None

            # ---- 断言②：越界枚举（role_id 类型非法）→ 400 INVALID_PARAM ----
            async with session.post(
                f"{base}/xiaozhi/app/roles/bind",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"device_id": "dev-role-it-1", "role_id": "not-an-int"},
            ) as resp:
                body = await resp.json()
            assert resp.status == 400
            assert body["ok"] is False and body["code"] == "INVALID_PARAM"

            # ---- 断言②：越权设备（他人设备）→ 404 NOT_FOUND ----
            async with session.post(
                f"{base}/xiaozhi/app/roles/bind",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"device_id": "dev-role-it-2", "role_id": role_id},
            ) as resp:
                body = await resp.json()
            assert resp.status == 404
            assert body["ok"] is False and body["code"] == "NOT_FOUND"
            rows = await _fetch_rows(
                db_path, "SELECT role_id FROM t_devices "
                         "WHERE device_id='dev-role-it-2'")
            assert rows[0].role_id is None, "越权请求不得落库"

            # ---- 断言②：不存在角色 → 404 NOT_FOUND ----
            async with session.post(
                f"{base}/xiaozhi/app/roles/bind",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"device_id": "dev-role-it-1", "role_id": 999999},
            ) as resp:
                body = await resp.json()
            assert resp.status == 404
            assert body["code"] == "NOT_FOUND"

            # ---- 断言②：空设备ID → 400 INVALID_PARAM ----
            async with session.post(
                f"{base}/xiaozhi/app/roles/bind",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"device_id": "", "role_id": role_id},
            ) as resp:
                body = await resp.json()
            assert resp.status == 400
            assert body["code"] == "INVALID_PARAM"
        finally:
            if session is not None:
                await session.close()
            if server_task is not None:
                server_task.cancel()
                try:
                    await server_task
                except (asyncio.CancelledError, Exception):
                    pass
            if os.path.exists(db_path):
                os.remove(db_path)


async def _fetch_rows(db_path: str, sql: str):
    from sqlalchemy import create_engine, text

    eng = create_engine(f"sqlite:///{db_path}",
                        connect_args={"check_same_thread": False})
    try:
        with eng.connect() as conn:
            return conn.execute(text(sql)).fetchall()
    finally:
        eng.dispose()
