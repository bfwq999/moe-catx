# -*- coding: utf-8 -*-
"""IT-7 真实链路（服务端段）：移动端 ↔ 真实服务端 ↔ 独立测试库。

specs/specs/moecat-remind/specify/integration-test.md IP-7/IT-7（8 断言，服务端段）：
真实 aiohttp 服务（生产装配 SimpleHttpServer，同一 create_auth_middleware + 同一路由表
+ 同一迁移链）运行在内核分配的动态端口；独立临时文件库经真实 ``python -m core.db_migrate``
同链迁移（含 t_alarms 并入）；种子两用户 + 各一台默认设备；真实 JWT 签发-校验；
真实 HTTP 请求驱动统一响应体、落库、用户隔离与既有闹钟四端点零回归。

隔离纪律（硬约束）：
- 端口由 ``bind 0`` 动态保留后交给服务端，严禁占用 8000 / 8003 / 8013 / 8081；
- 数据库为 /tmp 下独立临时文件库，**绝不触碰 data/xiaozhi.db 与 data/.config.yaml**；
- 测毕关闭服务、清理临时库文件（finally 兜底）。
"""
import asyncio
import json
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

TEST_SECRET = "moecat-remind-real-link-secret"
ALARM_OK_BODY = {"hour": 8, "minute": 5, "repeat": 31, "sound": "bird", "label": "IT7闹钟"}
REMINDER_OK_BODY = {
    "title": "IT7喝水", "content": "该喝水啦", "intervalMinutes": 90,
    "startTime": "08:00", "endTime": "22:00", "days": 31,
}


def _reserve_free_port() -> int:
    """内核动态保留一个空闲端口（bind 0 → 读回 → 释放），不落系统默认服务端口段。"""
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]
    finally:
        sock.close()


def _token(sub: str) -> str:
    """真实 JWT 签发（与 core/user/login.py 同算法/密钥口径，HS256）。"""
    return pyjwt.encode(
        {"sub": sub, "username": f"u{sub}", "exp": int(time.time()) + 3600},
        TEST_SECRET,
        algorithm="HS256",
    )


class TestRemindRealLinkIT:
    """IP-7/IT-7 服务端段（8 断言）：真实服务端产出的统一响应体与真实落库。"""

    @pytest.mark.asyncio
    async def test_it7_real_server_link(self, monkeypatch):
        # ---- 环境准备：动态端口 + 独立临时库 + 生产装配 ----
        port = _reserve_free_port()
        assert port not in (8000, 8003, 8013, 8081)
        fd, db_path = tempfile.mkstemp(suffix=".db")
        os.close(fd)
        os.remove(db_path)
        config = {
            "server": {"ip": "127.0.0.1", "http_port": port, "auth_key": TEST_SECRET,
                       "auth": {}},
            "auth": {"jwt_secret": TEST_SECRET},
            "database": {"url": f"sqlite:///{db_path}"},
        }
        # 还原 conftest 对真实链路的打桩（真实 JWT / 真实会话 / 真实 DeviceService）
        monkeypatch.setattr(jwt_util, "decode_token",
                            _REAL_DECODE_TOKEN_REAL_LINK)
        monkeypatch.setattr(ah, "decode_token", _REAL_DECODE_TOKEN_REAL_LINK)
        monkeypatch.setattr(ah, "get_session", db_mod.get_session)
        import core.providers.tools.device_mcp.mcp_handler as mcp_handler_mod

        monkeypatch.setattr(mcp_handler_mod, "get_session", db_mod.get_session)
        monkeypatch.setattr("core.user.device.DeviceService", _REAL_DEVICE_SERVICE)

        # 生产装配：__init__ 即 init_db（真实迁移链在临时库实跑，含 t_alarms 并入）
        server_holder = SimpleHttpServer(config, websocket_server=None)
        server_task = None
        session = None
        try:
            server_task = asyncio.get_event_loop().create_task(server_holder.start())
            await _wait_port_ready(port, timeout_s=15)

            # 种子：两名测试用户 + 各一台默认设备（幂等可重复执行）
            with db_mod.get_session() as s:
                s.add(User(id=1, username="remind-link-a", password_hash="x", nickname="链路A"))
                s.add(User(id=2, username="remind-link-b", password_hash="x", nickname="链路B"))
                s.add(Device(user_id=1, device_id="dev-link-1", device_name="A的设备",
                             is_default=True))
                s.add(Device(user_id=2, device_id="dev-link-2", device_name="B的设备",
                             is_default=True))
                s.commit()

            token_a, token_b = _token("1"), _token("2")
            session = ClientSession()
            base = f"http://127.0.0.1:{port}"

            # 断言①：无 token 请求 → HTTP 401 且响应体 {ok:false,code:'UNAUTHORIZED'}（无 data 键）
            async with session.get(f"{base}/xiaozhi/app/remind/list") as resp:
                body = await resp.json()
            assert resp.status == 401
            assert body["ok"] is False and body["code"] == "UNAUTHORIZED"
            assert "data" not in body

            # 断言②：合法 token 的 list → HTTP 200 且 data 含三键
            async with session.get(
                f"{base}/xiaozhi/app/remind/list",
                headers={"Authorization": f"Bearer {token_a}"},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200 and body["ok"] is True
            assert {"alarms", "reminders", "pomodoro"} <= set(body["data"].keys())

            # 断言③：新增闹钟后测试库 t_reminders(kind='alarm') 恰增 1 行且 sound 与请求一致
            async with session.get(
                f"{base}/xiaozhi/app/remind/list",
                headers={"Authorization": f"Bearer {token_a}"},
            ) as resp:
                before_alarm_rows = await _count_kind(db_path, "alarm")
            async with session.post(
                f"{base}/xiaozhi/app/remind/alarm/save",
                headers={"Authorization": f"Bearer {token_a}"},
                json=ALARM_OK_BODY,
            ) as resp:
                body = await resp.json()
            assert resp.status == 200 and body["ok"] is True
            after_alarm_rows = await _count_kind(db_path, "alarm")
            assert after_alarm_rows == before_alarm_rows + 1
            rows = await _fetch_rows(
                db_path,
                "SELECT sound, user_id, hour, minute, repeat_mask, remark FROM t_reminders"
                " WHERE kind='alarm' AND remark='IT7闹钟'",
            )
            assert len(rows) == 1
            assert rows[0].sound == "bird" and rows[0].user_id == 1
            assert rows[0].hour == 8 and rows[0].minute == 5 and rows[0].repeat_mask == 31
            alarm_id = body["data"]["alarm"]["id"]

            # 断言④：重新发 list 返回该行（HH:MM 由移动端渲染；服务端断言 hour/minute 值回读）
            async with session.get(
                f"{base}/xiaozhi/app/remind/list",
                headers={"Authorization": f"Bearer {token_a}"},
            ) as resp:
                body = await resp.json()
            listed = next(
                a for a in body["data"]["alarms"] if a["id"] == alarm_id
            )
            assert listed["hour"] == 8 and listed["minute"] == 5
            assert listed["sound"] == "bird" and listed["label"] == "IT7闹钟"

            # 断言⑤：用户 B 的 list 不含用户 A 的闹钟（真实落库隔离）
            async with session.get(
                f"{base}/xiaozhi/app/remind/list",
                headers={"Authorization": f"Bearer {token_b}"},
            ) as resp:
                body_b = await resp.json()
            assert all(a["id"] != alarm_id for a in body_b["data"]["alarms"])
            rows_b = await _fetch_rows(
                db_path, "SELECT user_id FROM t_reminders WHERE kind='alarm'"
            )
            assert all(r.user_id != 2 for r in rows_b)

            # 断言⑥：非法参数返回 ok=false,code='INVALID_PARAM' 且库行数不变
            rows_before_invalid = await _count_all(db_path)
            async with session.post(
                f"{base}/xiaozhi/app/remind/alarm/save",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"hour": 24, "minute": 0},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200
            assert body["ok"] is False and body["code"] == "INVALID_PARAM"
            assert "data" not in body
            assert await _count_all(db_path) == rows_before_invalid

            # 断言⑦：删除后库行数减 1
            async with session.post(
                f"{base}/xiaozhi/app/remind/alarm/delete",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"id": alarm_id},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200 and body["ok"] is True
            assert body["data"] == {"id": alarm_id}
            assert await _count_kind(db_path, "alarm") == before_alarm_rows

            # 断言⑧：既有 POST /xiaozhi/alarm/add 仍返回 success:true 平铺体（零回归）
            async with session.post(
                f"{base}/xiaozhi/alarm/add",
                headers={"Authorization": f"Bearer {token_a}"},
                json={"hour": 6, "minute": 30, "repeat": 0, "label": "legacy"},
            ) as resp:
                body = await resp.json()
            assert resp.status == 200
            assert body.get("success") is True and "alarm_id" in body
            assert "ok" not in body  # 平铺体（非统一响应体），对外字段逐字不变

        finally:
            # ---- 清理：关服务、关会话、释放临时库 ----
            if session is not None:
                await session.close()
            if server_task is not None:
                server_task.cancel()
                await asyncio.gather(server_task, return_exceptions=True)
            try:
                db_mod.db._engine.dispose()
            except Exception:
                pass
            if os.path.exists(db_path):
                os.remove(db_path)


async def _wait_port_ready(port: int, timeout_s: float = 15.0):
    """轮询直到真实服务端口可连接（超时抛错，不静默判 PASS）。"""
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        try:
            _, writer = await asyncio.open_connection("127.0.0.1", port)
            writer.close()
            await writer.wait_closed()
            return
        except OSError:
            await asyncio.sleep(0.1)
    raise TimeoutError(f"真实服务未在 {timeout_s}s 内就绪: 127.0.0.1:{port}")


async def _fetch_rows(db_path: str, sql: str, params: dict = None):
    """直接读临时测试库（业务断言用；只读连接、用毕即关）。"""
    from sqlalchemy import create_engine, text

    eng = create_engine(f"sqlite:///{db_path}", connect_args={"check_same_thread": False})
    try:
        with eng.connect() as conn:
            return conn.execute(text(sql), params or {}).fetchall()
    finally:
        eng.dispose()


async def _count_kind(db_path: str, kind: str) -> int:
    rows = await _fetch_rows(
        db_path,
        "SELECT count(*) AS n FROM t_reminders WHERE kind=:k",
        {"k": kind},
    )
    return rows[0].n


async def _count_all(db_path: str) -> int:
    rows = await _fetch_rows(db_path, "SELECT count(*) AS n FROM t_reminders")
    return rows[0].n


# 模块加载期保存真实实现（conftest 桩在 fixture 期才生效）
_REAL_DECODE_TOKEN_REAL_LINK = jwt_util.decode_token
_REAL_DEVICE_SERVICE = DeviceService


# ============================= IT-7 移动侧执行用独立启动器 =============================
# 用法：python tests/test_remind_real_link_it.py --standalone --port-file /tmp/remind_it7.port
# 以生产装配（同一 SimpleHttpServer / create_auth_middleware / 路由表 / 迁移链）起独立真实
# 服务端；种子用户 A/B 的 username 即手机号（login_by_phone 按 username==phone 查找），
# 各绑一台默认设备——移动端经真实 /xiaozhi/user/login 登录后即可走 remind 全链路。
# SIGTERM/INT 清理临时库并退出；端口写入 --port-file（bind 0 动态分配，不落常驻端口段）。


def _run_standalone() -> None:
    import argparse
    import asyncio as _asyncio
    import signal as _signal

    ap = argparse.ArgumentParser()
    ap.add_argument("--standalone", action="store_true")
    ap.add_argument("--port-file", required=True)
    args, _ = ap.parse_known_args()
    if not args.standalone:
        return

    port = _reserve_free_port()
    assert port not in (8000, 8003, 8013, 8081)
    fd, db_path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(db_path)
    config = {
        "server": {"ip": "127.0.0.1", "http_port": port, "auth_key": TEST_SECRET,
                   "auth": {}},
        "auth": {"jwt_secret": TEST_SECRET},
        "database": {"url": f"sqlite:///{db_path}"},
    }
    # 生产装配：__init__ 即 init_db（真实迁移链在临时库实跑，含 t_alarms 并入）
    holder = SimpleHttpServer(config, websocket_server=None)

    def _seed() -> None:
        with db_mod.get_session() as s:
            s.add(User(id=1, username="13800000001", password_hash="x", nickname="IT7-A"))
            s.add(User(id=2, username="13800000002", password_hash="x", nickname="IT7-B"))
            s.add(Device(user_id=1, device_id="dev-it7-a", device_name="A设备",
                         is_default=True))
            s.add(Device(user_id=2, device_id="dev-it7-b", device_name="B设备",
                         is_default=True))
            s.commit()

    _seed()

    async def _serve() -> None:
        await holder.start()

    loop = _asyncio.new_event_loop()
    _asyncio.set_event_loop(loop)
    server_task = loop.create_task(_serve())

    def _wait_ready_then_signal() -> None:
        # 端口就绪后写 port-file 并打 READY 标记（父进程轮询读取）
        import time as _time

        deadline = _time.time() + 15
        import socket as _socket

        while _time.time() < deadline:
            sock = _socket.socket()
            try:
                sock.settimeout(0.4)
                sock.connect(("127.0.0.1", port))
                sock.close()
                with open(args.port_file, "w") as f:
                    f.write(str(port))
                print("REMIND_STANDALONE_READY", flush=True)
                return
            except OSError:
                _time.sleep(0.2)
        raise RuntimeError("standalone server 未就绪")

    loop.call_soon(lambda: _asyncio.get_event_loop().run_in_executor(
        None, _wait_ready_then_signal))

    stopping = {"flag": False}

    def _stop(signum, frame):
        if stopping["flag"]:
            return
        stopping["flag"] = True
        server_task.cancel()

    _signal.signal(_signal.SIGTERM, _stop)
    _signal.signal(_signal.SIGINT, _stop)

    try:
        loop.run_until_complete(server_task)
    except (asyncio.CancelledError, KeyboardInterrupt):
        pass
    finally:
        try:
            loop.run_until_complete(holder.stop()) if hasattr(holder, "stop") else None
        except Exception:
            pass
        try:
            os.remove(db_path)
        except OSError:
            pass
        print("REMIND_STANDALONE_CLEANED", flush=True)


if __name__ == "__main__":
    _run_standalone()
