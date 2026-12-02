# -*- coding: utf-8 -*-
"""device_event 报文处理器（moecat-home · server 份 §1.2，归属 20261102_moecat-home）。

设备上报触摸 / 拿起 / 摇晃互动事实：action 校验 → 120ms 合并窗口去重 → 服务端心情
+1（初值 100、钳制 [0,100]，固件不上报 mood，INV-6）→ 按 t_devices 绑定用户先推
事件帧（touch / imu）再推 state{deviceId,mood}。业务逻辑单点在
core/api/moecat_home_forward.py。
"""
from typing import Any, Dict, TYPE_CHECKING

from core.api.moecat_home_forward import handle_device_event
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType

if TYPE_CHECKING:
    from core.connection import ConnectionHandler


class DeviceEventTextMessageHandler(TextMessageHandler):
    """device_event 消息处理器（AC-31 / AC-32）。"""

    @property
    def message_type(self) -> TextMessageType:
        return TextMessageType.DEVICE_EVENT

    async def handle(self, conn: "ConnectionHandler", msg_json: Dict[str, Any]) -> None:
        await handle_device_event(conn, msg_json)
