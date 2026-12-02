# -*- coding: utf-8 -*-
"""MCP 工具 self.reminder.add（moecat-remind C-7 · 小智语音添加提醒）。

暴露给「小智」对话系统的服务端 MCP 工具：语音经 LLM function call 调用本工具即可
添加提醒 / 闹钟，与既有 self.alarm.* 同族（服务端侧工具名常量与 self.alarm.* 同处
device_mcp 域）。本期仅做 add（query / delete 可扩展、不在本期）。

同源落库（AC-32）：入参校验与落库编排完全复用 RemindHandler 的 save_alarm /
save_reminder（与 API-2 / API-4 同一入口，不另写落库）；处理在 worker 线程的独立
事件循环中驱动协程（对话侧工具执行器在事件循环线程上同步调用插件函数，
无法在原循环上等待自身协程；落库走同步 SQLite、耗时毫秒级，与 mcp_handler
既有同步落库口径一致）。下发尝试在本协程内静默降级（设备离线仅日志，
不向对话返回错误；跨事件循环的 WebSocket 下发安全起见不绑定对话连接，
由移动端/设备端经既有下行链路另行同步）。

鉴权与隔离（AC-34）：会话绑定 user 唯一真源是 conn.device_id → t_devices 归属，
**不接受调用方传入的 user_id**；显式携带他人 user_id 的调用直接返回隔离失败、
不为他人建行。
"""
import asyncio
import concurrent.futures
import json

from config.logger import setup_logging
from core.user.database import get_session
from core.user.models import Device
from plugins_func.register import Action, ActionResponse, ToolType, register_function

TAG = __name__
logger = setup_logging()

# 服务端 MCP 工具名（与 self.alarm.* 同族命名，C-7）
MCP_REMINDER_ADD_TOOL = "self.reminder.add"

# 对话侧驱动同源编排协程的超时（秒）：落库为本地 SQLite（毫秒级），
# 超时视为编排异常，向对话返回失败且不产生部分写入（协程被弃置、事务由会话关闭回滚）
_ORCHESTRATION_TIMEOUT_SECONDS = 30


def _run_orchestration(coro_factory):
    """在 worker 线程的独立事件循环中驱动同源编排协程至完成，返回其结果。

    对话侧工具执行（ServerPluginExecutor）在事件循环线程上同步调用插件函数，
    不能在原循环上阻塞等待自身协程；落库与设备解析为同步 SQLite/ORM 操作，
    故交由单工作线程的独立循环执行，超时兜底防悬挂。
    """
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
        return pool.submit(lambda: asyncio.run(coro_factory())).result(
            timeout=_ORCHESTRATION_TIMEOUT_SECONDS
        )


def _resolve_session_user(conn) -> int | None:
    """从对话会话绑定的设备解析当前用户（小智对话已绑定当前用户，C-7 鉴权口径）。

    唯一真源：conn.device_id → t_devices.user_id（与设备上行通知处理同源）。
    未绑定 / 无法解析返回 None。
    """
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        return None
    session = get_session()
    try:
        device = (
            session.query(Device).filter(Device.device_id == device_id).first()
        )
        return int(device.user_id) if device is not None else None
    except Exception as e:
        logger.bind(tag=TAG).error(f"解析会话用户失败: {e}")
        return None
    finally:
        session.close()


def _isolation_check(fields: dict, session_user_id: int) -> str | None:
    """AC-34 隔离：显式携带 user_id 时必须等于会话用户，否则返回失败文案。

    工具不为他人建行：LLM 幻觉带出的 user_id 与会话用户不一致即拒绝落库。
    """
    carried = fields.get("user_id")
    if carried is None:
        return None
    try:
        carried_id = int(carried)
    except (TypeError, ValueError):
        return "隔离校验失败：user_id 参数不合法，已拒绝本次添加"
    if carried_id != int(session_user_id):
        logger.bind(tag=TAG).warning(
            f"self.reminder.add 隔离拦截: 会话用户 {session_user_id} 试图为 {carried_id} 添加提醒"
        )
        return "隔离校验失败：不能为其他用户添加提醒"
    return None


self_reminder_add_function_desc = {
    "type": "function",
    "function": {
        "name": MCP_REMINDER_ADD_TOOL,
        "description": (
            "为当前用户添加提醒或闹钟（写入服务端提醒配置，进提醒设置页可见）。"
            "当用户说出以下意图时调用此工具：\n"
            "1. 添加闹钟：用户说\"明天七点叫我起床\"\"设一个八点的闹钟\"等，kind=alarm，"
            "hour/minute 取 24 小时制时间，repeat 为周位掩码（0=单次、31=工作日、96=周末、127=每天），"
            "sound 可选 meow/bird，label 可选备注；\n"
            "2. 添加自定义提醒：用户说\"每 30 分钟提醒我喝水\"\"工作时间每小时站起来走走\"等，"
            "kind=custom，title 为提醒名称、content 为播报内容、intervalMinutes 为间隔分钟(1-1440)、"
            "startTime/endTime 为生效时间段 HH:MM（start 必须早于 end）、days 为重复日掩码"
            "（0=每天、31=工作日、96=周末）。\n"
            "不要传 user_id（会话已绑定用户）；参数不全或越界会被拒绝并返回原因。"
        ),
        "parameters": {
            "type": "object",
            "properties": {
                "kind": {
                    "type": "string",
                    "enum": ["alarm", "custom"],
                    "description": "提醒类型：alarm=定时闹钟，custom=自定义提醒",
                },
                "hour": {"type": "integer", "description": "闹钟小时（0-23），kind=alarm 时必填"},
                "minute": {"type": "integer", "description": "闹钟分钟（0-59），kind=alarm 时必填"},
                "repeat": {
                    "type": "integer",
                    "description": "闹钟重复周位掩码（0-127）：0=单次、31=工作日、96=周末、127=每天",
                },
                "sound": {"type": "string", "enum": ["meow", "bird"], "description": "闹钟铃声，缺省 meow"},
                "label": {"type": "string", "description": "闹钟标签备注，可选"},
                "title": {"type": "string", "description": "提醒名称（1-64 字符），kind=custom 时必填"},
                "content": {"type": "string", "description": "提醒播报内容（1-256 字符），kind=custom 时必填"},
                "intervalMinutes": {
                    "type": "integer",
                    "description": "提醒间隔分钟（1-1440），kind=custom 时必填",
                },
                "startTime": {"type": "string", "description": "生效起始 HH:MM，kind=custom 时必填"},
                "endTime": {"type": "string", "description": "生效结束 HH:MM，须晚于 startTime，kind=custom 时必填"},
                "days": {
                    "type": "integer",
                    "description": "重复日周位掩码（0-127）：0=每天、31=工作日、96=周末，kind=custom 时必填",
                },
                "enabled": {"type": "boolean", "description": "是否启用，缺省 true"},
            },
            "required": ["kind"],
        },
    },
}


@register_function(MCP_REMINDER_ADD_TOOL, self_reminder_add_function_desc, ToolType.SYSTEM_CTL)
def self_reminder_add(conn, kind=None, **fields):
    """小智语音添加提醒：与 UI 入口（API-2/API-4）同源的落库编排（AC-32/AC-33/AC-34）。

    成功返回 REQLLM（新建条目摘要交 LLM 组织回复）；校验/隔离失败直接 RESPONSE
    错误文案（不落库）。kind 非法、参数越界与 HTTP 端点同码同文（同一校验函数）。
    """
    # 1. 会话绑定用户（AC-34 强制隔离的基准）
    session_user_id = _resolve_session_user(conn)
    if session_user_id is None:
        device_id = getattr(conn, "device_id", None)
        logger.bind(tag=TAG).warning(
            f"self.reminder.add 无法解析会话用户: device_id={device_id}"
        )
        return ActionResponse(
            action=Action.RESPONSE, response="当前设备尚未绑定用户，无法添加提醒"
        )

    # 2. 显式携带他人 user_id → 隔离失败、不为他人建行（AC-34）
    isolation_error = _isolation_check(fields, session_user_id)
    if isolation_error is not None:
        return ActionResponse(action=Action.RESPONSE, response=isolation_error)
    fields.pop("user_id", None)

    # 3. 复用 RemindHandler 同源落库编排（校验 + 落库 + 尝试下发一体，语音入口=UI 入口）
    payload = dict(fields)
    try:
        # 延迟导入避免 device_mcp/__init__ 装载期的循环依赖
        from core.api.remind_handler import RemindHandler

        handler = RemindHandler(getattr(conn, "config", None) or {}, websocket_server=None)
        if kind == "alarm":
            ok, code, msg, data = _run_orchestration(
                lambda: handler.save_alarm(session_user_id, payload)
            )
        elif kind == "custom":
            ok, code, msg, data = _run_orchestration(
                lambda: handler.save_reminder(session_user_id, payload)
            )
        else:
            return ActionResponse(
                action=Action.RESPONSE,
                response="kind 须为 alarm（闹钟）或 custom（自定义提醒）",
            )
    except concurrent.futures.TimeoutError:
        logger.bind(tag=TAG).error("self.reminder.add 编排超时，未确认落库结果")
        return ActionResponse(
            action=Action.RESPONSE, response="添加超时，请稍后到提醒设置页确认"
        )
    except Exception as e:
        logger.bind(tag=TAG).error(f"self.reminder.add 编排失败: {e}")
        return ActionResponse(action=Action.RESPONSE, response="添加失败，请稍后再试")

    if not ok:
        # 校验失败（INVALID_PARAM/NOT_FOUND/NO_DEVICE/...）：不落库，错误文案直出
        return ActionResponse(action=Action.RESPONSE, response=msg or code or "添加失败")

    # 成功：新建条目摘要交 LLM 组织回复（含 id，供语音后续查询/删除扩展）
    return ActionResponse(
        action=Action.REQLLM,
        result=json.dumps(data, ensure_ascii=False),
    )
