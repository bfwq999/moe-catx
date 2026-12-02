# -*- coding: utf-8 -*-
"""moecat-app 真实服务端通道 dev 启动脚本（仅用于真实联调，不进生产镜像）。

目标：以「内存配置」运行**真实**的 xiaozhi-esp32-server 用户侧代码
（core.user.user_handler.UserHandler + core.api.app_ws_handler + core.api.moecat_home_forward
+ core.user.jwt_util），在 http_port=8003 提供：
  - POST /xiaozhi/user/login   （统一响应体 + JWT 签发）
  - POST /xiaozhi/user/register
  - GET  /xiaozhi/app/ws        （app 推送通道，server 份 §3.1）

不拉起设备 WS / ML 全栈（与 app 通道无关、且不引入 torch 等重依赖）。
配置以内存注入方式提供（patch config.logger 的 check_config_file/load_config），
避免读取完整 config.yaml（含 ML provider 选择，dev 联调不需要）。业务链路均为真实代码。
数据库使用仓外独立库 /tmp/moecat_dev.db（联调种子账号/设备只写这里），
**不触碰被 git 跟踪的 data/xiaozhi.db**（避免污染仓库运行数据）。

用法（在 xiaozhi-esp32-server 目录、已建 venv 并装轻依赖后）：
  . .venv/bin/activate
  python scripts/dev_app_server.py
"""
import asyncio
import os
import secrets

# —— 1) 以内存配置注入取代文件配置读取（仅 dev 联调用）——
import config.logger as _logger_mod

# 测试账号 / 设备（幂等种子；IT 据此收到下行快照帧）
TEST_PHONE = "13800000000"
TEST_DEVICE_ID = "dev-moecat-it"

DEV_CONFIG = {
    # setup_logging 需要 log 段；其余段沿用默认值（不触发 ML provider 选择）
    "log": {
        "log_dir": "tmp",
        "log_file": "moecat_dev_server.log",
        "log_level": "INFO",
        "selected_module": "00000000000000",
    },
    "server": {"http_port": int(os.environ.get("MOECAT_DEV_PORT", "8013")), "ip": "127.0.0.1"},
    # 仓外独立库：联调种子只写 /tmp，不污染被跟踪的 data/xiaozhi.db
    "database": {"url": "sqlite:////tmp/moecat_dev.db"},
    # JWT 签发/校验同一密钥（login 签发、app/ws 校验都走 auth.jwt_secret 单点）
    "auth": {"jwt_secret": "moecat-dev-jwt-secret"},
    # 加速联调：认证窗口 2s、活性窗口 15s（server 份缺省 5/60；断言只要求「窗口内未认证即断开」）
    "app_ws": {"auth_timeout": 2.0, "activity_timeout": 15.0},
}

_logger_mod.check_config_file = lambda: None
_logger_mod.load_config = lambda: DEV_CONFIG

# —— 2) 导入真实业务模块（其 setup_logging 调用已被上面 patch 覆盖）——
from aiohttp import web

from core.user.user_handler import UserHandler
from core.api.app_ws_handler import make_app_ws_handler
from core.user import init_db, User, UserRegister, UserLogin
from core.user.database import get_session
from core.user.models import Device
from core.user.password import hash_password


def _seed() -> None:
    """幂等种子：测试账号（手机号）+ 一台绑定设备（使快照推送有帧可下）。"""
    with get_session() as session:
        user = session.query(User).filter(User.username == TEST_PHONE).first()
        if user is None:
            user = User(
                username=TEST_PHONE,
                password_hash=hash_password(secrets.token_urlsafe(32)),
                nickname="IT",
                is_active=True,
            )
            session.add(user)
            session.commit()
            session.refresh(user)
        dev = session.query(Device).filter(Device.device_id == TEST_DEVICE_ID).first()
        if dev is None:
            dev = Device(
                user_id=user.id,
                device_id=TEST_DEVICE_ID,
                device_name="IT Device",
                is_default=True,
            )
            session.add(dev)
            session.commit()
    print(f"[dev] 已种子账号 username={TEST_PHONE} 绑定设备 device_id={TEST_DEVICE_ID}")


async def main() -> None:
    init_db(DEV_CONFIG)
    _seed()

    user_handler = UserHandler(DEV_CONFIG)
    app = web.Application()
    app.add_routes(
        [
            web.post("/xiaozhi/user/login", user_handler.handle_login),
            web.post("/xiaozhi/user/register", user_handler.handle_register),
            web.options("/xiaozhi/user/register", user_handler.handle_options),
            web.get("/xiaozhi/app/ws", make_app_ws_handler(DEV_CONFIG)),
        ]
    )

    runner = web.AppRunner(app)
    await runner.setup()
    site = web.TCPSite(runner, "127.0.0.1", int(DEV_CONFIG["server"]["http_port"]))
    await site.start()

    print("=" * 60)
    print(f"[dev] moecat-app 真实服务端通道已监听 http://127.0.0.1:{DEV_CONFIG['server']['http_port']}")
    print(f"[dev] 登录账号: phone={TEST_PHONE}  code=任意6位数字")
    print(f"[dev] 推送通道: ws://127.0.0.1:{DEV_CONFIG['server']['http_port']}/xiaozhi/app/ws")
    print(f"[dev] 按 Ctrl-C 停止")
    print("=" * 60)

    try:
        while True:
            await asyncio.sleep(3600)
    except (KeyboardInterrupt, asyncio.CancelledError):
        print("[dev] 正在关闭…")
    finally:
        await runner.cleanup()


if __name__ == "__main__":
    asyncio.run(main())
