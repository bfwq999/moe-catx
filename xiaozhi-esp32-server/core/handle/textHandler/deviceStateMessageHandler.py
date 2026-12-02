# -*- coding: utf-8 -*-
"""device_state 报文处理器（moecat-home · server 份 §1.1，归属 20261102_moecat-home）。

设备上报电量 / 充电 / 在线事实：钳制校验 → t_device_state 落库 → 按 t_devices 绑定
用户推一帧 state{deviceId,battery,charging}。业务逻辑单点在
core/api/moecat_home_forward.py（转写映射 §1.5 / 状态模块），本类只做分发接线。
"""
from typing import Any, Dict, TYPE_CHECKING

from core.api.moecat_home_forward import handle_device_state
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType

if TYPE_CHECKING:
    from core.connection import ConnectionHandler


class DeviceStateTextMessageHandler(TextMessageHandler):
    """device_state 消息处理器（AC-30）。"""

    @property
    def message_type(self) -> TextMessageType:
        return TextMessageType.DEVICE_STATE

    async def handle(self, conn: "ConnectionHandler", msg_json: Dict[str, Any]) -> None:
        await handle_device_state(conn, msg_json)
