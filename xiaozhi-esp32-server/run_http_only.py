# -*- coding: utf-8 -*-
"""轻量启动：仅拉起用户 HTTP 接口（SimpleHttpServer），用于前端联调 / 代理验证。

不启动 WebSocketServer 与 AI 模型（torch 等重依赖），以便在没有完整依赖的环境
下也能验证 /xiaozhi/user/login、/xiaozhi/user/register 等接口。
"""
import asyncio
import sys
from pathlib import Path

# 允许以脚本方式直接运行（把项目根加入 sys.path）
ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT))

from config.settings import load_config
from config.logger import setup_logging
from core.http_server import SimpleHttpServer

TAG = __name__


async def main():
    config = load_config()
    logger = setup_logging()
    server = SimpleHttpServer(config)
    # SimpleHttpServer.start() 内部会阻塞（while True sleep）
    await server.start()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("已中断")
