import json

from plugins_func.register import register_function, ToolType, ActionResponse, Action
from config.logger import setup_logging
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

# 与设备侧 clock_timezone.h 的 kDeviceSetTimezoneAction 保持一致
# （specs/specs/clock-theme/specify/embedded2-api.md §1.13）
DEVICE_SET_TIMEZONE_ACTION = "self.device.set_timezone"

# timezone_offset 合法范围（分钟，东为正）；与迁移 CHECK / 设备侧校验同口径
TIMEZONE_OFFSET_MIN = -86400
TIMEZONE_OFFSET_MAX = 86400

set_device_timezone_function_desc = {
    "type": "function",
    "function": {
        "name": "set_device_timezone",
        "description": (
            "设置设备时区偏移（分钟，东为正，如 480 表示 UTC+8）。调用后服务端会向设备下发时区"
            "设置消息，设备立即应用并持久化（无需重启），钟面按新时区显示。"
            "注意：仅用于用户明确要求修改设备时区的场景。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "timezone_offset": {
                    "type": "integer",
                    "description": "时区偏移，单位分钟，东为正（480 = UTC+8，-300 = UTC-5）",
                }
            },
            "required": ["timezone_offset"],
        },
    },
}


def is_valid_timezone_offset(offset) -> bool:
    """timezone_offset 校验（纯函数，无外部依赖，便于单测直测）。

    仅接受 [-86400, 86400] 内的整数（分钟，东为正）；布尔值视为非法
    （bool 是 int 子类，显式排除）。
    """
    if isinstance(offset, bool) or not isinstance(offset, int):
        return False
    return TIMEZONE_OFFSET_MIN <= offset <= TIMEZONE_OFFSET_MAX


def build_set_timezone_frame(offset: int) -> dict:
    """构造设备下发帧（纯函数，无外部依赖，便于单测直测）。

    帧形状（xiaozhi 通道，不新增消息类型，与 update_clock_theme/update_sleep_theme
    共用同一条通道仅动作名区分）：无 url 字段——时区设置非下载类动作；
    {"type":"xiaozhi","action":"self.device.set_timezone","timezone_offset":<int>}。
    """
    return {
        "type": "xiaozhi",
        "action": DEVICE_SET_TIMEZONE_ACTION,
        "timezone_offset": int(offset),
    }


async def send_device_timezone(conn: "ConnectionHandler", offset: int) -> bool:
    """经 xiaozhi 通道下发时区设置帧（T52，xiaozhi-server-api.md §1.5）。

    与 send_xiaozhi 同通道同范式（json.dumps 默认空格变体由设备侧解析容忍）；
    发送失败仅告警不上抛（会话不中断），返回是否成功。
    """
    try:
        await conn.websocket.send(
            json.dumps(build_set_timezone_frame(offset))
        )
        return True
    except Exception as e:
        logger.bind(tag=TAG).warning(f"下发设备时区设置失败，错误:{e}")
        return False


@register_function(
    "set_device_timezone", set_device_timezone_function_desc, ToolType.SYSTEM_CTL
)
def set_device_timezone(conn: "ConnectionHandler", timezone_offset: int | None = None):
    """下发设备时区设置（20261114_device-timezone，xiaozhi-server-api.md §1.5）。

    经 xiaozhi 通道下发 build_set_timezone_frame(offset) 帧，设备侧 setenv TZ +
    tzset + NVS 持久化并立即重渲钟面（embedded2-api.md §1.13，无需重启）。
    越界/非法 timezone_offset 拒绝下发；异步发送经 conn.loop.create_task 提交到连接
    所属事件循环（同 update_clock_theme 范式，避免在工具执行线程直接 await websocket）。
    """
    try:
        if not is_valid_timezone_offset(timezone_offset):
            logger.bind(tag=TAG).warning(
                f"set_device_timezone: timezone_offset 非法，拒绝下发: {timezone_offset!r}"
            )
            return ActionResponse(
                action=Action.NONE,
                result="timezone_offset 非法",
                response="时区偏移不合法，未下发设置",
            )
        if not conn.loop.is_running():
            logger.bind(tag=TAG).error("事件循环未运行，无法下发时区设置")
            return ActionResponse(
                action=Action.RESPONSE, result="系统繁忙", response="请稍后再试"
            )
        conn.loop.create_task(send_device_timezone(conn, timezone_offset))
        logger.bind(tag=TAG).info(f"设备时区设置已下发: {timezone_offset}")
        return ActionResponse(
            action=Action.RESPONSE,
            result="时区设置已下发",
            response="设备时区已更新，钟面将按新时区显示",
        )
    except Exception as e:
        logger.bind(tag=TAG).error(f"下发设备时区设置错误: {e}")
        return ActionResponse(action=Action.NONE, result="下发失败", response="")
