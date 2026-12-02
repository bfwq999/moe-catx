# -*- coding: utf-8 -*-
"""提醒设置语义端点（moecat-remind · API-0~API-6）。

六个 /xiaozhi/app/remind/* 端点对移动端返回统一响应体 {ok,code,message,data}，
读写单表 t_reminders（kind 区分 alarm / custom / pomodoro，DM-1）。闹钟与自定义
提醒落库成功后经既有 call_mcp_tool 尝试下发默认设备（离线 / 未注册工具仅记日志，
不返错、不改成功响应；闹钟侧失败升级为带结果字段告警日志 AC-40，T22）；
番茄钟不下发设备。另承载设备 MCP 就绪后的闹钟全量同步编排（self.alarm.sync，
AC-36，T22：sync_user_alarms_on_ready 由 mcp_handler 就绪钩子调用）。

契约要点（server-api.md 逐条照抄，不自造）：
- 错误码只用 UNAUTHORIZED / INVALID_PARAM / NOT_FOUND / NO_DEVICE /
  NO_DEFAULT_DEVICE / SERVER_ERROR；仅 UNAUTHORIZED 为 HTTP 401，其余 HTTP 200。
- 失败响应体不含 data；所有查询/更新带 user_id 条件（AC-29/AC-34）。
- 对外键↔列名映射单点：repeat↔repeat_mask、label↔remark、days↔days_mask、
  intervalMinutes↔interval_minutes、startTime/endTime↔start_time/end_time、
  focusMinutes/restMinutes/rounds↔同名列、content↔content。
- 落库编排方法 save_alarm / save_reminder / delete_alarm / delete_reminder 为
  HTTP 端点与 MCP 工具 self.reminder.add 的同源入口（语音入口=UI 入口）。
"""
import asyncio
import json
import re

from config.logger import setup_logging
from core.api.alarm_handler import log_alarm_downlink_failure, server_now_epoch_ms
from core.api.base_handler import BaseHandler
from core.user.database import get_session
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.user.models import Device, Reminder
from core.providers.tools.device_mcp import call_mcp_tool

TAG = __name__

# 模块级日志（设备 MCP 就绪钩子 sync_user_alarms_on_ready 的兜底分支使用；
# HTTP/MCP 编排路径经 RemindHandler 实例的 self.logger）
_MODULE_LOGGER = setup_logging()

# kind 枚举（DM-1.F-3）
KIND_ALARM = "alarm"
KIND_CUSTOM = "custom"
KIND_POMODORO = "pomodoro"

# 铃声枚举（DM-6.sound）
ALARM_SOUNDS = ("meow", "bird")
# 番茄钟档位（DM-6）：专注 15/25/45、休息 5/10；轮次本期固定 4
FOCUS_MINUTES_CHOICES = (15, 25, 45)
REST_MINUTES_CHOICES = (5, 10)
POMODORO_ROUNDS = 4
# 无 pomodoro 行时 list 返回的默认配置（不落库）
DEFAULT_POMODORO = {"focusMinutes": 25, "restMinutes": 5, "rounds": POMODORO_ROUNDS}
POMODORO_ACTIONS = ("start", "pause", "reset", "config")

# 设备本地闹钟槽位上限（DM-1.F-5 / DM-7：设备 littlefs 副本 ≤10 条，槽位 0-9）
ALARM_SLOT_COUNT = 10

# 设备端 MCP 工具原始名（server-api.md C-8/C-9/C-10，第 5 轮 API-CHA-05）：
# - 三族工具均为设备端 user_only 工具（不在 tools/list 上报），服务端下发一律
#   skip_has_tool=True；第 5 轮 DEC-12 收口：不再对「设备未注册工具」静默降级——
#   失败仅记带结果字段告警日志（AC-40，复用 alarm_handler.log_alarm_downlink_failure
#   单点），不阻断 REST 成功（IT-5 断言①⑤⑥）；
# - 工具名字符串与设计契约严格一致：闹钟 C-8（self.alarm.*，既有）、
#   自定义提醒 C-9（self.reminder.*，add/update/delete/sync）、番茄钟 C-10
#   （self.pomodoro.*，config/start/stop）。
MCP_ALARM_ADD = "self.alarm.add"
MCP_ALARM_UPDATE = "self.alarm.update"
MCP_ALARM_DELETE = "self.alarm.delete"
MCP_ALARM_SYNC = "self.alarm.sync"  # 设备 MCP 就绪后的全量同步（AC-36）
MCP_REMINDER_ADD = "self.reminder.add"
MCP_REMINDER_UPDATE = "self.reminder.update"
MCP_REMINDER_DELETE = "self.reminder.delete"
MCP_REMINDER_SYNC = "self.reminder.sync"  # 设备 MCP 就绪后的全量同步（AC-42）
MCP_POMODORO_CONFIG = "self.pomodoro.config"
MCP_POMODORO_START = "self.pomodoro.start"
MCP_POMODORO_STOP = "self.pomodoro.stop"

# 自定义提醒生效时间段 HH:MM（固定宽度，start<end 可直接字符串比较）
_HHMM_RE = re.compile(r"^([01]\d|2[0-3]):([0-5]\d)$")


def alarm_row_to_alarm(row) -> dict:
    """单表 kind='alarm' 行 → 对外 Alarm 对象（映射单点）。

    Alarm = {id, hour, minute, repeat, sound, label, enabled}（API-1）。
    """
    return {
        "id": row.id,
        "hour": row.hour,
        "minute": row.minute,
        "repeat": row.repeat_mask,
        "sound": row.sound,
        "label": row.remark,
        "enabled": bool(row.enabled),
    }


def reminder_row_to_reminder(row) -> dict:
    """单表 kind='custom' 行 → 对外 Reminder 对象（映射单点）。

    Reminder = {id, title, content, intervalMinutes, startTime, endTime, days, enabled}。
    """
    return {
        "id": row.id,
        "title": row.title,
        "content": row.content,
        "intervalMinutes": row.interval_minutes,
        "startTime": row.start_time,
        "endTime": row.end_time,
        "days": row.days_mask,
        "enabled": bool(row.enabled),
    }


def pomodoro_row_to_pomodoro(row) -> dict:
    """单表 kind='pomodoro' 行 → 对外 Pomodoro 对象（映射单点）。"""
    return {
        "focusMinutes": row.focus_minutes,
        "restMinutes": row.rest_minutes,
        "rounds": row.rounds if row.rounds is not None else POMODORO_ROUNDS,
    }


def parse_device_slot(payload):
    """从设备 MCP 工具返回文本解析设备本地槽位 id（0-9）；解析失败返回 None。

    第 2 轮冻结契约 C-8：add/update 成功回包携带 ``{"slot": <0-9>}``；
    兼容既有已交付工具回包形态 ``{"id":2,"message":"闹钟已添加",...}``（回放
    文本与旧固件口径），slot 键优先。
    """
    if not payload:
        return None
    try:
        data = json.loads(payload)
    except Exception:
        return None
    if not isinstance(data, dict):
        return None
    value = data.get("slot")
    if value is None:
        value = data.get("id")
    if isinstance(value, bool) or value is None:
        return None
    try:
        return int(value)
    except (TypeError, ValueError):
        return None


def parse_alarm_payload(payload: dict, *, require_core: bool):
    """校验闹钟入参（API-2 / C-7 同一口径），返回 (fields, err_code, err_msg)。

    - hour 0-23、minute 0-59、repeat 0-127（缺省 0）、sound∈{meow,bird}（缺省 meow）、
      label 长度 ≤128、enabled 缺省 true；
    - require_core=True（新增）时 hour/minute 必填；编辑（带 id）时只校验传入字段。
    """
    fields = {}
    if require_core or "hour" in payload:
        ok, hour = _parse_int(payload.get("hour"))
        if not ok or not (0 <= hour <= 23):
            return None, "INVALID_PARAM", "hour 须为 0-23 的整数"
        fields["hour"] = hour
    if require_core or "minute" in payload:
        ok, minute = _parse_int(payload.get("minute"))
        if not ok or not (0 <= minute <= 59):
            return None, "INVALID_PARAM", "minute 须为 0-59 的整数"
        fields["minute"] = minute
    if "repeat" in payload:
        ok, repeat = _parse_int(payload.get("repeat"))
        if not ok or not (0 <= repeat <= 127):
            return None, "INVALID_PARAM", "repeat 须为 0-127 的整数"
        fields["repeat"] = repeat
    if "sound" in payload:
        sound = payload.get("sound")
        if sound is None:
            sound = "meow"
        if sound not in ALARM_SOUNDS:
            return None, "INVALID_PARAM", "sound 仅支持 meow / bird"
        fields["sound"] = sound
    if "label" in payload:
        label = payload.get("label")
        if label is not None and not isinstance(label, str):
            return None, "INVALID_PARAM", "label 须为字符串"
        if label is not None and len(label) > 128:
            return None, "INVALID_PARAM", "label 长度不能超过 128"
        fields["label"] = label
    if "enabled" in payload and payload.get("enabled") is not None:
        fields["enabled"] = bool(payload.get("enabled"))
    return fields, None, None


def parse_reminder_payload(payload: dict, *, require_core: bool):
    """校验自定义提醒入参（API-4 / C-7 同一口径），返回 (fields, err_code, err_msg)。

    - title 1-64、content 1-256、intervalMinutes 1-1440、startTime/endTime 为
      HH:MM 且 startTime<endTime、days 0-127（0=每天，与闹钟 repeat=0 单次语义不同）、
      enabled 缺省 true；
    - require_core=True（新增）时核心字段必填；编辑（带 id）时只校验传入字段。
    """
    fields = {}
    if require_core or "title" in payload:
        title = payload.get("title")
        if not isinstance(title, str) or not (1 <= len(title.strip()) <= 64):
            return None, "INVALID_PARAM", "title 须为 1-64 字符的字符串"
        fields["title"] = title
    if require_core or "content" in payload:
        content = payload.get("content")
        if not isinstance(content, str) or not (1 <= len(content.strip()) <= 256):
            return None, "INVALID_PARAM", "content 须为 1-256 字符的字符串"
        fields["content"] = content
    if require_core or "intervalMinutes" in payload:
        ok, minutes = _parse_int(payload.get("intervalMinutes"))
        if not ok or not (1 <= minutes <= 1440):
            return None, "INVALID_PARAM", "intervalMinutes 须为 1-1440 的整数"
        fields["intervalMinutes"] = minutes
    if require_core or "startTime" in payload:
        start = payload.get("startTime")
        if not isinstance(start, str) or not _HHMM_RE.match(start):
            return None, "INVALID_PARAM", "startTime 须为 HH:MM 格式"
        fields["startTime"] = start
    if require_core or "endTime" in payload:
        end = payload.get("endTime")
        if not isinstance(end, str) or not _HHMM_RE.match(end):
            return None, "INVALID_PARAM", "endTime 须为 HH:MM 格式"
        fields["endTime"] = end
    if "startTime" in fields and "endTime" in fields and fields["startTime"] >= fields["endTime"]:
        return None, "INVALID_PARAM", "startTime 必须早于 endTime"
    if require_core or "days" in payload:
        ok, days = _parse_int(payload.get("days"))
        if not ok or not (0 <= days <= 127):
            return None, "INVALID_PARAM", "days 须为 0-127 的整数"
        fields["days"] = days
    if "enabled" in payload and payload.get("enabled") is not None:
        fields["enabled"] = bool(payload.get("enabled"))
    return fields, None, None


def _parse_int(value):
    """宽松取整：bool 拒绝、整数字符串/浮点整值接受；非法返回 (False, None)。"""
    if isinstance(value, bool) or value is None:
        return False, None
    try:
        return True, int(value)
    except (TypeError, ValueError):
        return False, None


def assign_alarm_slots(rows):
    """为全量同步分配设备本地槽位（AC-36，C-8 sync 入参 alarms[].slot，T22）。

    已绑定 device_slot 的行保留原槽位；未绑定行按 id 序填充剩余空闲槽位
    （0-9，DM-1.F-5 / DM-7 设备副本上限）；空闲槽位耗尽仍无法分配的行不参与
    本次同步（该行也无法在设备落盘）。返回 {row_id: slot}（仅可同步行）。
    """
    used = {r.device_slot for r in rows if r.device_slot is not None}
    assignment = {}
    for r in sorted(rows, key=lambda x: x.id):
        if r.device_slot is not None:
            assignment[r.id] = r.device_slot
    for r in sorted(rows, key=lambda x: x.id):
        if r.id in assignment:
            continue
        slot = next((s for s in range(ALARM_SLOT_COUNT) if s not in used), None)
        if slot is None:
            break
        assignment[r.id] = slot
        used.add(slot)
    return assignment


def build_alarm_sync_args(rows, assignment) -> dict:
    """按 C-8 构造 self.alarm.sync 入参：server_now_epoch_ms + 全部闹钟（AC-36）。

    条目形状 {slot, hour, minute, repeat, enabled, label}，按 id 序稳定输出。
    """
    alarms = [
        {
            "slot": assignment[r.id],
            "hour": r.hour,
            "minute": r.minute,
            "repeat": r.repeat_mask or 0,
            "enabled": bool(r.enabled),
            "label": r.remark or "",
        }
        for r in sorted(rows, key=lambda x: x.id)
        if r.id in assignment
    ]
    return {"server_now_epoch_ms": server_now_epoch_ms(), "alarms": alarms}


def build_reminder_sync_args(rows, assignment) -> dict:
    """按 C-9 构造 self.reminder.sync 入参：server_now_epoch_ms + 全部自定义提醒（AC-42）。

    条目形状 {slot, title, content, interval_minutes, start_time, end_time, days,
    enabled}，按 id 序稳定输出（仅 assignment 内可同步行）。
    """
    reminders = [
        {
            "slot": assignment[r.id],
            "title": r.title or "",
            "content": r.content or "",
            "interval_minutes": r.interval_minutes,
            "start_time": r.start_time,
            "end_time": r.end_time,
            "days": r.days_mask or 0,
            "enabled": bool(r.enabled),
        }
        for r in sorted(rows, key=lambda x: x.id)
        if r.id in assignment
    ]
    return {"server_now_epoch_ms": server_now_epoch_ms(), "reminders": reminders}


async def sync_user_alarms_on_ready(conn) -> bool:
    """设备 MCP 就绪钩子（AC-36 · T22）：服务端为配置真相，就绪后全量同步一次闹钟。

    经 conn.device_id 解析归属用户（与设备上行通知/语音 MCP 同源口径），随后走
    RemindHandler.sync_alarms_to_device 复用既有下发链（self.alarm.sync +
    skip_has_tool=True）。任何失败仅记日志、不阻断设备 MCP 就绪流程；
    由 core/providers/tools/device_mcp/mcp_handler.py 工具列表获取完成后调用
    （惰性导入方，防循环依赖）。
    """
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        return False
    try:
        session = get_session()
        try:
            device = session.query(Device).filter_by(device_id=device_id).first()
        finally:
            session.close()
        if device is None:
            _MODULE_LOGGER.bind(tag=TAG).info(
                f"设备 MCP 就绪但未绑定用户，跳过闹钟全量同步 device={device_id}"
            )
            return False
        handler = RemindHandler(
            getattr(conn, "config", None) or {}, websocket_server=None
        )
        return await handler.sync_alarms_to_device(device.user_id, target_conn=conn)
    except Exception as e:
        # 就绪钩子兜底：同步异常不阻断设备 MCP 就绪流程
        log_alarm_downlink_failure(
            _MODULE_LOGGER, TAG, MCP_ALARM_SYNC, device_id,
            f"就绪全量同步编排异常: {e}",
        )
        return False


async def sync_user_reminders_on_ready(conn) -> bool:
    """设备 MCP 就绪钩子（AC-42 · 第 5 轮）：就绪后全量同步一次自定义提醒。

    与 sync_user_alarms_on_ready 同机制（C-9：服务端为配置真相，self.reminder.sync +
    skip_has_tool=True）；任何失败仅记告警日志、不阻断设备 MCP 就绪流程；由
    core/providers/tools/device_mcp/mcp_handler.py 工具列表获取完成后调用（惰性导入，
    防循环依赖）。
    """
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        return False
    try:
        session = get_session()
        try:
            device = session.query(Device).filter_by(device_id=device_id).first()
        finally:
            session.close()
        if device is None:
            _MODULE_LOGGER.bind(tag=TAG).info(
                f"设备 MCP 就绪但未绑定用户，跳过自定义提醒全量同步 device={device_id}"
            )
            return False
        handler = RemindHandler(
            getattr(conn, "config", None) or {}, websocket_server=None
        )
        return await handler.sync_reminders_to_device(device.user_id, target_conn=conn)
    except Exception as e:
        # 就绪钩子兜底：同步异常不阻断设备 MCP 就绪流程（AC-40 口径）
        log_alarm_downlink_failure(
            _MODULE_LOGGER, TAG, MCP_REMINDER_SYNC, device_id,
            f"就绪全量同步编排异常: {e}",
        )
        return False


class RemindHandler(BaseHandler):
    """提醒设置语义端点：六端点 + 单表落库编排 + 设备下发（闹钟侧失败告警 AC-40 /
    自定义提醒侧静默降级）+ 设备 MCP 就绪全量同步（AC-36，T22）。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        # 保留 websocket_server 引用，用于解析默认设备在线连接（下发链）
        self.ws_server = websocket_server
        self.device_service = DeviceService()

    # ------------------------------------------------------------------
    # 统一响应体（API-0）：成功 {ok,code,message,data}；失败不含 data；
    # 仅 UNAUTHORIZED 为 HTTP 401，其余 HTTP 200。
    # ------------------------------------------------------------------

    def _ok(self, data=None, message="OK"):
        body = {"ok": True, "code": "OK", "message": message, "data": data or {}}
        return self._json(body)

    def _fail(self, code, message):
        status = 401 if code == "UNAUTHORIZED" else 200
        return self._json({"ok": False, "code": code, "message": message}, status=status)

    # ------------------------------------------------------------------
    # 用户 / 请求体 / 设备解析
    # ------------------------------------------------------------------

    def _user_id(self, request):
        """优先取统一鉴权中间件注入的 user_id，单测/直调时回退 JWT 解析。"""
        try:
            uid = request.get("user_id")
        except (AttributeError, TypeError):
            uid = None
        if uid:
            try:
                return int(uid)
            except (TypeError, ValueError):
                return None
        auth = (
            request.headers.get("Authorization", "")
            if hasattr(request, "headers") else ""
        )
        token = auth[7:].strip() if auth.startswith("Bearer ") else auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    @staticmethod
    async def _body(request) -> dict:
        """解析 JSON 请求体；非法/空体按空对象处理（缺参路径统一报 INVALID_PARAM）。"""
        try:
            data = await request.json()
        except Exception:
            return {}
        return data if isinstance(data, dict) else {}

    async def _default_device(self, user_id: int):
        """解析当前用户默认设备（复用 DeviceService.list_devices，生产同构）。

        返回 (device_id, device_name, code, msg)；code 非 None 即失败
        （NO_DEVICE / NO_DEFAULT_DEVICE，沿用既有 AlarmHandler 口径文案）。
        """
        loop = asyncio.get_event_loop()
        devices_result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, set()
        )
        user_devices = (
            devices_result.get("devices") or []
            if devices_result.get("success")
            else []
        )
        if len(user_devices) == 0:
            return None, None, "NO_DEVICE", "您还没有绑定任何设备，请先添加设备"
        default_device = next((d for d in user_devices if d.get("is_default")), None)
        if default_device is None:
            return None, None, "NO_DEFAULT_DEVICE", "您尚未设置默认设备，请先设置默认设备"
        return default_device.get("device_id"), (
            default_device.get("device_name") or default_device.get("device_id")
        ), None, None

    async def _find_connection(self, device_id: str):
        """在已连接设备中找默认设备连接（异步安全取连接列表）；未在线返回 None。"""
        if self.ws_server is None:
            return None
        connections = []
        async_lock = getattr(self.ws_server, "_connections_lock", None)
        if async_lock is not None:
            try:
                async with async_lock:
                    connections = list(self.ws_server._connections)
            except Exception:
                connections = list(getattr(self.ws_server, "_connections", []))
        else:
            connections = list(getattr(self.ws_server, "_connections", []))
        for conn in connections:
            if getattr(conn, "device_id", None) == device_id:
                return conn
        return None

    async def _resolve_downlink_conn(self, user_id: int):
        """解析当前用户默认设备的在线连接。

        返回 (conn, device_id)：无设备/离线时 conn 为 None（device_id 尽力返回，
        供 AC-40 告警日志带设备 id）；仅记日志、不抛错。
        """
        default_id, _name, code, msg = await self._default_device(user_id)
        if default_id is None:
            self.logger.bind(tag=TAG).warning(f"无法同步设备: code={code} ({msg})")
            return None, None
        conn = await self._find_connection(default_id)
        if conn is None:
            self.logger.bind(tag=TAG).warning(
                f"默认设备 {default_id} 不在线，跳过下发"
            )
            return None, default_id
        return conn, default_id

    async def _try_sync(self, tool_name: str, args: dict, user_id: int = None,
                        target_conn=None, skip_has_tool: bool = True,
                        alert_on_failure: bool = False):
        """落库成功后尝试经既有 MCP 下发链同步；任何失败仅记日志、不返错、不改成功响应。

        target_conn 未传时按 user_id 解析默认设备在线连接（HTTP 端点路径）；
        MCP 工具路径直接传入对话绑定的设备连接。返回 (synced, payload)：
        payload 为设备返回的原始回包文本（用于解析设备本地槽位 id）。

        第 5 轮（DEC-12 收口）：三族工具（self.alarm.* / self.reminder.* /
        self.pomodoro.*）下发一律 skip_has_tool=True；失败记「带结果字段
        （工具名/设备 id/错误摘要）」告警日志（AC-40，alert_on_failure=True），
        不阻断 REST 成功——不再对「设备未注册工具」静默降级（IT-5 断言①⑤⑥）。
        alert_on_failure=False 分支仅为兜底保留（当前全部调用点传 True）。
        """
        device_hint = getattr(target_conn, "device_id", None)
        try:
            conn = target_conn
            if conn is None:
                conn, device_hint = await self._resolve_downlink_conn(user_id)
                if conn is None:
                    if alert_on_failure:
                        log_alarm_downlink_failure(
                            self.logger, TAG, tool_name, device_hint,
                            "设备离线或无在线连接",
                        )
                    return False, None
            device_id = getattr(conn, "device_id", None) or device_hint
            mcp_client = getattr(conn, "mcp_client", None)
            if mcp_client is None:
                if alert_on_failure:
                    log_alarm_downlink_failure(
                        self.logger, TAG, tool_name, device_id, "设备未启用 MCP",
                    )
                else:
                    self.logger.bind(tag=TAG).warning(
                        f"已落库但设备未启用 MCP，跳过下发 {tool_name}"
                    )
                return False, None
            if not await mcp_client.is_ready():
                if alert_on_failure:
                    log_alarm_downlink_failure(
                        self.logger, TAG, tool_name, device_id, "设备 MCP 尚未就绪",
                    )
                else:
                    self.logger.bind(tag=TAG).warning(
                        f"已落库但设备 MCP 尚未就绪，跳过下发 {tool_name}"
                    )
                return False, None
            payload = await call_mcp_tool(
                conn, mcp_client, tool_name, args, skip_has_tool=skip_has_tool
            )
            return True, payload
        except Exception as e:
            if alert_on_failure:
                # AC-40：闹钟侧下发失败记带结果字段（工具名/设备 id/错误摘要）告警日志
                log_alarm_downlink_failure(
                    self.logger, TAG, tool_name, device_hint, str(e),
                )
            else:
                # 设备离线 / 工具未注册 / 调用超时等一律静默降级（DEC-8 / CHK-16）
                self.logger.bind(tag=TAG).warning(
                    f"下发 {tool_name} 失败（静默降级）: {e}"
                )
            return False, None

    # ------------------------------------------------------------------
    # 落库编排（HTTP 端点与 MCP 工具同源，不另写一份）
    # ------------------------------------------------------------------

    async def save_alarm(self, user_id: int, payload: dict, target_conn=None):
        """新增或编辑一条闹钟（kind='alarm'）；返回 (ok, code, message, data)。

        data = {"alarm": Alarm}；落库成功后经既有下发链尝试同步（静默降级）。
        """
        alarm_id = payload.get("id")
        if alarm_id is not None:
            ok, alarm_id = _parse_int(alarm_id)
            if not ok:
                return False, "INVALID_PARAM", "id 须为整数", None

        loop = asyncio.get_event_loop()
        if alarm_id is None:
            # 新增：hour/minute 必填；无默认设备直接失败（API-2 错误语义）
            fields, code, msg = parse_alarm_payload(payload, require_core=True)
            if code is not None:
                return False, code, msg, None
            default_id, _name, code, msg = await self._default_device(user_id)
            if default_id is None:
                return False, code, msg, None
            row = Reminder(
                kind=KIND_ALARM,
                user_id=user_id,
                device_id=default_id,
                device_slot=None,
                hour=fields["hour"],
                minute=fields["minute"],
                repeat_mask=fields.get("repeat", 0),
                sound=fields.get("sound", "meow"),
                remark=fields.get("label"),
                enabled=fields.get("enabled", True),
            )
            try:
                new_id = await loop.run_in_executor(None, self._db_insert, row)
            except Exception as e:
                self.logger.bind(tag=TAG).error(f"保存闹钟落库失败: {e}")
                return False, "SERVER_ERROR", "服务器内部错误", None

            # 下发（与既有 AlarmHandler 口径一致：self.alarm.add + skip_has_tool=True；
            # 失败记带结果字段告警日志，AC-40）。
            # C-8：add 携带 server_now_epoch_ms 供设备墙钟校正（CHK-20）
            _synced, device_payload = await self._try_sync(
                MCP_ALARM_ADD,
                {
                    "hour": fields["hour"],
                    "minute": fields["minute"],
                    "repeat": fields.get("repeat", 0),
                    "label": fields.get("label") or "",
                    "enabled": fields.get("enabled", True),
                    "server_now_epoch_ms": server_now_epoch_ms(),
                },
                user_id=user_id, target_conn=target_conn, skip_has_tool=True,
                alert_on_failure=True,
            )
            # REQ-13 衔接：设备回包携带本地槽位 id 时回填 device_slot（合并去重）
            final_id = new_id
            local_slot = parse_device_slot(device_payload)
            if local_slot is not None:
                final_id = await loop.run_in_executor(
                    None, self._bind_device_slot, new_id, default_id, local_slot
                )
            row = await loop.run_in_executor(
                None, self._db_get, user_id, KIND_ALARM, final_id
            )
            return True, None, "闹钟已保存", {"alarm": alarm_row_to_alarm(row)}

        # 编辑：该行必须属于当前用户（NOT_FOUND），只更新传入字段
        fields, code, msg = parse_alarm_payload(payload, require_core=False)
        if code is not None:
            return False, code, msg, None
        row = await loop.run_in_executor(None, self._db_get, user_id, KIND_ALARM, alarm_id)
        if row is None:
            return False, "NOT_FOUND", "未找到该闹钟", None
        if "hour" in fields:
            row.hour = fields["hour"]
        if "minute" in fields:
            row.minute = fields["minute"]
        if "repeat" in fields:
            row.repeat_mask = fields["repeat"]
        if "sound" in fields:
            row.sound = fields["sound"]
        if "label" in fields:
            row.remark = fields["label"]
        if "enabled" in fields:
            row.enabled = fields["enabled"]
        try:
            row = await loop.run_in_executor(None, self._db_commit, row)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新闹钟落库失败: {e}")
            return False, "SERVER_ERROR", "服务器内部错误", None
        # REQ-14 衔接：下发 update 须用设备本地索引 device_slot，未绑定则跳过
        if row.device_slot is not None:
            # C-8：update 以设备本地槽位键 slot 标识目标条目，并携带
            # server_now_epoch_ms 供设备墙钟校正（CHK-20）；失败记告警日志（AC-40）
            await self._try_sync(
                MCP_ALARM_UPDATE,
                {
                    "slot": row.device_slot,
                    "hour": row.hour,
                    "minute": row.minute,
                    "repeat": row.repeat_mask,
                    "enabled": bool(row.enabled),
                    "label": row.remark or "",
                    "server_now_epoch_ms": server_now_epoch_ms(),
                },
                user_id=user_id, target_conn=target_conn, skip_has_tool=True,
                alert_on_failure=True,
            )
        else:
            self.logger.bind(tag=TAG).warning(
                f"闹钟 id={row.id} 尚未绑定设备本地 id，跳过 update 下发"
            )
        return True, None, "闹钟已保存", {"alarm": alarm_row_to_alarm(row)}

    async def delete_alarm(self, user_id: int, alarm_id, target_conn=None):
        """删除一条闹钟（硬删）；返回 (ok, code, message, data)，data = {"id": int}。"""
        ok, alarm_id = _parse_int(alarm_id)
        if not ok:
            return False, "INVALID_PARAM", "id 须为整数", None
        loop = asyncio.get_event_loop()
        row = await loop.run_in_executor(None, self._db_get, user_id, KIND_ALARM, alarm_id)
        if row is None:
            return False, "NOT_FOUND", "未找到该闹钟", None
        device_slot = row.device_slot
        try:
            await loop.run_in_executor(None, self._db_delete_row, row)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"删除闹钟落库失败: {e}")
            return False, "SERVER_ERROR", "服务器内部错误", None
        # 删除后同样尝试下发删除（失败记告警日志 AC-40、不阻断；REQ-14：未绑定本地槽位则跳过）
        if device_slot is not None:
            # C-8：delete 以设备本地槽位键 slot 标识目标条目（REQ-14 衔接）
            await self._try_sync(
                MCP_ALARM_DELETE, {"slot": device_slot},
                user_id=user_id, target_conn=target_conn, skip_has_tool=True,
                alert_on_failure=True,
            )
        else:
            self.logger.bind(tag=TAG).warning(
                f"闹钟 id={alarm_id} 未绑定设备本地 id，跳过 delete 下发"
            )
        return True, None, "闹钟已删除", {"id": alarm_id}

    async def save_reminder(self, user_id: int, payload: dict, target_conn=None):
        """新增或编辑一条自定义提醒（kind='custom'）；返回 (ok, code, message, data)。

        data = {"reminder": Reminder}；落库成功后经下发链尝试同步（静默降级，CHK-16）。
        """
        reminder_id = payload.get("id")
        if reminder_id is not None:
            ok, reminder_id = _parse_int(reminder_id)
            if not ok:
                return False, "INVALID_PARAM", "id 须为整数", None

        loop = asyncio.get_event_loop()
        if reminder_id is None:
            fields, code, msg = parse_reminder_payload(payload, require_core=True)
            if code is not None:
                return False, code, msg, None
            default_id, _name, code, msg = await self._default_device(user_id)
            if default_id is None:
                return False, code, msg, None
            row = Reminder(
                kind=KIND_CUSTOM,
                user_id=user_id,
                device_id=default_id,
                title=fields["title"],
                content=fields["content"],
                interval_minutes=fields["intervalMinutes"],
                start_time=fields["startTime"],
                end_time=fields["endTime"],
                days_mask=fields["days"],
                enabled=fields.get("enabled", True),
            )
            try:
                new_id = await loop.run_in_executor(None, self._db_insert, row)
            except Exception as e:
                self.logger.bind(tag=TAG).error(f"保存自定义提醒落库失败: {e}")
                return False, "SERVER_ERROR", "服务器内部错误", None
            # 第 5 轮 C-9：add 携带 server_now_epoch_ms 供设备墙钟校正（CHK-20）；
            # 一律 skip_has_tool=True（DEC-12 收口：设备须注册对应工具），失败记
            # 带结果字段告警日志（AC-40）、不阻断 REST 成功（IT-5 断言⑤）
            _synced, device_payload = await self._try_sync(
                MCP_REMINDER_ADD,
                {
                    "title": fields["title"],
                    "content": fields["content"],
                    "interval_minutes": fields["intervalMinutes"],
                    "start_time": fields["startTime"],
                    "end_time": fields["endTime"],
                    "days": fields["days"],
                    "enabled": fields.get("enabled", True),
                    "server_now_epoch_ms": server_now_epoch_ms(),
                },
                user_id=user_id, target_conn=target_conn,
                skip_has_tool=True, alert_on_failure=True,
            )
            # C-9：设备回包携带本地槽位 id 时回填 device_slot（与闹钟 REQ-13 衔接同口径）
            final_id = new_id
            local_slot = parse_device_slot(device_payload)
            if local_slot is not None:
                final_id = await loop.run_in_executor(
                    None, self._bind_device_slot, new_id, default_id, local_slot, KIND_CUSTOM
                )
            row = await loop.run_in_executor(
                None, self._db_get, user_id, KIND_CUSTOM, final_id
            )
            return True, None, "自定义提醒已保存", {"reminder": reminder_row_to_reminder(row)}

        fields, code, msg = parse_reminder_payload(payload, require_core=False)
        if code is not None:
            return False, code, msg, None
        row = await loop.run_in_executor(
            None, self._db_get, user_id, KIND_CUSTOM, reminder_id
        )
        if row is None:
            return False, "NOT_FOUND", "未找到该自定义提醒", None
        if "title" in fields:
            row.title = fields["title"]
        if "content" in fields:
            row.content = fields["content"]
        if "intervalMinutes" in fields:
            row.interval_minutes = fields["intervalMinutes"]
        if "startTime" in fields:
            row.start_time = fields["startTime"]
        if "endTime" in fields:
            row.end_time = fields["endTime"]
        if "days" in fields:
            row.days_mask = fields["days"]
        if "enabled" in fields:
            row.enabled = fields["enabled"]
        try:
            row = await loop.run_in_executor(None, self._db_commit, row)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"更新自定义提醒落库失败: {e}")
            return False, "SERVER_ERROR", "服务器内部错误", None
        # 第 5 轮 C-9：update 以设备本地槽位键 slot 标识目标条目并携带
        # server_now_epoch_ms（CHK-20）；未绑定槽位则跳过（就绪全量同步兜底，
        # 与闹钟 REQ-14 同口径）；失败记告警日志（AC-40）不阻断
        if row.device_slot is not None:
            await self._try_sync(
                MCP_REMINDER_UPDATE,
                {
                    "slot": row.device_slot,
                    "title": row.title,
                    "content": row.content,
                    "interval_minutes": row.interval_minutes,
                    "start_time": row.start_time,
                    "end_time": row.end_time,
                    "days": row.days_mask,
                    "enabled": bool(row.enabled),
                    "server_now_epoch_ms": server_now_epoch_ms(),
                },
                user_id=user_id, target_conn=target_conn,
                skip_has_tool=True, alert_on_failure=True,
            )
        return True, None, "自定义提醒已保存", {"reminder": reminder_row_to_reminder(row)}

    async def delete_reminder(self, user_id: int, reminder_id, target_conn=None):
        """删除一条自定义提醒（硬删）；返回 (ok, code, message, data)，data = {"id": int}。"""
        ok, reminder_id = _parse_int(reminder_id)
        if not ok:
            return False, "INVALID_PARAM", "id 须为整数", None
        loop = asyncio.get_event_loop()
        row = await loop.run_in_executor(
            None, self._db_get, user_id, KIND_CUSTOM, reminder_id
        )
        if row is None:
            return False, "NOT_FOUND", "未找到该自定义提醒", None
        try:
            await loop.run_in_executor(None, self._db_delete_row, row)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"删除自定义提醒落库失败: {e}")
            return False, "SERVER_ERROR", "服务器内部错误", None
        # 删除后按设备本地槽位下发删除（C-9 delete={slot}）；未绑定槽位则跳过
        # （设备端副本由就绪全量同步收敛）；失败记告警日志（AC-40）不阻断 REST 成功
        if row.device_slot is not None:
            await self._try_sync(
                MCP_REMINDER_DELETE, {"slot": row.device_slot},
                user_id=user_id, target_conn=target_conn,
                skip_has_tool=True, alert_on_failure=True,
            )
        return True, None, "自定义提醒已删除", {"id": reminder_id}

    async def sync_alarms_to_device(self, user_id: int, target_conn=None) -> bool:
        """设备 MCP 就绪后的全量闹钟同步（AC-36 · T22，服务端为配置真相）。

        复用既有下发链（self.alarm.sync + skip_has_tool=True，C-8）一次下发该用户
        全部闹钟（server_now_epoch_ms + 逐条 {slot,hour,minute,repeat,enabled,label}）；
        失败仅记带结果字段告警日志（AC-40）、不抛错；成功后按本次下发槽位回填
        未绑定行的 device_slot（与 add 回包回填同口径，REQ-13 衔接）。
        返回是否同步成功。
        """
        loop = asyncio.get_event_loop()
        try:
            rows = await loop.run_in_executor(None, self._db_list_alarms, user_id)
        except Exception as e:
            log_alarm_downlink_failure(
                self.logger, TAG, MCP_ALARM_SYNC,
                getattr(target_conn, "device_id", None),
                f"读取闹钟列表失败: {e}",
            )
            return False
        assignment = assign_alarm_slots(rows)
        args = build_alarm_sync_args(rows, assignment)
        synced, _payload = await self._try_sync(
            MCP_ALARM_SYNC, args,
            target_conn=target_conn, skip_has_tool=True,
            alert_on_failure=True,
        )
        if synced:
            # 设备本地副本已按本次下发槽位全量覆盖：回填未绑定行，保持
            # server ↔ device 槽位映射一致（槽位来自空闲分配，无 (device_id, slot) 冲突）
            for r in rows:
                if r.device_slot is None and r.id in assignment:
                    await loop.run_in_executor(
                        None, self._bind_device_slot,
                        r.id, r.device_id, assignment[r.id],
                    )
        return synced

    async def sync_reminders_to_device(self, user_id: int, target_conn=None) -> bool:
        """设备 MCP 就绪后的全量自定义提醒同步（AC-42 · 第 5 轮，服务端为配置真相）。

        复用既有下发链（self.reminder.sync + skip_has_tool=True，C-9）一次下发该用户
        全部自定义提醒（server_now_epoch_ms + 逐条
        {slot, title, content, interval_minutes, start_time, end_time, days, enabled}，
        DEC-12b ≤10 条同闹钟上限）；失败仅记带结果字段告警日志（AC-40）、不抛错；
        成功后按本次下发槽位回填未绑定行的 device_slot（与闹钟同口径，REQ-13 衔接）。
        返回是否同步成功。
        """
        loop = asyncio.get_event_loop()
        try:
            rows = await loop.run_in_executor(None, self._db_list, user_id)
        except Exception as e:
            log_alarm_downlink_failure(
                self.logger, TAG, MCP_REMINDER_SYNC,
                getattr(target_conn, "device_id", None),
                f"读取自定义提醒列表失败: {e}",
            )
            return False
        custom_rows = [r for r in rows if r.kind == KIND_CUSTOM]
        assignment = assign_alarm_slots(custom_rows)
        args = build_reminder_sync_args(custom_rows, assignment)
        synced, _payload = await self._try_sync(
            MCP_REMINDER_SYNC, args,
            target_conn=target_conn, skip_has_tool=True,
            alert_on_failure=True,
        )
        if synced:
            # 本地副本已按本次下发槽位全量覆盖：回填未绑定行（kind 命名空间独立）
            for r in custom_rows:
                if r.device_slot is None and r.id in assignment:
                    await loop.run_in_executor(
                        None, self._bind_device_slot,
                        r.id, r.device_id, assignment[r.id], KIND_CUSTOM,
                    )
        return synced

    async def handle_pomodoro(self, request):
        """POST /xiaozhi/app/remind/pomodoro：受理番茄钟动作并保存配置（API-6）。

        运行态由移动端本地驱动，服务端不计时、不落运行态。第 5 轮（DEC-12c/AC-44）：
        保存/动作受理成功后经既有下发链下行设备——config → self.pomodoro.config
        （focus_minutes/rest_minutes/rounds + server_now_epoch_ms，落盘本地配置副本）、
        start → self.pomodoro.start、pause/reset → self.pomodoro.stop（设备侧仅
        start/stop 两态，映射为最小合理实现，疑点记提交说明）；一律 skip_has_tool=True，
        失败仅记带结果字段告警日志（AC-40）、不阻断 REST 成功（IT-5 断言⑥）。
        """
        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        payload = await self._body(request)
        action = payload.get("action")
        if action not in POMODORO_ACTIONS:
            return self._fail("INVALID_PARAM", "action 须为 start/pause/reset/config")
        if payload.get("focusMinutes") is not None:
            ok, focus = _parse_int(payload.get("focusMinutes"))
            if not ok or focus not in FOCUS_MINUTES_CHOICES:
                return self._fail("INVALID_PARAM", "focusMinutes 仅支持 15/25/45")
        if payload.get("restMinutes") is not None:
            ok, rest = _parse_int(payload.get("restMinutes"))
            if not ok or rest not in REST_MINUTES_CHOICES:
                return self._fail("INVALID_PARAM", "restMinutes 仅支持 5/10")
        if action == "config" and (
            payload.get("focusMinutes") is None or payload.get("restMinutes") is None
        ):
            return self._fail("INVALID_PARAM", "config 动作须同时携带 focusMinutes 与 restMinutes")

        focus = payload.get("focusMinutes")
        rest = payload.get("restMinutes")
        loop = asyncio.get_event_loop()
        try:
            row = await loop.run_in_executor(None, self._db_pomodoro_get, user_id)
            if row is None:
                # 沿用缺省档位（无已存配置时 start/pause/reset 用默认值 25/5）
                focus = focus if focus is not None else DEFAULT_POMODORO["focusMinutes"]
                rest = rest if rest is not None else DEFAULT_POMODORO["restMinutes"]
                row = Reminder(
                    kind=KIND_POMODORO,
                    user_id=user_id,
                    focus_minutes=focus,
                    rest_minutes=rest,
                    rounds=POMODORO_ROUNDS,
                )
                row = await loop.run_in_executor(None, self._db_pomodoro_insert, row)
            else:
                if focus is not None:
                    row.focus_minutes = focus
                if rest is not None:
                    row.rest_minutes = rest
                row.rounds = POMODORO_ROUNDS
                row = await loop.run_in_executor(None, self._db_commit, row)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"保存番茄钟配置失败: {e}")
            return self._fail("SERVER_ERROR", "服务器内部错误")
        # 第 5 轮（DEC-12c）：动作受理成功后经下发链下行设备（C-10 命名）
        if action == "config":
            await self._try_sync(
                MCP_POMODORO_CONFIG,
                {
                    "focus_minutes": row.focus_minutes,
                    "rest_minutes": row.rest_minutes,
                    "rounds": row.rounds,
                    "server_now_epoch_ms": server_now_epoch_ms(),
                },
                user_id=user_id, skip_has_tool=True, alert_on_failure=True,
            )
        elif action == "start":
            await self._try_sync(
                MCP_POMODORO_START, {},
                user_id=user_id, skip_has_tool=True, alert_on_failure=True,
            )
        else:  # pause / reset：设备侧仅 start/stop 两态 → stop（最小合理映射）
            await self._try_sync(
                MCP_POMODORO_STOP, {},
                user_id=user_id, skip_has_tool=True, alert_on_failure=True,
            )
        return self._ok({"pomodoro": pomodoro_row_to_pomodoro(row)}, "番茄钟配置已保存")

    # ------------------------------------------------------------------
    # 六个语义端点
    # ------------------------------------------------------------------

    async def handle_list(self, request):
        """GET /xiaozhi/app/remind/list：一次拉取三类提醒数据与设备在线态（API-1）。"""
        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        try:
            default_id, _name, code, msg = await self._default_device(user_id)
            rows = await asyncio.get_event_loop().run_in_executor(
                None, self._db_list, user_id
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"查询提醒配置失败: {e}")
            return self._fail("SERVER_ERROR", "服务器内部错误")

        alarm_rows = sorted(
            (r for r in rows if r.kind == KIND_ALARM),
            key=lambda r: (r.hour if r.hour is not None else 0,
                           r.minute if r.minute is not None else 0),
        )
        reminder_rows = sorted(
            (r for r in rows if r.kind == KIND_CUSTOM), key=lambda r: r.id
        )
        pomo_row = next((r for r in rows if r.kind == KIND_POMODORO), None)
        # 无 pomodoro 行返回默认 {25,5,4} 且不落库
        pomodoro = (
            pomodoro_row_to_pomodoro(pomo_row)
            if pomo_row is not None
            else dict(DEFAULT_POMODORO)
        )

        device_online = False
        if default_id is not None:
            device_online = await self._find_connection(default_id) is not None
        else:
            # 无默认设备仍返回成功、deviceOnline=false、空 alarms（既有 handle_list 口径）
            self.logger.bind(tag=TAG).info(f"用户 {user_id} 无默认设备: code={code}")
        return self._ok(
            {
                "alarms": [alarm_row_to_alarm(r) for r in alarm_rows],
                "reminders": [reminder_row_to_reminder(r) for r in reminder_rows],
                "pomodoro": pomodoro,
                "deviceOnline": device_online,
            }
        )

    async def handle_alarm_save(self, request):
        """POST /xiaozhi/app/remind/alarm/save：新增或编辑（含启停）一条闹钟（API-2）。"""
        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        payload = await self._body(request)
        ok, code, msg, data = await self.save_alarm(user_id, payload)
        return self._ok(data, msg) if ok else self._fail(code, msg)

    async def handle_alarm_delete(self, request):
        """POST /xiaozhi/app/remind/alarm/delete：删除一条闹钟（API-3）。"""
        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        payload = await self._body(request)
        ok, code, msg, data = await self.delete_alarm(user_id, payload.get("id"))
        return self._ok(data, msg) if ok else self._fail(code, msg)

    async def handle_reminder_save(self, request):
        """POST /xiaozhi/app/remind/reminder/save：新增或编辑一条自定义提醒（API-4）。"""
        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        payload = await self._body(request)
        ok, code, msg, data = await self.save_reminder(user_id, payload)
        return self._ok(data, msg) if ok else self._fail(code, msg)

    async def handle_reminder_delete(self, request):
        """POST /xiaozhi/app/remind/reminder/delete：删除一条自定义提醒（API-5）。"""
        user_id = self._user_id(request)
        if user_id is None:
            return self._fail("UNAUTHORIZED", "未登录或登录态已失效")
        payload = await self._body(request)
        ok, code, msg, data = await self.delete_reminder(user_id, payload.get("id"))
        return self._ok(data, msg) if ok else self._fail(code, msg)

    # ------------------------------------------------------------------
    # 数据库辅助（在 executor 中调用，避免阻塞事件循环；全部带 user_id 条件）
    # ------------------------------------------------------------------

    def _db_list(self, user_id: int):
        session = get_session()
        try:
            return (
                session.query(Reminder)
                .filter(Reminder.user_id == user_id)
                .all()
            )
        finally:
            session.close()

    def _db_list_alarms(self, user_id: int):
        """该用户全部闹钟行（kind='alarm'，按 id 序；AC-36 全量同步数据源）。"""
        session = get_session()
        try:
            return (
                session.query(Reminder)
                .filter(Reminder.user_id == user_id, Reminder.kind == KIND_ALARM)
                .order_by(Reminder.id)
                .all()
            )
        finally:
            session.close()

    def _db_insert(self, row: Reminder) -> int:
        session = get_session()
        try:
            session.add(row)
            session.commit()
            return row.id
        finally:
            session.close()

    def _db_get(self, user_id: int, kind: str, row_id: int):
        session = get_session()
        try:
            return (
                session.query(Reminder)
                .filter(
                    Reminder.id == row_id,
                    Reminder.user_id == user_id,
                    Reminder.kind == kind,
                )
                .first()
            )
        finally:
            session.close()

    def _db_commit(self, row: Reminder):
        session = get_session()
        try:
            merged = session.merge(row)
            session.commit()
            # 生产 sessionmaker expire_on_commit=True：close 前重载属性，
            # 避免返回的 detached 实例后续访问触发 DetachedInstanceError。
            session.refresh(merged)
            return merged
        finally:
            session.close()

    def _db_delete_row(self, row: Reminder):
        session = get_session()
        try:
            session.delete(row)
            session.commit()
        finally:
            session.close()

    def _bind_device_slot(self, server_id: int, device_id: str, local_slot: int,
                          kind: str = KIND_ALARM) -> int:
        """将服务端记录与设备本地槽位绑定，返回最终生效的记录 id（REQ-13 衔接）。

        设备上行通知可能先于 MCP result 建好 `(device_id, device_slot)` 记录：
        此时删除本次 REST 新插入的行并复用既有行，避免出现两条重复记录。
        第 5 轮起按 kind 区分（闹钟/自定义提醒各自 0-9 槽位命名空间，C-8/C-9）。
        """
        session = get_session()
        try:
            bound = (
                session.query(Reminder)
                .filter(
                    Reminder.device_id == device_id,
                    Reminder.device_slot == local_slot,
                    Reminder.kind == kind,
                )
                .first()
            )
            if bound is not None:
                bound_id = bound.id
                if bound_id != server_id:
                    mine = (
                        session.query(Reminder)
                        .filter(Reminder.id == server_id, Reminder.kind == kind)
                        .first()
                    )
                    if mine is not None:
                        session.delete(mine)
                    session.commit()
                    self.logger.bind(tag=TAG).info(
                        f"合并重复闹钟记录: 删除 {server_id}，复用 "
                        f"(device_id={device_id}, device_slot={local_slot}) -> {bound_id}"
                    )
                return bound_id
            row = (
                session.query(Reminder)
                .filter(Reminder.id == server_id, Reminder.kind == kind)
                .first()
            )
            if row is not None:
                row.device_slot = local_slot
                session.commit()
            return server_id
        finally:
            session.close()

    def _db_pomodoro_get(self, user_id: int):
        session = get_session()
        try:
            return (
                session.query(Reminder)
                .filter(Reminder.user_id == user_id, Reminder.kind == KIND_POMODORO)
                .first()
            )
        finally:
            session.close()

    def _db_pomodoro_insert(self, row: Reminder):
        session = get_session()
        try:
            session.add(row)
            session.commit()
            session.refresh(row)
            return row
        finally:
            session.close()
