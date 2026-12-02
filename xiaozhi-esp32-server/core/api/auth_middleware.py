# -*- coding: utf-8 -*-
"""统一鉴权中间件（moecat-auth / DEC-5）。

用户侧 HTTP 请求的唯一 JWT 校验入口：成功把用户 ID 注入 request，
失败在进 handler 之前短路为统一响应体 401。设备侧端点走白名单，
其 HMAC 凭据体系（core.auth.AuthManager）不受本中间件影响。

20261109_device-http-auth（moecat-auth server-api §2.3.4）：新增设备 token
校验分支——Bearer 凭证解析失败（非用户 JWT）且请求头携带 Device-Id 时，
回落尝试设备 token 校验（复用 AuthManager，与 OTA 签发 / WS 校验同源）；
成功注入 request["device_id"] 进 handler（不伪造 user_id），失败维持 401。
"""
import json

import jwt
from aiohttp import web

from config.logger import setup_logging
from core.api.base_handler import add_cors_headers
from core.auth import AuthManager
from core.user import jwt_util

TAG = __name__
_LOGGER = setup_logging()

# 白名单前缀单点定义：新增 /xiaozhi/* 端点默认受保护（fail-closed）
# 20261106_dh-expr-pack-ui（SP-CHA-29）：数字人主题仓库三路由免 JWT——
#   download/：设备侧下载链路（设备无 JWT，放行=恢复 F-8/AC-27 既有匿名下载语义）；
#   asset/：封面/表情预览图由移动端 <Image> 按 URL 加载，无携带 Bearer 的通道；
#   list：清单为公开目录数据（可选登录态由 handler 内部解析，无用户敏感字段）。
#   update/ 保持受保护（未登录由中间件短路 401 统一响应体）。
# app 推送通道（/xiaozhi/app/ws）：浏览器 WS 握手无法携带自定义 Authorization 头，
#   放行只覆盖握手；真正鉴权由 app_ws_handler 首帧 JWT 承担（认证前零业务帧、
#   认证超时断开），其余 /xiaozhi/* 端点仍默认受保护。
AUTH_EXEMPT_PREFIXES = (
    "/xiaozhi/user/login",
    "/xiaozhi/user/register",
    "/xiaozhi/user/sms",
    "/xiaozhi/ota/",
    "/mcp/",
    "/xiaozhi/xiaozhi/download/",
    "/xiaozhi/xiaozhi/asset/",
    "/xiaozhi/xiaozhi/list",
    "/xiaozhi/app/ws",
    # 20261118_wakenet-switch（§1.14 冻结口径：三端点与 OTA 同为只读公开端点，设备侧
    # 无 JWT 头；清单无用户敏感字段、模型文件为公开静态资源）——冒烟联调发现的实现
    # 缺陷补录：漏配白名单致设备端 GET wake-words/manifest/文件 401（纯 Bug 修复，
    # I-8.1 豁免 spec；缺陷驱动补测见 test_auth_middleware_it.py 白名单断言）。
    "/xiaozhi/wake-words",
    "/xiaozhi/wake-model/",
    # 20261125 时钟主题缺陷补录（与 SP-CHA-29 数字人主题仓库三路由同语义对齐）：
    #   download/：设备侧 CLKP 容器下载链路（固件 ClockUpdater 经 AuthHttp，auth 未
    #   开启部署下无凭证可带，漏配白名单致设备端下载 401→「整包校验失败」）；
    #   asset/：主题封面/预览图由移动端 <Image> 按 URL 直载，无携带 Bearer 的通道
    #   （漏配白名单致移动端表盘封面全部 401 显占位色块）。
    #   update/（下发）保持受保护，不在本次豁免面内。
    "/xiaozhi/clock/download/",
    "/xiaozhi/clock/asset/",
    # 20261129 today 白名单补录：设备 OTA 下发的 websocket.token 为空时固件 AuthHttp
    # 无凭证可注入，日更 GET 只能裸奔；本端点只读今日主题地址，按 Device-Id 自报
    # 身份放行（中间件在白名单分支注入 device_id 供 handler 解析绑定用户）。
    "/xiaozhi/clock/today",
)

UNAUTHORIZED_CODE = "UNAUTHORIZED"


def _unauthorized(message: str = "未登录或登录已过期") -> web.Response:
    """构造统一失败响应（401 + CORS 头），不携带业务数据。"""
    resp = web.Response(
        text=json.dumps(
            {"ok": False, "code": UNAUTHORIZED_CODE, "message": message},
            ensure_ascii=False,
            separators=(",", ":"),
        ),
        content_type="application/json",
        status=401,
    )
    add_cors_headers(resp)
    return resp


def _is_exempt(request: web.Request) -> bool:
    """CORS 预检与白名单端点放行，不做 JWT 校验。"""
    if request.method == "OPTIONS":
        return True
    path = request.path
    return any(path.startswith(prefix) for prefix in AUTH_EXEMPT_PREFIXES)


def create_auth_middleware(config: dict):
    """按配置生成 aiohttp 中间件，挂到 web.Application(middlewares=[...])。"""
    auth_config = config.get("server", {}).get("auth", {})
    allow_device_id_only = bool(auth_config.get("allow_device_id_only", False))
    # 设备 token 校验器（§2.3.4）：与 OTAHandler / websocket_server 同源取密钥；
    # 未配置 auth_key 时分支自动失效（fail-closed，不放松既有 401 语义）。
    secret_key = config.get("server", {}).get("auth_key", "")
    device_auth = (
        AuthManager(secret_key=secret_key, expire_seconds=auth_config.get("expire_seconds"))
        if secret_key
        else None
    )

    @web.middleware
    async def auth_middleware(request: web.Request, handler):
        if _is_exempt(request):
            # 白名单端点不校验凭证，但设备侧自报的 Device-Id 仍注入供 handler
            # 解析归属用户（today 走此分支）；无头时不注入，handler 维持 401。
            device_id_header = (request.headers.get("Device-Id") or "").strip()
            if device_id_header:
                request["device_id"] = device_id_header
            return await handler(request)

        device_id_header = (request.headers.get("Device-Id") or "").strip()
        client_id_header = (request.headers.get("Client-Id") or "").strip()

        # 设备侧自报放行（既有语义，allow_device_id_only，本期不动）；
        # 注入设备身份供 handler 消费（附加键，既有 handler 行为零变化）。
        if allow_device_id_only and device_id_header:
            request["device_id"] = device_id_header
            return await handler(request)

        auth_header = request.headers.get("Authorization", "")
        token = auth_header[7:].strip() if auth_header.startswith("Bearer ") else ""
        if not token:
            return _unauthorized()

        try:
            payload = jwt_util.decode_token(token, config)
        except (jwt.PyJWTError, ValueError) as exc:
            # 只记录异常类型，不打印 token 或 payload，避免凭据入日志。
            # 缺陷修复：原实现把 await handler(request) 也包进本 try，业务 handler
            # 抛出的任何异常（如设备 MCP 工具调用超时 TimeoutError）都被误标为
            # 「用户令牌校验失败」并回 401「未登录或登录已过期」。现收窄为只捕获
            # JWT 解析类异常；业务异常按 aiohttp 正常语义传播（500 或业务响应）。
            _LOGGER.bind(tag=TAG).warning(f"用户令牌校验失败: {type(exc).__name__}")
            # 设备 token 回落分支（§2.3.4）：非 JWT 凭证 + Device-Id 头 → 复用
            # AuthManager 校验（client_id 取 Client-Id 头、缺省回落 Device-Id，
            # 与固件 WS 握手同源——两者均设备 MAC）；成功注入设备身份，不伪造 user_id。
            if (
                device_id_header
                and device_auth is not None
                and device_auth.verify_token(
                    token,
                    client_id=client_id_header or device_id_header,
                    username=device_id_header,
                )
            ):
                request["device_id"] = device_id_header
                return await handler(request)
            return _unauthorized()

        sub = payload.get("sub")
        if sub is None:
            return _unauthorized()
        request["user_id"] = int(sub)
        # handler 执行在鉴权 try 之外：业务异常不再被吞进 401 短路
        return await handler(request)

    return auth_middleware
