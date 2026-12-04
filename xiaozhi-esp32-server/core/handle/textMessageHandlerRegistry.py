from typing import Dict, Optional

from core.handle.textHandler.abortMessageHandler import AbortTextMessageHandler
from core.handle.textHandler.deviceEventMessageHandler import DeviceEventTextMessageHandler
from core.handle.textHandler.deviceStateMessageHandler import DeviceStateTextMessageHandler
from core.handle.textHandler.helloMessageHandler import HelloTextMessageHandler
from core.handle.textHandler.iotMessageHandler import IotTextMessageHandler
from core.handle.textHandler.listenMessageHandler import ListenTextMessageHandler
from core.handle.textHandler.mcpMessageHandler import McpTextMessageHandler
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textHandler.serverMessageHandler import ServerTextMessageHandler
from core.handle.textHandler.pingMessageHandler import PingMessageHandler
from core.handle.textHandler.xiaozhiThemeProgressMessageHandler import (
    XiaozhiThemeProgressMessageHandler,
)
from core.handle.textHandler.xiaozhiThemeStateMessageHandler import (
    XiaozhiThemeStateMessageHandler,
)
from core.handle.textHandler.maintenanceMessageHandler import (
    FactoryResetResultTextMessageHandler,
    OtaProgressTextMessageHandler,
    OtaResultTextMessageHandler,
    OtaTriggerResultTextMessageHandler,
)

TAG = __name__


class TextMessageHandlerRegistry:
    """消息处理器注册表"""

    def __init__(self):
        self._handlers: Dict[str, TextMessageHandler] = {}
        self._register_default_handlers()

    def _register_default_handlers(self) -> None:
        """注册默认的消息处理器"""
        handlers = [
            HelloTextMessageHandler(),
            AbortTextMessageHandler(),
            ListenTextMessageHandler(),
            IotTextMessageHandler(),
            McpTextMessageHandler(),
            ServerTextMessageHandler(),
            PingMessageHandler(),
            # moecat-home（20261102_moecat-home）：设备事实上报受理分支 +2（不改握手/索引/broadcast）
            DeviceStateTextMessageHandler(),
            DeviceEventTextMessageHandler(),
            # digital-human（20261106_dh-expr-pack-ui）：主题包下载进度上报受理分支（AC-93）
            XiaozhiThemeProgressMessageHandler(),
            # digital-human（20261116_standard-emotion-set T38-7）：设备当前主题上报
            # 受理分支（server-api §1.12，AC-107/108/110；轻量、不落库、不下行）
            XiaozhiThemeStateMessageHandler(),
            # 设备维护上行帧（20261202_device-info-align 第二轮）
            OtaTriggerResultTextMessageHandler(),
            OtaProgressTextMessageHandler(),
            OtaResultTextMessageHandler(),
            FactoryResetResultTextMessageHandler(),
        ]

        for handler in handlers:
            self.register_handler(handler)

    def register_handler(self, handler: TextMessageHandler) -> None:
        """注册消息处理器"""
        self._handlers[handler.message_type.value] = handler

    def get_handler(self, message_type: str) -> Optional[TextMessageHandler]:
        """获取消息处理器"""
        return self._handlers.get(message_type)

    def get_supported_types(self) -> list:
        """获取支持的消息类型"""
        return list(self._handlers.keys())
