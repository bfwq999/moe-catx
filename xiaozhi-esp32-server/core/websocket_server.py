import asyncio
import logging

import websockets
from config.logger import setup_logging


class SuppressInvalidHandshakeFilter(logging.Filter):
    """过滤掉无效握手错误日志（如HTTPS访问WS端口）"""

    def filter(self, record):
        msg = record.getMessage()
        suppress_keywords = [
            "opening handshake failed",
            "did not receive a valid HTTP request",
            "connection closed while reading HTTP request",
            "line without CRLF",
        ]
        return not any(keyword in msg for keyword in suppress_keywords)


def _setup_websockets_logger():
    """配置 websockets 相关的所有 logger，过滤无效握手错误"""
    filter_instance = SuppressInvalidHandshakeFilter()
    for logger_name in ["websockets", "websockets.server", "websockets.client"]:
        logger = logging.getLogger(logger_name)
        logger.addFilter(filter_instance)


_setup_websockets_logger()


from core.connection import ConnectionHandler
from config.config_loader import get_config_from_api_async
from core.auth import AuthManager, AuthenticationError
from core.utils.modules_initialize import initialize_modules
from core.utils.util import check_vad_update, check_asr_update
from core.utils.eou import create_instance as create_eou_instance
from core.api.moecat_home_forward import set_device_online

TAG = __name__


class WebSocketServer:
    def __init__(self, config: dict):
        self.config = config
        self.logger = setup_logging()
        self.config_lock = asyncio.Lock()
        # 活跃的 WebSocket 连接列表，用于广播消息
        self._connections: list = []
        self._connections_lock = asyncio.Lock()
        modules = initialize_modules(
            self.logger,
            self.config,
            "VAD" in self.config["selected_module"],
            "ASR" in self.config["selected_module"],
            "LLM" in self.config["selected_module"],
            False,
            "Memory" in self.config["selected_module"],
            "Intent" in self.config["selected_module"],
        )
        self._vad = modules["vad"] if "vad" in modules else None
        self._asr = modules["asr"] if "asr" in modules else None
        self._llm = modules["llm"] if "llm" in modules else None
        self._intent = modules["intent"] if "intent" in modules else None
        self._memory = modules["memory"] if "memory" in modules else None

        # EOU 判停链路（20261113_asr-eot → 20261129_single-asr-turn-end）：
        # 进程级只装配 EOU provider（文本源=连接 ASR provider，逐连接持有）；
        # 未配置 / 加载失败为 None → 连接级走既有静音阈值路径；不随配置热更新。
        self._eou = None
        self._initialize_eou()

        auth_config = self.config["server"].get("auth", {})
        self.auth_enable = auth_config.get("enabled", False)
        # 设备白名单
        self.allowed_devices = set(auth_config.get("allowed_devices", []))
        secret_key = self.config["server"]["auth_key"]
        expire_seconds = auth_config.get("expire_seconds", None)
        self.auth = AuthManager(secret_key=secret_key, expire_seconds=expire_seconds)

    def _initialize_eou(self):
        """装配 EOU 判停组件（selected_module.EOU 启用时）。

        20261129：文本源统一为连接 ASR provider 的输出（不再装配增量识别器），
        EOU provider 加载失败 ⇒ 保持 None（已告警），判停走既有静音阈值回退（AC-92）。
        """
        selected = (self.config.get("selected_module") or {}).get("EOU")
        if not selected:
            return
        section = (self.config.get("EOU") or {}).get(selected)
        if not section:
            return
        eou_type = section.get("type", selected)
        provider = create_eou_instance(eou_type, section)
        if provider is None:
            return
        self._eou = provider
        self.logger.bind(tag=TAG).info(f"EOU 判停组件装配成功: {selected}")

    async def start(self):
        server_config = self.config["server"]
        host = server_config.get("ip", "0.0.0.0")
        port = int(server_config.get("port", 8000))

        # keepalive 显式化（20261110 byebye 后 ~25s 静默断线修复）：
        # 库默认 ping_interval=20 / ping_timeout=20 —— 设备端（QEMU/弱网）在应用切换
        # 重载突发期（如 byebye 后回 kClock 的皮肤重载）可能丢弃或延迟一次 PONG，
        # 20s 判死即以 1011 "keepalive ping timeout" 静默 abort（仅 DEBUG 日志，控制台
        # 只见"客户端断开连接"）。ping_timeout=None 保留每 20s 的保活 PING（链路保温、
        # 可观测），不再因单次 PONG 超时杀连接；真正的死链由 connection.py 既有
        # _check_timeout（link_idle_timeout_seconds，默认 600s）兜底关闭且带日志。
        async with websockets.serve(
            self._handle_connection, host, port, process_request=self._http_response,
            ping_interval=20, ping_timeout=None,
        ):
            await asyncio.Future()

    async def _handle_connection(self, websocket: websockets.ServerConnection):
        headers = dict(websocket.request.headers)
        if headers.get("device-id", None) is None:
            # 尝试从 URL 的查询参数中获取 device-id
            from urllib.parse import parse_qs, urlparse

            # 从 WebSocket 请求中获取路径
            request_path = websocket.request.path
            if not request_path:
                self.logger.bind(tag=TAG).error("无法获取请求路径")
                await websocket.close()
                return
            parsed_url = urlparse(request_path)
            query_params = parse_qs(parsed_url.query)
            if "device-id" not in query_params:
                await websocket.send("端口正常，如需测试连接，请启动digital-human测试")
                await websocket.close()
                return
            else:
                websocket.request.headers["device-id"] = query_params["device-id"][0]
            if "client-id" in query_params:
                websocket.request.headers["client-id"] = query_params["client-id"][0]
            if "authorization" in query_params:
                websocket.request.headers["authorization"] = query_params[
                    "authorization"
                ][0]

        """处理新连接，每次创建独立的ConnectionHandler"""
        # 先认证，后建立连接
        try:
            await self._handle_auth(websocket)
        except AuthenticationError:
            await websocket.send("认证失败")
            await websocket.close()
            return
        # 设备标识取握手头：ConnectionHandler 构造期 device_id 尚未赋值；
        # query 回退分支已把它写回 headers，故此处统一从 headers 读取。
        device_id = dict(websocket.request.headers).get("device-id")
        # 设备 WS 连接建立成功 → 立即置缓存 online=True 并推 state{online:true}（F-12/AC-38）。
        # 必须在 handle_connection 之前执行：它是长驻收包协程，设备在线期间不会返回。
        if device_id:
            try:
                await set_device_online(device_id, True)
            except Exception as online_err:
                self.logger.bind(tag=TAG).error(f"设备上线推送失败: {online_err}")
        # 创建ConnectionHandler时传入当前server实例
        handler = ConnectionHandler(
            self.config,
            self._vad,
            self._asr,
            self._llm,
            self._memory,
            self._intent,
            self,  # 传入server实例
            _eou=self._eou,
        )
        try:
            await handler.handle_connection(websocket)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"处理连接时出错: {e}")
        finally:
            # 设备 WS 断开 → 置缓存 online=False 并推 state{online:false}（F-12/AC-39）
            if device_id:
                try:
                    await set_device_online(device_id, False)
                except Exception as offline_err:
                    self.logger.bind(tag=TAG).error(f"设备下线推送失败: {offline_err}")
            # 强制关闭连接（如果还没有关闭的话）
            try:
                # 安全地检查WebSocket状态并关闭
                if hasattr(websocket, "closed") and not websocket.closed:
                    await websocket.close()
                elif hasattr(websocket, "state") and websocket.state.name != "CLOSED":
                    await websocket.close()
                else:
                    # 如果没有closed属性，直接尝试关闭
                    await websocket.close()
            except Exception as close_error:
                self.logger.bind(tag=TAG).error(
                    f"服务器端强制关闭连接时出错: {close_error}"
                )

    async def _http_response(self, websocket, request_headers):
        # 检查是否为 WebSocket 升级请求
        if request_headers.headers.get("connection", "").lower() == "upgrade":
            # 如果是 WebSocket 请求，返回 None 允许握手继续
            return None
        else:
            # 如果是普通 HTTP 请求，返回 "server is running"
            return websocket.respond(200, "Server is running\n")

    async def update_config(self) -> bool:
        """更新服务器配置并重新初始化组件

        Returns:
            bool: 更新是否成功
        """
        try:
            async with self.config_lock:
                # 重新获取配置（使用异步版本）
                new_config = await get_config_from_api_async(self.config)
                if new_config is None:
                    self.logger.bind(tag=TAG).error("获取新配置失败")
                    return False
                self.logger.bind(tag=TAG).info(f"获取新配置成功")
                # 检查 VAD 和 ASR 类型是否需要更新
                update_vad = check_vad_update(self.config, new_config)
                update_asr = check_asr_update(self.config, new_config)
                self.logger.bind(tag=TAG).info(
                    f"检查VAD和ASR类型是否需要更新: {update_vad} {update_asr}"
                )
                # 更新配置
                self.config = new_config
                # 重新初始化组件
                modules = initialize_modules(
                    self.logger,
                    new_config,
                    update_vad,
                    update_asr,
                    "LLM" in new_config["selected_module"],
                    False,
                    "Memory" in new_config["selected_module"],
                    "Intent" in new_config["selected_module"],
                )

                # 更新组件实例
                if "vad" in modules:
                    self._vad = modules["vad"]
                if "asr" in modules:
                    self._asr = modules["asr"]
                if "llm" in modules:
                    self._llm = modules["llm"]
                if "intent" in modules:
                    self._intent = modules["intent"]
                if "memory" in modules:
                    self._memory = modules["memory"]
                self.logger.bind(tag=TAG).info(f"更新配置任务执行完毕")
                return True
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新服务器配置失败: {str(e)}")
            return False

    async def register_connection(self, handler):
        """注册一个活跃的 WebSocket 连接。

        同设备旧连接失效（20261128_ai-settings-switch-timeout，AC-37）：设备重启/
        切网后会以同一 device_id 重连，旧连接对象在服务端可能仍残留且 mcp_client.ready
        仍为真（TCP FIN 未到、标记粘滞）。若不处理，select_device_connection 在新连接
        MCP 未就绪时会倒序回退选中旧连接，对其发工具调用并等满 30s → TimeoutError。
        故注册新连接时，把同 device_id 的旧连接标记为可疑（复用既有 suspect 判据，
        120s 冷却），使其对本链路不可选；不改 ready、不关 WS、不触发设备重连。
        """
        device_id = getattr(handler, "device_id", None)
        async with self._connections_lock:
            stale = [
                h for h in self._connections
                if h is not handler and device_id is not None
                and getattr(h, "device_id", None) == device_id
            ]
            self._connections.append(handler)
        # 锁外 await：避免持 _connections_lock 等待 mcp_client.lock。
        for old in stale:
            old_mcp = getattr(old, "mcp_client", None)
            if old_mcp is not None and hasattr(old_mcp, "mark_suspect"):
                await old_mcp.mark_suspect()
        self.logger.bind(tag=TAG).info(
            f"[emoji诊断] 设备已注册到 ws_server实例id={id(self)}, "
            f"device_id={device_id}, 当前连接数={len(self._connections)}, "
            f"同设备旧连接标记可疑数={len(stale)}"
        )

    async def unregister_connection(self, handler):
        """注销一个 WebSocket 连接"""
        async with self._connections_lock:
            if handler in self._connections:
                self._connections.remove(handler)
        # 诊断埋点：记录连接注销与剩余连接数，用于对照 AI 设置超时期间
        # 设备连接是否被关闭/重连。仅观测，不改变注销行为。
        same_device = [
            id(h)
            for h in self._connections
            if getattr(h, "device_id", None) == getattr(handler, "device_id", None)
        ]
        self.logger.bind(tag=TAG).info(
            f"[AI-SETTINGS-DIAG] 连接注销 device_id={getattr(handler, 'device_id', None)} "
            f"conn_id={id(handler)} 同设备剩余连接={same_device} 总连接数={len(self._connections)}"
        )

    async def get_online_device_ids(self) -> set:
        """返回当前所有活跃 WebSocket 连接对应的设备ID集合。

        设备状态（在线 / 离线）即由这些实时连接推导得出：
        只要某 device_id 当前存在一条活跃的 WebSocket 连接，即视为在线。
        """
        async with self._connections_lock:
            return {
                getattr(h, "device_id", None)
                for h in self._connections
                if getattr(h, "device_id", None)
            }

    async def send_to_device(self, device_id: str, message: str) -> bool:
        """向指定设备的活跃连接下发一帧；无连接返回 False（20261202_device-info-align S-4）。"""
        async with self._connections_lock:
            targets = [
                h for h in self._connections
                if getattr(h, "device_id", None) == device_id
            ]
        if not targets:
            return False
        for handler in targets:
            try:
                await handler.websocket.send(message)
            except Exception as e:
                self.logger.bind(tag=TAG).warning(f"设备命令下发失败 device_id={device_id}: {e}")
                return False
        return True

    async def broadcast(self, message: str):
        """向所有活跃的 WebSocket 连接广播消息"""
        async with self._connections_lock:
            connections = list(self._connections)
        for handler in connections:
            try:
                await handler.websocket.send(message)
            except Exception as e:
                self.logger.bind(tag=TAG).warning(f"广播消息失败: {e}")

    async def _handle_auth(self, websocket: websockets.ServerConnection):
        # 先认证，后建立连接
        if self.auth_enable:
            headers = dict(websocket.request.headers)
            device_id = headers.get("device-id", None)
            client_id = headers.get("client-id", None)
            if self.allowed_devices and device_id in self.allowed_devices:
                # 如果属于白名单内的设备，不校验token，直接放行
                return
            else:
                # 否则校验token
                token = headers.get("authorization", "")
                if token.startswith("Bearer "):
                    token = token[7:]  # 移除'Bearer '前缀
                else:
                    raise AuthenticationError("Missing or invalid Authorization header")
                # 进行认证
                auth_success = self.auth.verify_token(
                    token, client_id=client_id, username=device_id
                )
                if not auth_success:
                    raise AuthenticationError("Invalid token")
