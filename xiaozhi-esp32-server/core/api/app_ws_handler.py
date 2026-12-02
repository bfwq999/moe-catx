# -*- coding: utf-8 -*-
"""app 推送通道 WebSocket 处理器（moecat-app server 份 §3.1 / §3.4）。

承载路由 GET /xiaozhi/app/ws（aiohttp 同源 http_port=8003）：
- 首帧认证：连接后第一条消息必须为 {"t":"auth","d":{"token":<JWT>}}；
  JWT 复用 auth.jwt_secret 校验（core.user.jwt_util.decode_token），通过后按 user_id
  登记连接（core.api.moecat_home_forward.register_app_connection）并开始推业务帧；
  认证失败或超时未认证即断开；认证成功**不回任何帧**（保持客户端解码面纯净）。
- 心跳：客户端上行 {"t":"ping"} 为通道控制帧，服务端**不回显**，仅刷新连接活性。
- 连接活性：超过活性窗口无任何客户端帧即断开。
- 断连：注销连接（moecat_home_forward.unregister_app_connection）。
- 业务帧产出义务见 server 份 §3.2 / §3.3；本处理器只负责传输与连接生命周期。

与设备通道零共享：设备 WS 走独立端口（core.websocket_server），本处理器不改其任何逻辑。
"""
import asyncio
import json
import time

from aiohttp import web

from config.logger import setup_logging
from core.user import jwt_util
from core.api import moecat_home_forward as fwd

TAG = __name__
_logger = setup_logging()

# 默认窗口（server 份 §5 / §3.1 / §3.4 定稿口径；可由配置覆盖以加速测试）
DEFAULT_AUTH_TIMEOUT_S = 5.0     # 握手后未认证即断开
DEFAULT_ACTIVITY_TIMEOUT_S = 60.0  # 2 个心跳周期无任何客户端帧即断开


class _AppWsConn:
    """moecat_home_forward 连接登记表所需的连接适配：send(frame) 经 aiohttp WS 下发。"""

    __slots__ = ("_ws",)

    def __init__(self, ws: web.WebSocketResponse):
        self._ws = ws

    async def send(self, frame: dict) -> None:
        # moecat_home_forward._push_frame 会识别协程并调度；此处直接下发 JSON 文本
        await self._ws.send_str(json.dumps(frame, ensure_ascii=False))


def make_app_ws_handler(config: dict):
    """按配置生成 /xiaozhi/app/ws 的 aiohttp 处理器。

    config 用途：auth.jwt_secret（JWT 校验，jwt_util 单点）、
    app_ws.auth_timeout（认证超时秒，缺省 5）、app_ws.activity_timeout（活性窗口秒，缺省 60）。
    """

    app_ws_cfg = config.get("app_ws") or {}
    auth_timeout = float(app_ws_cfg.get("auth_timeout", DEFAULT_AUTH_TIMEOUT_S))
    activity_timeout = float(app_ws_cfg.get("activity_timeout", DEFAULT_ACTIVITY_TIMEOUT_S))

    async def handle_app_ws(request: web.Request) -> web.WebSocketResponse:
        ws = web.WebSocketResponse(heartbeat=30)  # aiohttp 协议层 ping/pong 自带，零自研
        await ws.prepare(request)

        last_activity = time.monotonic()
        authed = False
        user_id = None
        conn = _AppWsConn(ws)

        async def auth_watchdog() -> None:
            # 认证超时看门狗：窗口内未收到认证帧即断开（server 份 §3.1）
            await asyncio.sleep(auth_timeout)
            if not authed:
                _logger.bind(tag=TAG).info("app ws 认证超时未认证，断开连接")
                await ws.close()

        watchdog = asyncio.ensure_future(auth_watchdog())

        async def activity_watchdog() -> None:
            # 活性看门狗：超过活性窗口无任何客户端帧即断开（server 份 §3.4）
            while not ws.closed:
                await asyncio.sleep(min(activity_timeout, 5))
                if time.monotonic() - last_activity > activity_timeout:
                    _logger.bind(tag=TAG).info("app ws 活性超时，断开连接")
                    await ws.close()
                    return

        activity_task = asyncio.ensure_future(activity_watchdog())

        try:
            async for msg in ws:
                if msg.type == web.WSMsgType.TEXT:
                    last_activity = time.monotonic()
                    try:
                        payload = json.loads(msg.data)
                    except (json.JSONDecodeError, TypeError):
                        # 非 JSON：忽略（不回显、不计入业务帧、不抛异常）
                        continue

                    t = payload.get("t") if isinstance(payload, dict) else None

                    if not authed:
                        # 未认证期只允许认证帧（server 份 §3.1）
                        if t == "auth":
                            token = (payload.get("d") or {}).get("token") if isinstance(payload.get("d"), dict) else None
                            if not _verify_token(token, config):
                                _logger.bind(tag=TAG).warning("app ws 认证帧凭据无效，断开连接")
                                await ws.close()
                                return ws  # aiohttp 3.13 要求处理器返回响应对象，否则打印 Missing return statement
                            user_id = _user_id_from_token(token, config)
                            fwd.register_app_connection(user_id, conn)
                            authed = True
                            # 认证成功不回任何帧；重连后重推当前快照一次（server 份 §3.4）
                            await fwd.push_user_snapshot(user_id)
                        # 认证前收到非认证帧：忽略（不推任何业务帧）
                        continue

                    # 已认证期：上行仅控制帧（CHK-18 纯下行）；心跳不回显，仅刷新活性
                    if t == "ping":
                        continue
                    # 其它（重复 auth / 未知类型）：忽略
                elif msg.type == web.WSMsgType.ERROR:
                    _logger.bind(tag=TAG).warning(f"app ws 连接错误: {ws.exception()}")
                    break
                elif msg.type in (web.WSMsgType.CLOSE, web.WSMsgType.CLOSED):
                    break
        finally:
            watchdog.cancel()
            activity_task.cancel()
            if authed and user_id is not None:
                fwd.unregister_app_connection(conn)
        return ws

    return handle_app_ws


def _verify_token(token, config: dict) -> bool:
    """校验 JWT（复用 auth.jwt_secret 单点）。"""
    if not token or not isinstance(token, str):
        return False
    try:
        jwt_util.decode_token(token, config)
        return True
    except Exception:
        return False


def _user_id_from_token(token: str, config: dict) -> int:
    payload = jwt_util.decode_token(token, config)
    return int(payload["sub"])
