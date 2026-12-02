# -*- coding: utf-8 -*-
"""xiaozhi_theme_state 报文处理器（20261116_standard-emotion-set · T38-7 / server-api §1.12）。

设备当前主题上报受理分支：解析 ``theme_id`` → 经 ``device_theme.validate_theme_id``
索引校验 → 有效则记入连接态内存属性 ``conn.device_theme_id``（不落库、不产生下行）；
无效/未登记不采纳（保留原值或 None）。受理后若主题发生变化，向连接执行器补调度
一轮提示词重渲染（§1.11「换主题后重渲染」：初始增强提示词在连接建立期渲染一次，
设备上报可能晚于该时点，须保证上报后下一轮渲染取到新主题）。
"""
from typing import Any, Dict, TYPE_CHECKING

from config.logger import setup_logging
from core.handle.textMessageHandler import TextMessageHandler
from core.handle.textMessageType import TextMessageType
from core.utils import device_theme

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
_LOGGER = setup_logging()


class XiaozhiThemeStateMessageHandler(TextMessageHandler):
    """xiaozhi_theme_state 消息处理器（server-api §1.12 / DEC-5，AC-107/108/110）。"""

    @property
    def message_type(self) -> TextMessageType:
        return TextMessageType.XIAOZHI_THEME_STATE

    async def handle(self, conn: "ConnectionHandler", msg_json: Dict[str, Any]) -> None:
        try:
            theme_id = msg_json.get("theme_id")
            # 载荷校验：缺载荷/非串/空串 → 忽略（debug 日志，不采纳不崩）
            if not isinstance(theme_id, str) or not theme_id:
                _LOGGER.bind(tag=TAG).debug("主题状态上报缺少合法 theme_id，忽略")
                return

            # 索引校验：未登记主题不采纳（保留连接态原值，不清空）
            validated = device_theme.validate_theme_id(theme_id)
            if validated is None:
                _LOGGER.bind(tag=TAG).warning(
                    f"主题状态上报未登记主题 theme_id={theme_id}，不采纳"
                )
                return

            previous = getattr(conn, "device_theme_id", None)
            conn.device_theme_id = validated
            _LOGGER.bind(tag=TAG).info(
                f"设备当前主题已受理: theme_id={validated}（原值 {previous!r}）"
            )

            if validated == previous:
                return
            # 补渲染时点（§1.11 换主题后重渲染 / AC-107）：主题首次采纳或变化时，
            # 经连接执行器补一轮提示词重渲染（连接建立期的初始渲染可能早于上报）；
            # 无执行器的替身连接安全跳过。重渲染在执行器线程内进行，不阻塞既有分发。
            executor = getattr(conn, "executor", None)
            rerender = getattr(conn, "_init_prompt_enhancement", None)
            if executor is not None and callable(rerender):
                executor.submit(rerender)
        except Exception as exc:
            # 受理链路安全兜底：任何异常只告警，绝不中断设备连接
            _LOGGER.bind(tag=TAG).warning(f"主题状态受理异常: {type(exc).__name__}")
