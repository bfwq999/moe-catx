# -*- coding: utf-8 -*-
"""设备维护上行帧的分发接线（20261202_device-info-align 第二轮）。

四类帧的业务逻辑单点在 core/api/maintenance_forward.py；本模块只把报文分派过去。
"""
from typing import Any, Dict, TYPE_CHECKING

from core.api.maintenance_forward import handle_uplink
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType

if TYPE_CHECKING:
    from core.connection import ConnectionHandler


class _MaintenanceTextMessageHandler(TextMessageHandler):
    _type: TextMessageType

    @property
    def message_type(self) -> TextMessageType:
        return self._type

    async def handle(self, conn: "ConnectionHandler", msg_json: Dict[str, Any]) -> None:
        await handle_uplink(
            getattr(conn, "device_id", None), self._type.value, msg_json.get("payload") or {}
        )


class OtaTriggerResultTextMessageHandler(_MaintenanceTextMessageHandler):
    _type = TextMessageType.OTA_TRIGGER_RESULT


class OtaProgressTextMessageHandler(_MaintenanceTextMessageHandler):
    _type = TextMessageType.OTA_PROGRESS


class OtaResultTextMessageHandler(_MaintenanceTextMessageHandler):
    _type = TextMessageType.OTA_RESULT


class FactoryResetResultTextMessageHandler(_MaintenanceTextMessageHandler):
    _type = TextMessageType.FACTORY_RESET_RESULT
