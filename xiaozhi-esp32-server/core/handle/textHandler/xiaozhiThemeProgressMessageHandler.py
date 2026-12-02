# -*- coding: utf-8 -*-
"""xiaozhi_theme_progress 报文处理器（20261106_dh-expr-pack-ui · AC-93）。

设备主题包下载进度上报受理分支（不改握手/索引/broadcast）：业务逻辑单点在
core/api/xiaozhi_theme_progress.py（载荷校验 / 登记校验 / t_user_theme 落库），
本类只做分发接线（同 device_state/device_event 先例）。
"""
from typing import Any, Dict, TYPE_CHECKING

from core.api.xiaozhi_theme_progress import handle_xiaozhi_theme_progress
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType

if TYPE_CHECKING:
    from core.connection import ConnectionHandler


class XiaozhiThemeProgressMessageHandler(TextMessageHandler):
    """xiaozhi_theme_progress 消息处理器（AC-93 / IT-11）。"""

    @property
    def message_type(self) -> TextMessageType:
        return TextMessageType.XIAOZHI_THEME_PROGRESS

    async def handle(self, conn: "ConnectionHandler", msg_json: Dict[str, Any]) -> None:
        await handle_xiaozhi_theme_progress(conn, msg_json)
