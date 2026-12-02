from plugins_func.register import register_function, ToolType, ActionResponse, Action
from config.logger import setup_logging
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

handle_exit_intent_function_desc = {
    "type": "function",
    "function": {
        "name": "handle_exit_intent",
        "description": (
            "当用户想要结束对话、说出再见/拜拜/晚安/待机/退下 等告别语，或明确表示不想继续聊天时调用。"
            "调用后设备会回到待机(idle)状态并保持连接，可随时再次唤醒。"
            "注意：仅用于'结束本次对话回到待机'，不要用于'关闭或退出整个系统'。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "say_goodbye": {
                    "type": "string",
                    "description": "和用户友好结束对话的告别语",
                }
            },
            "required": ["say_goodbye"],
        },
    },
}


@register_function(
    "handle_exit_intent", handle_exit_intent_function_desc, ToolType.SYSTEM_CTL
)
def handle_exit_intent(conn: "ConnectionHandler", say_goodbye: str | None = None):
    # 处理退出意图：让设备切回 idle 并保持连接，可再次唤醒（见 specs/wake REQ-16~REQ-19）
    try:
        if say_goodbye is None:
            say_goodbye = "再见，祝您生活愉快！"
        # 下发 listen stop：设备播完告别语后切回 idle，不关闭 WebSocket 连接
        conn._send_end_session_command()
        logger.bind(tag=TAG).info(f"退出意图已处理，设备将切回 idle:{say_goodbye}")
        return ActionResponse(
            action=Action.RESPONSE, result="退出意图已处理", response=say_goodbye
        )
    except Exception as e:
        logger.bind(tag=TAG).error(f"处理退出意图错误: {e}")
        return ActionResponse(
            action=Action.NONE, result="退出意图处理失败", response=""
        )
