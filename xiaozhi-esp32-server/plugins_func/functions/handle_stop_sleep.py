import asyncio

from plugins_func.register import register_function, ToolType, ActionResponse, Action
from config.logger import setup_logging
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

stop_sleep_music_function_desc = {
    "type": "function",
    "function": {
        "name": "stop_sleep_music",
        "description": (
            "当用户在设备播放助眠音乐（睡眠模式）期间，表达要停止音乐/不想听了/"
            "关掉助眠音/晚安准备睡觉等意图时调用。调用后设备会退出睡眠模式、"
            "停止助眠音乐并回到待机状态。"
            "注意：仅当设备正在播放助眠音乐时使用；"
            "如果用户只是想结束对话（说再见/拜拜），请改用 handle_exit_intent。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "reply": {
                    "type": "string",
                    "description": "和用户友好确认停止助眠音乐的回复语",
                }
            },
            "required": ["reply"],
        },
    },
}


async def _do_stop_sleep(conn: "ConnectionHandler"):
    """经设备端 MCP 工具 self.sleep.stop 下发退出睡眠模式（与手机停止按钮同路径）。"""
    mcp_client = getattr(conn, "mcp_client", None)
    if mcp_client is None or not await mcp_client.is_ready():
        raise RuntimeError("设备 MCP 尚未就绪")
    from core.providers.tools.device_mcp import call_mcp_tool

    await call_mcp_tool(
        conn, mcp_client, "self.sleep.stop", {},
        skip_has_tool=True, timeout=15,
    )
    # 同步清理本地泵与播放状态（设备随后上报 stopped 兜底）
    pump = getattr(conn, "sleep_music_pump", None)
    if pump is not None:
        await pump.stop()
        conn.sleep_music_pump = None
    conn.sleep_state = {
        "scene_id": (getattr(conn, "sleep_state", None) or {}).get("scene_id"),
        "state": "stopped",
        "reason": "voice",
    }


@register_function(
    "stop_sleep_music", stop_sleep_music_function_desc, ToolType.SYSTEM_CTL
)
def stop_sleep_music(conn: "ConnectionHandler", reply: str | None = None):
    """语音停止睡眠音乐（specs/sleep REQ-8）。插件在事件循环线程同步执行，
    故仅调度协程、不阻塞等待（与 handle_exit_intent 同模式）。"""
    try:
        if reply is None:
            reply = "好的，已为您停止助眠音乐，晚安～"
        if conn.loop is None:
            raise RuntimeError("连接事件循环未就绪")
        asyncio.run_coroutine_threadsafe(_do_stop_sleep(conn), conn.loop)
        logger.bind(tag=TAG).info(f"语音停止睡眠音乐已调度下发: {reply}")
        return ActionResponse(action=Action.RESPONSE, result="已停止助眠音乐", response=reply)
    except Exception as e:
        logger.bind(tag=TAG).error(f"语音停止睡眠音乐失败: {e}")
        return ActionResponse(
            action=Action.RESPONSE, result="停止助眠音乐失败",
            response="抱歉，停止助眠音乐时遇到了一点问题，请稍后再试或使用手机停止。",
        )
