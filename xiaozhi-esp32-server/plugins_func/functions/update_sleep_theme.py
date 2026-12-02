from plugins_func.register import register_function, ToolType, ActionResponse, Action
from config.logger import setup_logging
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

update_sleep_theme_function_desc = {
    "type": "function",
    "function": {
        "name": "update_sleep_theme",
        "description": (
            "更新设备端睡眠主题包（换睡眠表盘外观）。调用后服务端会向设备下发主题包下载地址，"
            "设备自动下载、校验并热替换生效（无需重启）。"
            "url 必须是设备网络可达的绝对地址；未提供 url 时不下发。"
            "注意：仅用于用户明确要求更换睡眠表盘主题的场景。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "url": {
                    "type": "string",
                    "description": "睡眠主题包的下载地址，设备可访问的绝对 URL",
                }
            },
            "required": ["url"],
        },
    },
}


def is_valid_theme_url(url: str | None) -> bool:
    """主题包下载地址校验（纯函数，无外部依赖，便于单测直测）。

    仅接受非空且以 http:// 或 https:// 开头的绝对地址。
    """
    if url is None:
        return False
    candidate = url.strip()
    return bool(candidate) and candidate.lower().startswith(("http://", "https://"))


@register_function(
    "update_sleep_theme", update_sleep_theme_function_desc, ToolType.SYSTEM_CTL
)
def update_sleep_theme(conn: "ConnectionHandler", url: str | None = None):
    """下发睡眠主题包更新（20261021_sleep-mode 增轮，xiaozhi-server F-1）。

    经 textUtils.send_xiaozhi 下发
    {"type":"xiaozhi","url":...,"action":"update_sleep_theme","session_id":...}，
    设备侧下载-校验-翻槽并热替换生效（sleep F-1 AC-10 / F-5 AC-13，无需重启）。

    与 update_xiaozhi（数字人）唯一差异是 action 取值：设备侧在
    OnXiaozhiThemeMessage 内按 action 分发到睡眠主题管理器。空/非法 url 拒绝下发；
    异步发送经 conn.loop.create_task 提交到连接所属事件循环（同 update_xiaozhi 范式，
    避免在工具执行线程直接 await 连接的 websocket）。
    """
    try:
        if not is_valid_theme_url(url):
            logger.bind(tag=TAG).warning(
                f"update_sleep_theme: url 非法，拒绝下发: {url!r}"
            )
            return ActionResponse(
                action=Action.NONE,
                result="url 非法",
                response="睡眠主题包地址不合法，未下发更新",
            )
        from core.utils.textUtils import send_xiaozhi

        if not conn.loop.is_running():
            logger.bind(tag=TAG).error("事件循环未运行，无法下发睡眠主题更新")
            return ActionResponse(
                action=Action.RESPONSE, result="系统繁忙", response="请稍后再试"
            )
        conn.loop.create_task(
            send_xiaozhi(conn, url.strip(), action="update_sleep_theme")
        )
        logger.bind(tag=TAG).info(f"睡眠主题包更新已下发: {url}")
        return ActionResponse(
            action=Action.RESPONSE,
            result="更新已下发",
            response="睡眠主题更新已下发，设备将自动替换",
        )
    except Exception as e:
        logger.bind(tag=TAG).error(f"下发睡眠主题更新错误: {e}")
        return ActionResponse(action=Action.NONE, result="下发失败", response="")
