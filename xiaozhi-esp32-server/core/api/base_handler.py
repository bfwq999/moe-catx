import json

from aiohttp import web
from config.logger import setup_logging


def add_cors_headers(response):
    """CORS 头单点定义：BaseHandler 与鉴权中间件共用，避免两处漂移。"""
    response.headers["Access-Control-Allow-Headers"] = (
        "client-id, content-type, device-id, authorization"
    )
    response.headers["Access-Control-Allow-Credentials"] = "true"
    response.headers["Access-Control-Allow-Origin"] = "*"


class BaseHandler:
    def __init__(self, config: dict):
        self.config = config
        self.logger = setup_logging()

    def _json(self, data: dict, status: int = 200) -> web.Response:
        """统一 JSON 响应（带 CORS 头）。"""
        resp = web.Response(
            text=json.dumps(data, ensure_ascii=False, separators=(",", ":")),
            content_type="application/json",
            status=status,
        )
        add_cors_headers(resp)
        return resp

    def _add_cors_headers(self, response):
        """兼容既有 handler 调用形式，实际委托模块级单点。"""
        add_cors_headers(response)

    async def handle_options(self, request):
        """处理OPTIONS请求，添加CORS头信息"""
        response = web.Response(body=b"", content_type="text/plain")
        add_cors_headers(response)
        # 添加允许的方法
        response.headers["Access-Control-Allow-Methods"] = "GET, POST, OPTIONS"
        return response

    # ───────────────────── 设备连接选择（陈旧连接加固，共用单点） ─────────────────────

    @staticmethod
    def _ws_confirmed_closed(conn) -> bool:
        """连接存活粗判（best-effort，兼容新旧 websockets API）。

        只淘汰「已确认关闭」的连接：legacy API 看 ws.open、asyncio API 看 ws.state；
        属性缺失（测试桩 / 未来版本）一律视为存活，由调用方的 MCP 就绪检查兜底。
        返回 True 表示连接已确认关闭（或无 websocket），应跳过。
        """
        ws = getattr(conn, "websocket", None)
        if ws is None:
            return True
        open_flag = getattr(ws, "open", None)  # legacy WebSocketServerProtocol
        if open_flag is False:
            return True
        state = getattr(ws, "state", None)  # asyncio ServerConnection（websockets≥12）
        if state is not None and getattr(state, "name", "") == "CLOSED":
            return True
        return False

    async def select_device_connection(self, ws_server, device_id: str, *, require_mcp: bool = False):
        """在连接索引中为指定设备选一条可用连接（无可用返回 None）。

        同 device_id 陈旧连接加固（2026-11-12「设备在线但 AI 界面只读」缺陷根治）：
        设备重连后，旧连接因服务端 ping_timeout=None（保活不判死）+ connection.py
        link_idle_timeout 兜底关闭，可在 _connections 残留数分钟；原 next() 首匹配
        会选中半死连接，MCP 调用 30s 超时，移动端整屏只读。加固口径：

        1. 连接索引按握手顺序追加（websocket_server.register_connection）→ 倒序遍历，
           最新建立的连接优先，天然规避「先登记后死亡」的旧连接；
        2. 已确认关闭的连接跳过（_ws_confirmed_closed）；
        3. require_mcp=True（AI 设置等工具调用链路）时，MCP 客户端缺失或未就绪的
           连接跳过——工具调用必须落在已上报工具清单的连接上。
        """
        if ws_server is None:
            return None
        async with ws_server._connections_lock:
            connections = list(ws_server._connections)
        matches = [c for c in connections if getattr(c, "device_id", None) == device_id]
        # 诊断埋点：打印所有候选连接的存活/就绪/可疑状态，用于定位取值选中了
        # 已断开或半开连接导致 30s 超时的问题。仅观测，不改变选择逻辑。
        if matches:
            diag_rows = []
            for c in matches:
                ws = getattr(c, "websocket", None)
                state = getattr(getattr(ws, "state", None), "name", None)
                open_flag = getattr(ws, "open", None)
                mc = getattr(c, "mcp_client", None)
                diag_rows.append(
                    f"conn={id(c)} closed={self._ws_confirmed_closed(c)} "
                    f"ws_state={state} ws_open={open_flag} "
                    f"ready={getattr(mc, 'ready', None)}"
                )
            # 使用模块级 logger（本类无 self.logger 绑定）
            from config.logger import logger as _diag_logger
            _diag_logger.bind(tag=__name__).info(
                f"[AI-SETTINGS-DIAG] select_device_connection device_id={device_id} matches={len(matches)} :: {' | '.join(diag_rows)}"
            )
        for conn in reversed(matches):
            if self._ws_confirmed_closed(conn):
                continue
            if require_mcp:
                mcp_client = getattr(conn, "mcp_client", None)
                if mcp_client is None:
                    continue
                try:
                    if not await mcp_client.is_ready():
                        continue
                    # 半开连接（上次 MCP 调用超时未回执）跳过：否则会傻等 30s 直至
                    # 超时，移动端整屏只读。补 2026-11-12「设备在线但 AI 界面只读」
                    # 缺陷根治的遗漏——当时只排除"已确认关闭"与"MCP 未就绪"，
                    # 未覆盖"设备重启后 TCP 仍 open、mcp_client 仍 ready"的半开态。
                    if await mcp_client.is_suspect():
                        continue
                except Exception:
                    continue
            return conn
        return None
