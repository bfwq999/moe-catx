"""设备端MCP客户端支持模块"""

import json
import asyncio
import re
from concurrent.futures import Future
from datetime import datetime, timedelta, timezone
from core.utils.util import get_vision_url, sanitize_tool_name
from core.utils.auth import AuthToken
from .mcp_client import MCPClient  # 单一事实源（mcp_client.py；此处不再重复定义）
from config.logger import setup_logging
from typing import TYPE_CHECKING
from core.user.models import Device, Alarm
from core.user.database import get_session
from core.api.clock_task_store import update_clock_progress
from core.api.moecat_home_forward import push_to_bound_users

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
logger = setup_logging()

# 待绑定记录匹配窗口（秒）：REST 落库后设备上报/回填的有效期。
# 设备 self.alarm.add 先上行 notifications/alarm-changed 再回 result，
# 两者间隔极短；取 5 分钟足以覆盖，同时避免误匹配历史遗留的未绑定记录。
ALARM_BIND_WINDOW_SECONDS = 300


async def send_mcp_message(conn: "ConnectionHandler", payload: dict):
    """Helper to send MCP messages, encapsulating common logic."""
    if not conn.features.get("mcp"):
        logger.bind(tag=TAG).warning("客户端不支持MCP，无法发送MCP消息")
        return

    message = json.dumps({"type": "mcp", "payload": payload})

    try:
        await conn.websocket.send(message)
        logger.bind(tag=TAG).debug(f"成功发送MCP消息: {message}")
    except Exception as e:
        logger.bind(tag=TAG).error(f"发送MCP消息失败: {e}")


async def handle_mcp_message(
    conn: "ConnectionHandler", mcp_client: MCPClient, payload: dict
):
    """处理MCP消息,包括初始化、工具列表和工具调用响应等"""
    logger.bind(tag=TAG).debug(f"处理MCP消息: {str(payload)[:100]}")

    if not isinstance(payload, dict):
        logger.bind(tag=TAG).error("MCP消息缺少payload字段或格式错误")
        return

    # Handle result
    if "result" in payload:
        result = payload["result"]
        msg_id = int(payload.get("id", 0))

        # Check for tool call response first
        if msg_id in mcp_client.call_results:
            # 诊断埋点：回执到达升级为 info，带设备与连接标识，用于对照
            # 「发送工具调用」与「超时」日志，判定设备是否回执、回执到哪条连接。
            logger.bind(tag=TAG).info(
                f"[AI-SETTINGS-DIAG] 收到工具回执 device_id={getattr(conn, 'device_id', None)} "
                f"conn_id={id(conn)} call_id={msg_id} result={str(result)[:200]}"
            )
            await mcp_client.resolve_call_result(msg_id, result)
            return

        if msg_id == 1:  # mcpInitializeID
            logger.bind(tag=TAG).debug("收到MCP初始化响应")
            server_info = result.get("serverInfo")
            if isinstance(server_info, dict):
                name = server_info.get("name")
                version = server_info.get("version")
                logger.bind(tag=TAG).debug(
                    f"客户端MCP服务器信息: name={name}, version={version}"
                )

            await asyncio.sleep(1)
            logger.bind(tag=TAG).debug("初始化完成，开始请求MCP工具列表")
            await send_mcp_tools_list_request(conn)

            return

        elif msg_id == 2:  # mcpToolsListID
            logger.bind(tag=TAG).debug("收到MCP工具列表响应")
            if isinstance(result, dict) and "tools" in result:
                tools_data = result["tools"]
                if not isinstance(tools_data, list):
                    logger.bind(tag=TAG).error("工具列表格式错误")
                    return

                logger.bind(tag=TAG).info(
                    f"客户端设备支持的工具数量: {len(tools_data)}"
                )

                for i, tool in enumerate(tools_data):
                    if not isinstance(tool, dict):
                        continue

                    name = tool.get("name", "")
                    description = tool.get("description", "")
                    input_schema = {"type": "object", "properties": {}, "required": []}

                    if "inputSchema" in tool and isinstance(tool["inputSchema"], dict):
                        schema = tool["inputSchema"]
                        input_schema["type"] = schema.get("type", "object")
                        input_schema["properties"] = schema.get("properties", {})
                        input_schema["required"] = [
                            s for s in schema.get("required", []) if isinstance(s, str)
                        ]

                    new_tool = {
                        "name": name,
                        "description": description,
                        "inputSchema": input_schema,
                    }
                    await mcp_client.add_tool(new_tool)
                    logger.bind(tag=TAG).debug(f"客户端工具 #{i+1}: {name}")

                # 替换所有工具描述中的工具名称（与 hello 上报路径共用同一口径，REQ-13）
                async with mcp_client.lock:
                    mcp_client._apply_description_renames()

                next_cursor = result.get("nextCursor", "")
                if next_cursor:
                    logger.bind(tag=TAG).debug(f"有更多工具，nextCursor: {next_cursor}")
                    await send_mcp_tools_list_continue_request(conn, next_cursor)
                else:
                    await mcp_client.set_ready(True)
                    logger.bind(tag=TAG).debug("所有工具已获取，MCP客户端准备就绪")

                    # 刷新工具缓存，确保MCP工具被包含在函数列表中
                    if hasattr(conn, "func_handler") and conn.func_handler:
                        conn.func_handler.tool_manager.refresh_tools()
                        conn.func_handler.current_support_functions()

                    # 设备 MCP 就绪 → 服务端全量同步一次闹钟（moecat-remind AC-36，
                    # T22：服务端为配置真相，携带 server_now_epoch_ms + 用户全部闹钟，
                    # 复用既有 MCP 下发链；失败仅记带结果字段告警日志、不阻断就绪，
                    # AC-40 口径）。惰性导入防循环依赖（remind_handler 经本包导入
                    # call_mcp_tool）。
                    try:
                        from core.api.remind_handler import sync_user_alarms_on_ready
                        await sync_user_alarms_on_ready(conn)
                    except Exception as e:
                        logger.bind(tag=TAG).warning(
                            f"MCP 就绪闹钟全量同步异常（不阻断就绪）: {e}"
                        )

                    # 设备 MCP 就绪 → 服务端全量同步一次自定义提醒（moecat-remind
                    # 第 5 轮 AC-42：C-9 self.reminder.sync + skip_has_tool=True，
                    # ≤10 条（DEC-12b）；失败仅记告警日志、不阻断就绪，AC-40 口径）。
                    try:
                        from core.api.remind_handler import sync_user_reminders_on_ready
                        await sync_user_reminders_on_ready(conn)
                    except Exception as e:
                        logger.bind(tag=TAG).warning(
                            f"MCP 就绪自定义提醒全量同步异常（不阻断就绪）: {e}"
                        )

                    # 设备 MCP 就绪 → 服务端补发一次设备时区（20261114_device-timezone
                    # AC-32 · T54：服务端为配置真相，按 t_devices.timezone_offset（缺省 480）
                    # 下发 self.device.set_timezone 帧；失败仅记日志、不阻断就绪）。
                    # 惰性导入防循环依赖（timezone_handler 侧同款）。
                    try:
                        from core.api.timezone_handler import sync_device_timezone_on_ready
                        await sync_device_timezone_on_ready(conn)
                    except Exception as e:
                        logger.bind(tag=TAG).warning(
                            f"MCP 就绪时区补发异常（不阻断就绪）: {e}"
                        )
            return

    # Handle method calls (requests from the client)
    elif "method" in payload:
        method = payload["method"]
        logger.bind(tag=TAG).info(f"收到MCP客户端请求: {method}")

        # 设备端闹钟变更上报（语音添加/修改/删除后由设备主动发送）
        if method == "notifications/alarm-changed":
            await _handle_alarm_changed_notification(conn, payload)
            return

        # 设备端时钟主题下载进度上报（REQ-25b/L3）：下载过程中由 clock_ui 通过
        # 进度回调主动发送，服务端据此更新异步任务进度，供移动端轮询。
        if method == "notifications/clock-download-progress":
            await _handle_clock_progress_notification(conn, payload)
            return

        # 设备端睡眠模式状态上报（specs/sleep REQ-9/15）：
        # 设备进入/暂停/恢复/退出睡眠模式时上报，服务端汇聚供移动端呈现。
        if method == "notifications/sleep-state-changed":
            await _handle_sleep_state_changed_notification(conn, payload)
            return

    elif "error" in payload:
        error_data = payload["error"]
        error_msg = error_data.get("message", "未知错误")
        logger.bind(tag=TAG).error(f"收到MCP错误响应: {error_msg}")

        msg_id = int(payload.get("id", 0))
        if msg_id in mcp_client.call_results:
            await mcp_client.reject_call_result(
                msg_id, Exception(f"MCP错误: {error_msg}")
            )


def _match_unbound_alarm(session, device_id: str, alarm: dict):
    """在同设备下寻找"尚未绑定 device_alarm_id"的待绑定记录（REQ-13）。

    REST add 会先落库一条 `device_alarm_id IS NULL` 的记录，再下发设备；
    设备在回 result 前先上行 add 通知，此时若直接按 `(device_id, device_alarm_id)`
    新建记录，就会产生两条重复闹钟。故此处按"同设备 + 未绑定 + 字段全等 +
    近期创建"匹配并复用该记录，仅回填 `device_alarm_id`。
    """
    try:
        hour = int(alarm.get("hour", 0))
        minute = int(alarm.get("minute", 0))
        repeat = int(alarm.get("repeat", 0))
    except (TypeError, ValueError):
        return None
    enabled = bool(alarm.get("enabled", True))
    remark = alarm.get("label") or None

    cutoff = datetime.now(timezone.utc) - timedelta(seconds=ALARM_BIND_WINDOW_SECONDS)
    rows = (
        session.query(Alarm)
        .filter(
            Alarm.device_id == device_id,
            Alarm.device_alarm_id.is_(None),
            Alarm.hour == hour,
            Alarm.minute == minute,
            Alarm.repeat_mask == repeat,
            Alarm.enabled == enabled,
        )
        .order_by(Alarm.id.desc())
        .all()
    )
    for row in rows:
        if (row.remark or None) != remark:
            continue
        created = row.created_at
        if created is not None:
            if created.tzinfo is None:
                created = created.replace(tzinfo=timezone.utc)
            if created < cutoff:
                continue
        return row
    return None


async def _handle_alarm_changed_notification(conn: "ConnectionHandler", payload: dict):
    """处理设备端主动上报的闹钟变更（语音添加/修改/删除）。

    设备端发送：
        {"method": "notifications/alarm-changed",
         "params": {"operation": "add|update|delete",
                    "alarm": {"id", "hour", "minute", "repeat", "enabled", "label"}}}

    服务端以 (device_id, device_alarm_id) 唯一确定一条记录，做 upsert/delete，
    从而保证设备本地 0-9 的闹钟索引与服务端数据库保持同步。
    """
    params = payload.get("params") or {}
    operation = params.get("operation")
    alarm = params.get("alarm") or {}
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        logger.bind(tag=TAG).warning("收到闹钟变更通知但无法获取 device_id，跳过")
        return

    device_alarm_id = alarm.get("id")
    if device_alarm_id is None:
        logger.bind(tag=TAG).warning("收到闹钟变更通知但缺少 alarm.id，跳过")
        return

    try:
        with get_session() as session:
            device = session.query(Device).filter_by(device_id=device_id).first()
            if device is None:
                logger.bind(tag=TAG).warning(
                    f"收到闹钟变更通知但设备未绑定用户 device_id={device_id}，跳过"
                )
                return
            user_id = device.user_id

            if operation == "delete":
                session.query(Alarm).filter_by(
                    device_id=device_id, device_alarm_id=device_alarm_id
                ).delete()
                session.commit()
                logger.bind(tag=TAG).info(
                    f"设备上报删除闹钟 device_id={device_id} local_id={device_alarm_id}"
                )
                return

            # add / update：按 (device_id, device_alarm_id) upsert
            existing = (
                session.query(Alarm)
                .filter_by(device_id=device_id, device_alarm_id=device_alarm_id)
                .first()
            )
            if existing is None:
                # REQ-13：未绑定时先尝试复用 REST 已落库的待绑定记录，避免双写
                existing = _match_unbound_alarm(session, device_id, alarm)
            if existing is None:
                existing = Alarm(
                    user_id=user_id, device_id=device_id, device_alarm_id=device_alarm_id
                )
                session.add(existing)
            existing.user_id = user_id
            existing.device_id = device_id
            existing.device_alarm_id = device_alarm_id
            existing.hour = int(alarm.get("hour", 0))
            existing.minute = int(alarm.get("minute", 0))
            existing.repeat_mask = int(alarm.get("repeat", 0))
            existing.enabled = bool(alarm.get("enabled", True))
            existing.remark = alarm.get("label") or None
            session.commit()
            logger.bind(tag=TAG).info(
                f"设备上报同步闹钟 device_id={device_id} local_id={device_alarm_id} op={operation}"
            )
    except Exception as e:
        logger.bind(tag=TAG).error(f"处理闹钟变更通知失败: {e}")


async def _handle_sleep_state_changed_notification(conn: "ConnectionHandler", payload: dict):
    """处理设备端睡眠模式状态上报（specs/sleep REQ-9/15）。

    设备端发送：
        {"method": "notifications/sleep-state-changed",
         "params": {"state": "playing|paused|stopped",
                    "scene_id": "rain",
                    "reason": "start|wake|resume|button|voice|timeout|error"}}

    服务端更新连接内存态 conn.sleep_state，并联动音乐转码泵
    （paused → 停泵挂起；playing/resume → 续泵；stopped → 停泵收尾），
    供 /xiaozhi/sleep/status 与 /list 呈现。
    """
    params = payload.get("params") or {}
    state = params.get("state")
    scene_id = params.get("scene_id")
    reason = params.get("reason", "")
    if state not in ("playing", "paused", "stopped"):
        logger.bind(tag=TAG).warning(f"收到睡眠状态通知但 state 非法: {state}，跳过")
        return

    # 20261127_sync-sleep-pause（AC-2/3）：用户主动暂停期间，设备呈现层迟到的
    # playing/paused 上报不得覆盖服务端用户暂停态、不得联动泵续播。用户主动恢复
    # 时 _resume 已先把 sleep_state 置为 playing/resume，故此处不会误拦。
    previous = getattr(conn, "sleep_state", None) or {}
    if (previous.get("state") == "paused" and previous.get("reason") == "pause"
            and state in ("playing", "paused")):
        logger.bind(tag=TAG).info(
            f"用户主动暂停期间忽略设备自动状态上报: device={getattr(conn, 'device_id', None)} "
            f"state={state} reason={reason}"
        )
        return

    conn.sleep_state = {
        "scene_id": scene_id,
        "state": state,
        "reason": reason,
    }
    logger.bind(tag=TAG).info(
        f"设备 {getattr(conn, 'device_id', None)} 睡眠状态: {state} scene={scene_id} reason={reason}"
    )

    # 设备真实状态上行经既有 app WS seam 产 sleep 帧（AC-5）：通道本体
    # /xiaozhi/app/ws 零改动，载荷字段守 data-model.md §7.3。
    # 必须放在 pump 判定之前——无音乐泵时仍要把设备状态回填给移动端。
    device_id = getattr(conn, "device_id", None)
    if device_id:
        frame = {"deviceId": device_id, "playing": state == "playing"}
        if scene_id is not None:
            frame["noise"] = scene_id
        if state == "stopped":
            frame["remain"] = 0
        try:
            await push_to_bound_users(device_id, "sleep", frame)
        except Exception as e:
            logger.bind(tag=TAG).error(f"推送睡眠状态帧失败: {e}")

    pump = getattr(conn, "sleep_music_pump", None)
    if pump is None:
        return
    try:
        if state == "paused":
            pump.pause()
        elif state == "playing" and reason in ("resume", "start"):
            pump.resume()
        elif state == "stopped":
            await pump.stop()
            conn.sleep_music_pump = None
    except Exception as e:
        logger.bind(tag=TAG).error(f"联动睡眠音乐泵失败: {e}")


async def _handle_clock_progress_notification(conn: "ConnectionHandler", payload: dict):
    """处理设备端主动上报的时钟主题下载进度（REQ-25b/L3）。

    设备端通过 clock_ui 进度回调发送：
        {"method": "notifications/clock-download-progress",
         "params": {"task_id": "<server 下发的 task_id>",
                    "status": "downloading|success|failed",   # 设备终态口径（可缺省）
                    "progress": 0..100 或 -1(未知),
                    "received": <已下载字节>,
                    "total": <总字节, 0 表示未知>}}

    status=success/failed 为设备侧终态：下载校验成功（已覆盖重载）或失败（已保持
    当前主题），服务端据此落任务终态——MCP 工具调用受理成功 ≠ 下载成功，终态
    唯一事实源在设备。服务端按 task_id 更新内存任务状态（clock_task_store），
    供移动端轮询 /xiaozhi/clock/progress 驱动进度条。task_id 越权/不存在时安全跳过。
    """
    params = payload.get("params") or {}
    task_id = params.get("task_id")
    if not task_id:
        logger.bind(tag=TAG).warning("收到时钟进度通知但缺少 task_id，跳过")
        return

    progress = params.get("progress", -1)
    received = params.get("received", 0)
    total = params.get("total", 0)
    try:
        progress = int(progress)
        received = int(received)
        total = int(total)
    except (TypeError, ValueError):
        logger.bind(tag=TAG).warning(
            f"时钟进度通知参数非法 task_id={task_id}: {params}"
        )
        return

    # 设备终态口径校验：非法值按 downloading 处理（仅更新进度，不误落终态）。
    status = params.get("status", "downloading")
    if status not in ("downloading", "success", "failed"):
        logger.bind(tag=TAG).warning(
            f"时钟进度通知 status 非法 task_id={task_id}: {status}，按 downloading 处理"
        )
        status = "downloading"

    # 校验 task 归属：仅当 task 存在且 device_id 与上报设备一致才更新，
    # 防止任意设备篡改他人任务进度（与 handle_progress 的 user_id 校验互补）。
    device_id = getattr(conn, "device_id", None)
    ok = update_clock_progress(task_id, progress, received, total, device_id, status)
    if not ok:
        logger.bind(tag=TAG).warning(
            f"时钟进度通知未命中任务或 device 不匹配 task_id={task_id} "
            f"device_id={device_id}"
        )


async def send_mcp_initialize_message(conn: "ConnectionHandler"):
    """发送MCP初始化消息"""

    vision_url = get_vision_url(conn.config)

    # 密钥生成token
    auth = AuthToken(conn.config["server"]["auth_key"])
    token = auth.generate_token(conn.headers.get("device-id"))

    vision = {
        "url": vision_url,
        "token": token,
    }

    payload = {
        "jsonrpc": "2.0",
        "id": 1,  # mcpInitializeID
        "method": "initialize",
        "params": {
            "protocolVersion": "2024-11-05",
            "capabilities": {
                "roots": {"listChanged": True},
                "sampling": {},
                "vision": vision,
            },
            "clientInfo": {
                "name": "XiaozhiClient",
                "version": "1.0.0",
            },
        },
    }
    logger.bind(tag=TAG).debug("发送MCP初始化消息")
    await send_mcp_message(conn, payload)


async def send_mcp_tools_list_request(conn: "ConnectionHandler"):
    """发送MCP工具列表请求"""
    payload = {
        "jsonrpc": "2.0",
        "id": 2,  # mcpToolsListID
        "method": "tools/list",
    }
    logger.bind(tag=TAG).debug("发送MCP工具列表请求")
    await send_mcp_message(conn, payload)


async def send_mcp_tools_list_continue_request(conn: "ConnectionHandler", cursor: str):
    """发送带有cursor的MCP工具列表请求"""
    payload = {
        "jsonrpc": "2.0",
        "id": 2,  # mcpToolsListID (same ID for continuation)
        "method": "tools/list",
        "params": {"cursor": cursor},
    }
    logger.bind(tag=TAG).info(f"发送带cursor的MCP工具列表请求: {cursor}")
    await send_mcp_message(conn, payload)


async def call_mcp_tool(
    conn: "ConnectionHandler",
    mcp_client: MCPClient,
    tool_name: str,
    args: str = "{}",
    timeout: int = 30,
    skip_has_tool: bool = False,
):
    """
    调用指定的工具，并等待响应

    Args:
        skip_has_tool: 跳过 has_tool 检查。用于调用设备端 user_only 工具
            （如 self.assets.update_and_reload），这类工具设备默认不在
            tools/list 中上报，但 tools/call 仍可执行。
    """
    if not await mcp_client.is_ready():
        raise RuntimeError("MCP客户端尚未准备就绪")

    if not skip_has_tool and not mcp_client.has_tool(tool_name):
        raise ValueError(f"工具 {tool_name} 不存在")

    tool_call_id = await mcp_client.get_next_id()
    result_future = asyncio.Future()
    await mcp_client.register_call_result_future(tool_call_id, result_future)

    # 处理参数
    try:
        if isinstance(args, str):
            # 确保字符串是有效的JSON
            if not args.strip():
                arguments = {}
            else:
                try:
                    # 尝试直接解析
                    arguments = json.loads(args)
                except json.JSONDecodeError:
                    # 如果解析失败，尝试合并多个JSON对象
                    try:
                        # 使用正则表达式匹配所有JSON对象
                        json_objects = re.findall(r"\{[^{}]*\}", args)
                        if len(json_objects) > 1:
                            # 合并所有JSON对象
                            merged_dict = {}
                            for json_str in json_objects:
                                try:
                                    obj = json.loads(json_str)
                                    if isinstance(obj, dict):
                                        merged_dict.update(obj)
                                except json.JSONDecodeError:
                                    continue
                            if merged_dict:
                                arguments = merged_dict
                            else:
                                raise ValueError(f"无法解析任何有效的JSON对象: {args}")
                        else:
                            raise ValueError(f"参数JSON解析失败: {args}")
                    except Exception as e:
                        logger.bind(tag=TAG).error(
                            f"参数JSON解析失败: {str(e)}, 原始参数: {args}"
                        )
                        raise ValueError(f"参数JSON解析失败: {str(e)}")
        elif isinstance(args, dict):
            arguments = args
        else:
            raise ValueError(f"参数类型错误，期望字符串或字典，实际类型: {type(args)}")

        # 确保参数是字典类型
        if not isinstance(arguments, dict):
            raise ValueError(f"参数必须是字典类型，实际类型: {type(arguments)}")

    except Exception as e:
        if not isinstance(e, ValueError):
            raise ValueError(f"参数处理失败: {str(e)}")
        raise e

    actual_name = mcp_client.name_mapping.get(tool_name, tool_name)
    payload = {
        "jsonrpc": "2.0",
        "id": tool_call_id,
        "method": "tools/call",
        "params": {"name": actual_name, "arguments": arguments},
    }

    # 诊断埋点：带设备/连接/调用 ID，与「收到工具回执」「超时」日志三方对照。
    logger.bind(tag=TAG).info(
        f"[AI-SETTINGS-DIAG] 发出工具调用 device_id={getattr(conn, 'device_id', None)} "
        f"conn_id={id(conn)} call_id={tool_call_id} tool={actual_name} args={args}"
    )
    await send_mcp_message(conn, payload)

    try:
        # Wait for response or timeout
        raw_result = await asyncio.wait_for(result_future, timeout=timeout)
        logger.bind(tag=TAG).info(
            f"客户端mcp工具调用 {actual_name} 成功，原始结果: {raw_result}"
        )

        if isinstance(raw_result, dict):
            if raw_result.get("isError") is True:
                error_msg = raw_result.get(
                    "error", "工具调用返回错误，但未提供具体错误信息"
                )
                raise RuntimeError(f"工具调用错误: {error_msg}")

            content = raw_result.get("content")
            if isinstance(content, list) and len(content) > 0:
                if isinstance(content[0], dict) and "text" in content[0]:
                    # 直接返回文本内容，不进行JSON解析
                    return content[0]["text"]
        # 如果结果不是预期的格式，将其转换为字符串
        return str(raw_result)
    except asyncio.TimeoutError:
        # 诊断埋点：超时带设备/连接/调用 ID 与工具名，与发送/回执日志闭环。
        logger.bind(tag=TAG).warning(
            f"[AI-SETTINGS-DIAG] 工具调用超时 device_id={getattr(conn, 'device_id', None)} "
            f"conn_id={id(conn)} call_id={tool_call_id} tool={actual_name}"
        )
        await mcp_client.cleanup_call_result(tool_call_id)
        # 超时未回执 ⇒ 连接大概率半开（设备重启/断链但服务端 TCP 仍 open），
        # 标记为可疑，使后续 select_device_connection 直接跳过、快速失败而非
        # 每次再等 30s（2026-11-14 加固）。
        await mcp_client.mark_suspect()
        raise TimeoutError("工具调用请求超时")
    except Exception as e:
        await mcp_client.cleanup_call_result(tool_call_id)
        raise e
