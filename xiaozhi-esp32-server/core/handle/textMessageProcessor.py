import json
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler
from core.handle.textMessageHandlerRegistry import TextMessageHandlerRegistry

TAG = __name__


class TextMessageProcessor:
    """消息处理器主类"""

    def __init__(self, registry: TextMessageHandlerRegistry):
        self.registry = registry

    async def process_message(self, conn: "ConnectionHandler", message: str) -> None:
        """处理消息的主入口"""
        try:
            # 解析JSON消息
            msg_json = json.loads(message)

            # 处理JSON消息
            if isinstance(msg_json, dict):
                # 兼容设备侧新信封格式（specs/transport REQ-8 / xiaozhi-service REQ-48）：
                # 上行报文由「session_id + type + 业务字段平铺」改为固定信封
                # {"session_id": "xxx", "type": "xxx", "payload": {"state": "...", ...}}。
                # 这里把 payload 拍平合并到顶层（payload 字段优先），使既有按平铺字段取值的
                # handler 零改动即兼容；旧平铺格式（无 payload 键）路径完全不变。
                payload = msg_json.get("payload")
                if isinstance(payload, dict):
                    msg_json = {**msg_json, **payload}

                message_type = msg_json.get("type")

                # 记录日志
                conn.logger.bind(tag=TAG).info(f"收到{message_type}消息：{message}")

                # 获取并执行处理器
                handler = self.registry.get_handler(message_type)
                if handler:
                    await handler.handle(conn, msg_json)
                else:
                    conn.logger.bind(tag=TAG).error(f"收到未知类型消息：{message}")
            # 处理纯数字消息
            elif isinstance(msg_json, int):
                conn.logger.bind(tag=TAG).info(f"收到数字消息：{message}")
                await conn.websocket.send(message)

        except json.JSONDecodeError:
            # 非JSON消息直接转发
            conn.logger.bind(tag=TAG).error(f"解析到错误的消息：{message}")
            await conn.websocket.send(message)
