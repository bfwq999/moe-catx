from plugins_func.register import register_function, ToolType, ActionResponse, Action
from config.logger import setup_logging
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

update_xiaozhi_function_desc = {
    "type": "function",
    "function": {
        "name": "update_xiaozhi",
        "description": (
            "更新设备端数字人主题包（换角色/换外观）。调用后服务端会向设备下发主题包下载地址，"
            "设备自动下载、校验并热替换生效（无需重启）。"
            "url 必须是设备网络可达的 .bin/.dhpack 绝对地址；未提供 url 时不下发。"
            "注意：仅用于用户明确要求更换数字人外观/角色的场景。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "url": {
                    "type": "string",
                    "description": "主题包（.bin/.dhpack）的下载地址，设备可访问的绝对 URL",
                }
            },
            "required": ["url"],
        },
    },
}


@register_function(
    "update_xiaozhi", update_xiaozhi_function_desc, ToolType.SYSTEM_CTL
)
def update_xiaozhi(conn: "ConnectionHandler", url: str | None = None):
    """下发数字人主题包更新（V16 REQ-16.2，specs/digital-human design §16.6）。

    经 textUtils.send_xiaozhi 下发 {"type":"xiaozhi","url":...}，设备侧
    下载-校验-翻槽并热替换（REQ-15.3/REQ-17）。空/非法 url 拒绝下发。
    异步发送经 conn.loop.create_task 提交到连接所属事件循环（同 play_music 范式，
    避免在工具执行线程直接 await 连接的 websocket）。
    """
    try:
        if url is None or not url.strip() or not url.strip().lower().startswith(
            ("http://", "https://")
        ):
            logger.bind(tag=TAG).warning(f"update_xiaozhi: url 非法，拒绝下发: {url!r}")
            return ActionResponse(
                action=Action.NONE, result="url 非法", response="主题包地址不合法，未下发更新"
            )
        from core.utils.textUtils import send_xiaozhi

        if not conn.loop.is_running():
            logger.bind(tag=TAG).error("事件循环未运行，无法下发主题更新")
            return ActionResponse(
                action=Action.RESPONSE, result="系统繁忙", response="请稍后再试"
            )
        conn.loop.create_task(send_xiaozhi(conn, url.strip(), action="update"))
        logger.bind(tag=TAG).info(f"主题包更新已下发: {url}")
        return ActionResponse(
            action=Action.RESPONSE, result="更新已下发", response="数字人主题更新已下发，设备将自动替换"
        )
    except Exception as e:
        logger.bind(tag=TAG).error(f"下发主题更新错误: {e}")
        return ActionResponse(
            action=Action.NONE, result="下发失败", response=""
        )
