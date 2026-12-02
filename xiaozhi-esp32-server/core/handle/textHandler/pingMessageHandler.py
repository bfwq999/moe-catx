import json
import time
from typing import Dict, Any

from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType

TAG = __name__


class PingMessageHandler(TextMessageHandler):
    """Ping消息处理器，用于保持WebSocket连接"""

    @property
    def message_type(self) -> TextMessageType:
        return TextMessageType.PING

    async def handle(self, conn, msg_json: Dict[str, Any]) -> None:
        """
        处理PING消息，发送PONG响应
        消息格式：{"type": "ping"}
        Args:
            conn: WebSocket连接对象
            msg_json: PING消息的JSON数据
        """
        # 检查是否启用了WebSocket心跳功能（缺省开启，与固件常驻心跳配套）
        enable_websocket_ping = conn.config.get("enable_websocket_ping", True)
        if not enable_websocket_ping:
            conn.logger.debug(f"WebSocket心跳功能未启用，忽略PING消息")
            return

        try:
            conn.logger.debug(f"收到PING消息，发送PONG响应")
            # 心跳只刷新保活时间戳，不刷新 last_activity_time（REQ-10）：
            # 保活仅用于阻止连接超时关闭，不得压制"无语音自动结束对话"。
            conn.last_keepalive_time = time.time() * 1000
            # 构造PONG响应消息
            pong_message = {
                "type": "pong",
                "timestamp": time.strftime("%Y-%m-%d %H:%M:%S", time.localtime()),
            }

            # 发送PONG响应
            await conn.websocket.send(json.dumps(pong_message))

        except Exception as e:
            conn.logger.error(f"处理PING消息时发生错误: {e}")
