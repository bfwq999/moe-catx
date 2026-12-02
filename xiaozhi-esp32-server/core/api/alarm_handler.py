# -*- coding: utf-8 -*-
"""闹钟管理接口。

提供闹钟的创建 / 修改 / 删除 / 列表接口，所有变更除落库外，
还通过 MCP 工具 self.alarm.* 同步到当前用户的默认嵌入式设备（xiaozhi-esp32）。

参考 core/api/clock_handler.py 的实现模式：通过 DeviceService 查询当前用户默认设备，
在 WebSocket 已连接时调用设备端 user_only MCP 工具，将闹钟数据下发到设备端 AlarmManager。

moecat-remind（20261102_moecat-remind · CHK-17）：既有 t_alarms 已并入单表
t_reminders（kind='alarm'，device_alarm_id→device_slot、sound 缺省 'meow'），
本 handler 数据层改走单表 Reminder ORM；对外四端点的请求/响应体、路径与字段
逐字不变（SC-3 零回归），device_alarm_id 语义由 device_slot 承载。
"""
import asyncio
import json
import time
from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.database import get_session
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.user.models import Reminder
from core.providers.tools.device_mcp import call_mcp_tool

TAG = __name__

# 单表 kind 路由：本 handler 只读写 kind='alarm' 的行（单表 t_reminders）
KIND_ALARM = "alarm"

# 设备端 MCP 工具原始名（含点号，与 mcp_server.cc 中 AddUserOnlyTool 注册名一致）。
# 这些工具属于 user_only，设备默认不会在 tools/list 中上报，但 tools/call 仍可执行，
# 因此调用时直接指定原始名，并跳过 has_tool 检查（见各 handle_* 中的 skip_has_tool=True）。
MCP_ALARM_ADD = "self.alarm.add"
MCP_ALARM_UPDATE = "self.alarm.update"
MCP_ALARM_DELETE = "self.alarm.delete"


def server_now_epoch_ms() -> int:
    """服务端当前 epoch 毫秒（C-8：设备墙钟校正时间源，CHK-20）。"""
    return int(time.time() * 1000)


def log_alarm_downlink_failure(logger, tag: str, tool_name: str,
                               device_id, summary: str) -> None:
    """AC-40（CHK-24）：闹钟侧下发失败的告警日志单点（moecat-remind T22）。

    带结果字段：工具名 / 设备 id / 错误摘要；仅日志升级、不改变静默降级行为
    （不返错、不阻断已成功的保存响应）。自定义提醒侧不经本函数（维持普通
    静默降级日志），remind_handler 与 mcp_handler 就绪钩子只读复用本函数。
    """
    logger.bind(tag=tag).warning(
        f"[闹钟下发失败] tool={tool_name} device={device_id} error={summary}"
    )


def _repeat_text(repeat_mask) -> str:
    """将周位掩码转换为可阅读的中文描述（bit0=周一 … bit6=周日）。

    单表化前为 Alarm.repeat_text()；迁出为模块级纯函数，响应字段逐字不变。
    """
    if repeat_mask == 0:
        return "仅一次"
    weekdays = ["一", "二", "三", "四", "五", "六", "日"]
    selected = [weekdays[i] for i in range(7) if repeat_mask & (1 << i)]
    if repeat_mask == 0b00011111:  # 周一至周五
        return "工作日"
    if repeat_mask == 0b01100000:  # 周六、周日
        return "周末"
    if repeat_mask == 0b01111111:  # 每天
        return "每天"
    return "周" + "、".join(selected)


def _alarm_dict(alarm: Reminder) -> dict:
    """单表 kind='alarm' 行 → 既有四端点的响应字典（对外字段逐字不变）。

    与单表化前 Alarm.to_dict() 完全同形：device_alarm_id 键由 device_slot 承载，
    repeat/label 为对外键（列名 repeat_mask/remark），含 repeat_text 可阅读字段。
    """
    return {
        "id": alarm.id,
        "user_id": alarm.user_id,
        "device_id": alarm.device_id,
        "device_alarm_id": alarm.device_slot,
        "hour": alarm.hour,
        "minute": alarm.minute,
        "repeat": alarm.repeat_mask,
        "repeat_text": _repeat_text(alarm.repeat_mask or 0),
        "label": alarm.remark,
        "enabled": bool(alarm.enabled),
        "created_at": alarm.created_at.isoformat() if alarm.created_at else None,
        "updated_at": alarm.updated_at.isoformat() if alarm.updated_at else None,
    }


def _parse_device_alarm_id(payload):
    """从设备 MCP 工具的返回文本中解析设备本地闹钟 id（0-9）；解析失败返回 None。

    设备 self.alarm.add 返回形如 {"id":2,"message":"闹钟已添加","alarm":"09:00 单次"}。
    """
    if not payload:
        return None
    try:
        data = json.loads(payload)
    except Exception:
        return None
    if not isinstance(data, dict):
        return None
    value = data.get("id")
    if isinstance(value, bool) or value is None:
        return None
    try:
        return int(value)
    except (TypeError, ValueError):
        return None


class AlarmHandler(BaseHandler):
    """闹钟管理接口，通过 MCP 向默认设备同步闹钟数据。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        # 保留 websocket_server 引用，用于获取已连接的设备连接及其 mcp_client
        self.ws_server = websocket_server
        # 设备绑定业务，用于解析当前用户及其默认设备
        self.device_service = DeviceService()

    def _make_response(self, data: dict, status: int = 200) -> web.Response:
        """统一构造 JSON 响应并附带 CORS 头（与 clock_handler 保持一致）。"""
        resp = web.Response(
            text=json.dumps(data, ensure_ascii=False, separators=(",", ":")),
            content_type="application/json",
            status=status,
        )
        self._add_cors_headers(resp)
        return resp

    def _current_user_id(self, request) -> int | None:
        """从 Authorization 头解析 JWT，返回当前用户 ID；失败返回 None。"""
        auth = request.headers.get("Authorization", "")
        if auth.startswith("Bearer "):
            token = auth[7:].strip()
        else:
            token = auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    async def _get_default_device(self, user_id: int):
        """异步查询当前用户的默认设备（包含在线连接信息）。"""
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
        default_device = next(
            (d for d in user_devices if d.get("is_default")), None
        )
        if default_device is None:
            return None, None, "NO_DEFAULT_DEVICE", "您尚未设置默认设备，请先设置默认设备"
        default_id = default_device.get("device_id")
        default_name = default_device.get("device_name") or default_id
        return default_id, default_name, None, None

    def _find_connection(self, default_id: str, default_name: str):
        """在已连接设备中找到默认设备对应的连接；未在线返回 (None, "DEVICE_OFFLINE")。"""
        if self.ws_server is None:
            return None, "NO_WS_SERVER"
        connections = []
        try:
            async_lock = getattr(self.ws_server, "_connections_lock", None)
            if async_lock is not None:
                # 同步获取连接列表（clock_handler 同款写法）
                import asyncio as _asyncio

                loop = _asyncio.get_event_loop()
                fut = _asyncio.ensure_future(self._safe_lock_conns(async_lock))
                connections = loop.run_until_complete(fut)
            else:
                connections = list(getattr(self.ws_server, "_connections", []))
        except Exception:
            connections = list(getattr(self.ws_server, "_connections", []))

        for conn in connections:
            if getattr(conn, "device_id", None) == default_id:
                return conn, None
        return None, "DEVICE_OFFLINE"

    async def _safe_lock_conns(self, async_lock):
        async with async_lock:
            return list(self.ws_server._connections)

    async def _sync_to_device(self, target_conn, mcp_client, tool_name, args: dict):
        """向默认设备调用 MCP 闹钟工具，失败记录日志但不阻断主流程（闹钟已落库）。

        返回 `(ok, error_code, payload)`，payload 为设备返回的原始文本（用于解析
        设备本地闹钟 id，见 REQ-13）。
        """
        if mcp_client is None:
            # AC-40：告警日志带结果字段（工具名/设备 id/错误摘要），不阻断保存
            log_alarm_downlink_failure(
                self.logger, TAG, tool_name,
                getattr(target_conn, "device_id", None), "设备未启用 MCP",
            )
            return False, "DEVICE_NOT_SUPPORTED", None
        if not await mcp_client.is_ready():
            log_alarm_downlink_failure(
                self.logger, TAG, tool_name,
                getattr(target_conn, "device_id", None), "设备 MCP 尚未就绪",
            )
            return False, "DEVICE_NOT_READY", None
        try:
            payload = await call_mcp_tool(
                target_conn,
                mcp_client,
                tool_name,
                args,
                skip_has_tool=True,
            )
            return True, None, payload
        except Exception as e:
            log_alarm_downlink_failure(
                self.logger, TAG, tool_name,
                getattr(target_conn, "device_id", None), str(e),
            )
            return False, "SYNC_FAILED", None

    async def handle_add(self, request):
        """创建闹钟：落库并通过 MCP 同步到默认设备。"""
        user_id = self._current_user_id(request)
        if user_id is None:
            return self._make_response(
                {"success": False, "code": "UNAUTHORIZED", "message": "未授权，请先登录"},
                status=401,
            )
        try:
            data = await request.json()
        except Exception:
            return self._make_response(
                {"success": False, "code": "BAD_REQUEST", "message": "请求体不是合法 JSON"},
                status=400,
            )

        hour = data.get("hour")
        minute = data.get("minute")
        if hour is None or minute is None:
            return self._make_response(
                {"success": False, "code": "INVALID_PARAM", "message": "缺少 hour/minute 参数"}
            )
        try:
            hour = int(hour)
            minute = int(minute)
            if not (0 <= hour <= 23) or not (0 <= minute <= 59):
                raise ValueError()
        except Exception:
            return self._make_response(
                {
                    "success": False,
                    "code": "INVALID_PARAM",
                    "message": "hour(0-23) / minute(0-59) 取值范围非法",
                },
                status=400,
            )
        repeat = int(data.get("repeat", 0) or 0)
        label = data.get("label")
        enabled = bool(data.get("enabled", True))

        # 1. 查询默认设备
        default_id, default_name, code, msg = await self._get_default_device(user_id)
        if default_id is None:
            return self._make_response(
                {"success": False, "code": code, "message": msg}
            )

        # 2. 落库（单表 t_reminders，kind='alarm'；device_slot 由设备回包回填）
        alarm = Reminder(
            kind=KIND_ALARM,
            user_id=user_id,
            device_id=default_id,
            device_slot=None,
            hour=hour,
            minute=minute,
            repeat_mask=repeat,
            remark=label,
            enabled=enabled,
        )
        loop = asyncio.get_event_loop()
        new_id = await loop.run_in_executor(None, self._insert_alarm, alarm)

        # 3. 同步到设备（不阻断主流程；失败告警日志由 _sync_default/_sync_to_device
        #    单点记录，AC-40 带结果字段）
        # C-8：add 携带 server_now_epoch_ms 供设备墙钟校正（CHK-20）
        sync_result, sync_code, payload = await self._sync_default(
            default_id, default_name,
            MCP_ALARM_ADD,
            {
                "hour": hour,
                "minute": minute,
                "repeat": repeat,
                "label": label or "",
                "enabled": enabled,
                "server_now_epoch_ms": server_now_epoch_ms(),
            },
        )

        # 4. 回填设备本地 id（REQ-13）：设备上行通知可能已先建好同 (device_id,
        #    device_alarm_id) 的记录，此时合并去重，保证服务端仅一条记录。
        final_id = new_id
        local_id = _parse_device_alarm_id(payload)
        if local_id is not None:
            final_id = await loop.run_in_executor(
                None, self._bind_device_alarm_id, new_id, default_id, local_id
            )

        return self._make_response(
            {"success": True, "message": "闹钟已创建", "alarm_id": final_id}
        )

    async def handle_update(self, request):
        """修改闹钟：更新库并通过 MCP 同步到默认设备。"""
        user_id = self._current_user_id(request)
        if user_id is None:
            return self._make_response(
                {"success": False, "code": "UNAUTHORIZED", "message": "未授权，请先登录"},
                status=401,
            )
        try:
            data = await request.json()
        except Exception:
            return self._make_response(
                {"success": False, "code": "BAD_REQUEST", "message": "请求体不是合法 JSON"},
                status=400,
            )

        alarm_id = data.get("id")
        if alarm_id is None:
            return self._make_response(
                {"success": False, "code": "INVALID_PARAM", "message": "缺少 id 参数"}
            )
        try:
            alarm_id = int(alarm_id)
        except Exception:
            return self._make_response(
                {"success": False, "code": "INVALID_PARAM", "message": "id 必须为整数"}
            )

        # 1. 查询已有闹钟
        loop = asyncio.get_event_loop()
        alarm = await loop.run_in_executor(None, self._get_alarm, user_id, alarm_id)
        if alarm is None:
            return self._make_response(
                {"success": False, "code": "NOT_FOUND", "message": "未找到该闹钟"}
            )

        # 2. 应用字段更新
        if data.get("hour") is not None:
            try:
                h = int(data["hour"])
                if not (0 <= h <= 23):
                    raise ValueError()
                alarm.hour = h
            except Exception:
                return self._make_response(
                    {"success": False, "code": "INVALID_PARAM", "message": "hour 取值范围非法"}
                )
        if data.get("minute") is not None:
            try:
                m = int(data["minute"])
                if not (0 <= m <= 59):
                    raise ValueError()
                alarm.minute = m
            except Exception:
                return self._make_response(
                    {"success": False, "code": "INVALID_PARAM", "message": "minute 取值范围非法"}
                )
        if data.get("repeat") is not None:
            alarm.repeat_mask = int(data["repeat"])
        if "label" in data:
            alarm.remark = data["label"]
        if data.get("enabled") is not None:
            alarm.enabled = bool(data["enabled"])

        # REQ-14：下发 update 须用设备本地索引 device_alarm_id(0-9)，
        # 不能用服务端自增 id（会命中不到或改错设备上其它闹钟）。
        # 单表化后该索引由 device_slot 列承载（device_alarm_id→device_slot 迁移衔接）。
        device_alarm_id = alarm.device_slot

        await loop.run_in_executor(None, self._commit_alarm, alarm)

        # 3. 同步到设备（失败告警由 _sync_default/_sync_to_device 单点记录，AC-40）
        default_id, default_name, code, msg = await self._get_default_device(user_id)
        if default_id is None:
            log_alarm_downlink_failure(
                self.logger, TAG, MCP_ALARM_UPDATE, "-",
                f"无法解析默认设备: {code}",
            )
        elif device_alarm_id is None:
            self.logger.bind(tag=TAG).warning(
                f"闹钟 id={alarm.id} 尚未绑定设备本地 id，跳过 update 下发"
            )
        else:
            # C-8：update 以设备本地槽位键 slot 标识目标条目（REQ-14 衔接），
            # 并携带 server_now_epoch_ms 供设备墙钟校正（CHK-20）
            sync_result, sync_code, _payload = await self._sync_default(
                default_id, default_name,
                MCP_ALARM_UPDATE,
                {
                    "slot": device_alarm_id,
                    "hour": alarm.hour,
                    "minute": alarm.minute,
                    "repeat": alarm.repeat_mask,
                    "enabled": bool(alarm.enabled),
                    "label": alarm.remark or "",
                    "server_now_epoch_ms": server_now_epoch_ms(),
                },
            )

        return self._make_response(
            {"success": True, "message": "闹钟已更新", "alarm": _alarm_dict(alarm)}
        )

    async def handle_delete(self, request):
        """删除闹钟：从库移除并通过 MCP 同步到默认设备。"""
        user_id = self._current_user_id(request)
        if user_id is None:
            return self._make_response(
                {"success": False, "code": "UNAUTHORIZED", "message": "未授权，请先登录"},
                status=401,
            )
        try:
            data = await request.json()
        except Exception:
            return self._make_response(
                {"success": False, "code": "BAD_REQUEST", "message": "请求体不是合法 JSON"},
                status=400,
            )

        alarm_id = data.get("id")
        if alarm_id is None:
            return self._make_response(
                {"success": False, "code": "INVALID_PARAM", "message": "缺少 id 参数"}
            )
        try:
            alarm_id = int(alarm_id)
        except Exception:
            return self._make_response(
                {"success": False, "code": "INVALID_PARAM", "message": "id 必须为整数"}
            )

        loop = asyncio.get_event_loop()
        alarm = await loop.run_in_executor(None, self._get_alarm, user_id, alarm_id)
        if alarm is None:
            return self._make_response(
                {"success": False, "code": "NOT_FOUND", "message": "未找到该闹钟"}
            )

        # REQ-14：同 update，下发的 id 必须是设备本地索引（单表列 device_slot）
        device_alarm_id = alarm.device_slot

        await loop.run_in_executor(None, self._delete_alarm, alarm)

        # 同步到设备（失败告警由 _sync_default/_sync_to_device 单点记录，AC-40）
        default_id, default_name, code, msg = await self._get_default_device(user_id)
        if default_id is not None and device_alarm_id is None:
            self.logger.bind(tag=TAG).warning(
                f"闹钟 id={alarm_id} 未绑定设备本地 id，跳过 delete 下发"
            )
        elif default_id is not None:
            # C-8：delete 以设备本地槽位键 slot 标识目标条目（REQ-14 衔接）
            sync_result, sync_code, _payload = await self._sync_default(
                default_id, default_name,
                MCP_ALARM_DELETE,
                {"slot": device_alarm_id},
            )

        return self._make_response({"success": True, "message": "闹钟已删除"})

    async def handle_list(self, request):
        """列出当前用户默认设备的所有闹钟（来自数据库）。"""
        user_id = self._current_user_id(request)
        if user_id is None:
            return self._make_response(
                {"success": False, "code": "UNAUTHORIZED", "message": "未授权，请先登录"},
                status=401,
            )

        default_id, default_name, code, msg = await self._get_default_device(user_id)
        if default_id is None:
            return self._make_response(
                {"success": True, "code": code, "message": msg, "alarms": []}
            )

        loop = asyncio.get_event_loop()
        alarms = await loop.run_in_executor(
            None, self._list_alarms, user_id, default_id
        )
        return self._make_response(
            {"success": True, "alarms": [_alarm_dict(a) for a in alarms]}
        )

    # ---- 数据库辅助（在 executor 中调用，避免阻塞事件循环）----
    # 单表化：全部读写限定 t_reminders 且 kind='alarm'（CHK-17）

    def _insert_alarm(self, alarm: Reminder) -> int:
        session = get_session()
        try:
            session.add(alarm)
            session.commit()
            return alarm.id
        finally:
            session.close()

    def _bind_device_alarm_id(self, server_id: int, device_id: str, local_id: int) -> int:
        """将服务端记录与设备本地索引绑定，返回最终生效的记录 id（REQ-13）。

        设备上行通知可能先于 MCP result 建好 `(device_id, local_id)` 记录：
        此时删除本次 REST 新插入的行并复用既有行，避免出现两条重复闹钟。
        单表化后 local_id 落 device_slot 列（原 device_alarm_id）。
        """
        session = get_session()
        try:
            bound = (
                session.query(Reminder)
                .filter(
                    Reminder.device_id == device_id,
                    Reminder.device_slot == local_id,
                    Reminder.kind == KIND_ALARM,
                )
                .first()
            )
            if bound is not None:
                bound_id = bound.id
                if bound_id != server_id:
                    mine = (
                        session.query(Reminder)
                        .filter(Reminder.id == server_id, Reminder.kind == KIND_ALARM)
                        .first()
                    )
                    if mine is not None:
                        session.delete(mine)
                    session.commit()
                    self.logger.bind(tag=TAG).info(
                        f"合并重复闹钟记录: 删除 {server_id}，复用 "
                        f"(device_id={device_id}, device_slot={local_id}) -> {bound_id}"
                    )
                return bound_id
            row = (
                session.query(Reminder)
                .filter(Reminder.id == server_id, Reminder.kind == KIND_ALARM)
                .first()
            )
            if row is not None:
                row.device_slot = local_id
                session.commit()
            return server_id
        finally:
            session.close()

    def _get_alarm(self, user_id: int, alarm_id: int):
        session = get_session()
        try:
            return (
                session.query(Reminder)
                .filter(
                    Reminder.id == alarm_id,
                    Reminder.user_id == user_id,
                    Reminder.kind == KIND_ALARM,
                )
                .first()
            )
        finally:
            session.close()

    def _commit_alarm(self, alarm: Reminder):
        session = get_session()
        try:
            merged = session.merge(alarm)
            session.commit()
            # 生产 sessionmaker expire_on_commit=True：close 前重载属性，
            # 避免 detached 实例后续访问触发 DetachedInstanceError。
            session.refresh(merged)
            return merged
        finally:
            session.close()

    def _delete_alarm(self, alarm: Reminder):
        session = get_session()
        try:
            session.delete(alarm)
            session.commit()
        finally:
            session.close()

    def _list_alarms(self, user_id: int, device_id: str):
        session = get_session()
        try:
            return (
                session.query(Reminder)
                .filter(
                    Reminder.user_id == user_id,
                    Reminder.device_id == device_id,
                    Reminder.kind == KIND_ALARM,
                )
                .order_by(Reminder.hour.asc(), Reminder.minute.asc())
                .all()
            )
        finally:
            session.close()

    # ---- 设备管理辅助 ----

    async def _sync_default(self, default_id, default_name, tool_name, args):
        """找到默认设备连接并调用 MCP 工具（内部统一处理离线 / 未支持等情况）。"""
        target_conn, code = self._find_connection(default_id, default_name)
        if target_conn is None:
            # AC-40：设备离线 / 无 WS 服务同样记带结果字段告警日志（不阻断保存）
            log_alarm_downlink_failure(
                self.logger, TAG, tool_name, default_id,
                f"默认设备不在线或无 WS 服务（{code}）",
            )
            if code == "NO_WS_SERVER":
                return False, "NO_WS_SERVER", None
            return False, "DEVICE_OFFLINE", None
        mcp_client = getattr(target_conn, "mcp_client", None)
        return await self._sync_to_device(target_conn, mcp_client, tool_name, args)
