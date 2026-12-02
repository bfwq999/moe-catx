# -*- coding: utf-8 -*-
"""设备绑定 / 列表 / 解绑的 aiohttp HTTP 接口。

路由前缀：/xiaozhi/device
    POST   /xiaozhi/device/bind            绑定设备（需登录）
    GET    /xiaozhi/device/list            列出当前用户设备（需登录）
    DELETE /xiaozhi/device/unbind/{id}     解绑设备（需登录）
    POST   /xiaozhi/device/set-default     设置默认设备（需登录）
           （/xiaozhi/device/default 为旧版 App 遗留别名，注册于 http_server 同 handler）

鉴权：从 Authorization: Bearer <JWT> 中解析当前用户 ID。
响应体：20261107_device_manage F-CHA-02（用户拍板）——bind/list/set-default/unbind
四接口返回统一响应体 {"ok":true,"data":...} / {"ok":false,"message"}（对齐机制层
normalizeResponse 口径）；handle_update_role 保持 legacy {"success",...} 体。
"""
import asyncio
import json
from typing import Optional

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.api.moecat_home_forward import snapshot_state
from core.user.device import DeviceService
from core.user.jwt_util import decode_token

TAG = __name__


class DeviceHandler(BaseHandler):
    """设备 HTTP 接口处理器。"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.device_service = DeviceService()
        # WebSocket 服务实例，用于实时读取设备在线状态（HTTP-only 模式下为 None）
        self.websocket_server = websocket_server

    def _current_user_id(self, request) -> Optional[int]:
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

    # 20261107_device_manage F-CHA-02：响应体统一化（用户拍板）。
    # 移动端机制层 normalizeResponse（moecat-app comm）只认 {ok,...} 统一响应体，
    # legacy {success,...} 体会被判失败且丢载荷——bind/list/set-default/unbind 四接口
    # 在 handler 层把 DeviceService 的 {success,...} 结果映射为统一响应体；
    # service 层、路由与 HTTP 状态语义零改动；handle_update_role 不在本期契约内、保持 legacy。
    _UNAUTHORIZED = {"ok": False, "message": "未登录或登录态已失效"}
    _BAD_BODY = {"ok": False, "message": "请求体需为 JSON"}

    def _unified(self, result: dict, data_key: Optional[str] = None) -> dict:
        """DeviceService {success,...} 结果 → 统一响应体。

        成功：{"ok": True, "data": {<data_key>: ...}}（data_key 缺省或结果无该键时 data 为空对象）；
        失败：{"ok": False, "message": <服务端原因>, "code": <机器码，仅跨账号占用等场景携带>}。
        """
        if result.get("success"):
            data: dict = {}
            if data_key and data_key in result:
                data[data_key] = result[data_key]
            return {"ok": True, "data": data}
        body = {"ok": False, "message": result.get("message", "操作失败")}
        # 20261108_device-rebind：失败体按需透传机器码（其余失败保持原形状、code 缺省）
        if result.get("code") is not None:
            body["code"] = result["code"]
        return body

    async def handle_bind(self, request):
        """绑定设备接口。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(self._UNAUTHORIZED, status=401)
        try:
            body = await request.json()
        except Exception:
            return self._json(self._BAD_BODY, status=400)

        device_id = body.get("device_id")
        device_name = body.get("device_name")
        # 20261108_device-rebind：仅显式 force:true 时走抢绑（其余按既有绑定流程）
        force = body.get("force") is True
        # 20261118_wakenet-switch AC-132：可选唤醒词——缺省（键不存在）传 None
        # = 不变；空串 = 清空回 NULL（默认词）；携带 = trim 后须命中固化清单
        # （校验在 service，失败走既有 {success:False} → 统一响应体 400 口径，
        # 零新增码）。原 bot_name 字段废止（MultiNet 称呼链移除）。
        wake_word_raw = body.get("wake_word")
        wake_word = (
            wake_word_raw.strip() if isinstance(wake_word_raw, str) else wake_word_raw
        )
        loop = asyncio.get_event_loop()
        result = await loop.run_in_executor(
            None,
            self.device_service.bind_device,
            user_id,
            device_id,
            device_name,
            force,
            wake_word_raw,
        )
        # AC-135：bind 设置/清空唤醒词成功后，对该设备在线连接即时推送
        # type=wake_word 热更新帧（帧不带 URL，设备侧复用 OTA 已存下载根）；
        # 缺省（未携带）不推送。
        if result.get("success") and wake_word_raw is not None:
            await self._push_wake_word_to_live(device_id, wake_word or "")
        return self._json(
            self._unified(result, "device"), status=200 if result["success"] else 400
        )

    async def _push_wake_word_to_live(self, device_id: str, wake_word: str) -> None:
        """对该设备所有在线连接推送唤醒词下行帧（WS 热更新，AC-135）。

        帧形态（20261118_wakenet-switch §1.13 冻结口径）：
        {"type":"wake_word","wake_word":<模型名>,"text":<词展示文本>,
        "session_id":<连接会话 id>}；空串/未设置按 resolve 落默认词（你好小智）；
        **帧不带 URL**——设备侧下载根复用 OTA 已存 wake_model_url 存值。
        发送失败仅告警不上抛（接口响应不受影响，同 send_emote 口径）。
        """

        from core.wake_words import resolve, text_of

        model = resolve(wake_word)
        ws = self.websocket_server
        if ws is None:
            return
        for conn in getattr(ws, "_connections", []):
            if getattr(conn, "device_id", None) != device_id:
                continue
            websocket = getattr(conn, "websocket", None)
            if websocket is None:
                continue
            frame = {
                "type": "wake_word",
                "wake_word": model,
                "text": text_of(model) or "",
            }
            session_id = getattr(conn, "session_id", None)
            if session_id:
                frame["session_id"] = session_id
            try:
                await websocket.send(json.dumps(frame, ensure_ascii=False))
            except Exception as e:
                self.logger.bind(tag=TAG).warning(f"推送唤醒词热更新帧失败: {e}")

    async def handle_update(self, request):
        """修改设备信息（设备名 / 唤醒词，20261117 设备编辑需求；20261118_wakenet-switch 称呼改唤醒词）。

        body: {"device_id": str, "device_name"?: str, "wake_word"?: str}
        - 字段语义（缺省=不改 / 空串清空唤醒词回默认 / 名称非空）由 DeviceService.update_device 统一归一。
        - 成功且**携带 wake_word** 时，对该设备在线连接推唤醒词热更新帧（同 bind 口径，AC-135）：
          在线设备即时生效、离线设备下次 OTA/启动兜底；推送失败不影响更新响应。
        - 统一响应体 {"ok":true,"data":{"device":...}} / {"ok":false,"message"}（F-CHA-02 口径）。
        """
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(self._UNAUTHORIZED, status=401)
        try:
            body = await request.json()
        except Exception:
            return self._json(self._BAD_BODY, status=400)
        if not isinstance(body, dict):
            return self._json(self._BAD_BODY, status=400)

        device_id = body.get("device_id")
        # 区分「缺省不改」与「携带空串清空」：用键是否存在判断，不把 None 当清空
        device_name = body.get("device_name") if "device_name" in body else None
        wake_word_raw = body.get("wake_word") if "wake_word" in body else None
        wake_word = (
            wake_word_raw.strip() if isinstance(wake_word_raw, str) else wake_word_raw
        )
        loop = asyncio.get_event_loop()
        result = await loop.run_in_executor(
            None,
            self.device_service.update_device,
            user_id,
            device_id,
            device_name,
            wake_word,
        )
        if result.get("success") and wake_word_raw is not None:
            await self._push_wake_word_to_live(str(device_id), wake_word or "")
        return self._json(
            self._unified(result, "device"), status=200 if result["success"] else 400
        )

    async def handle_list(self, request):
        """列出当前用户绑定的设备（设备状态由 WebSocket 实时连接推导）。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(self._UNAUTHORIZED, status=401)
        # 读取当前在线的设备ID集合（无 WebSocket 服务时为空）
        online_ids = set()
        if self.websocket_server is not None:
            try:
                online_ids = await self.websocket_server.get_online_device_ids()
            except Exception:
                online_ids = set()
        loop = asyncio.get_event_loop()
        result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, online_ids
        )
        return self._json(
            self._unified(result, "devices"), status=200 if result["success"] else 500
        )

    async def handle_unbind(self, request):
        """解绑设备接口。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(self._UNAUTHORIZED, status=401)
        device_id = request.match_info.get("device_id", "")
        loop = asyncio.get_event_loop()
        result = await loop.run_in_executor(
            None, self.device_service.unbind_device, user_id, device_id
        )
        return self._json(
            self._unified(result), status=200 if result["success"] else 400
        )

    async def handle_set_default(self, request):
        """设置默认设备接口（切换当前设备）。"""
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(self._UNAUTHORIZED, status=401)
        try:
            body = await request.json()
        except Exception:
            return self._json(self._BAD_BODY, status=400)

        device_id = body.get("device_id")
        loop = asyncio.get_event_loop()
        result = await loop.run_in_executor(
            None, self.device_service.set_default_device, user_id, device_id
        )
        # AC-41（T33）：切换成功后向绑定用户的全部 app 连接恰推 1 帧新默认设备的
        # state 快照——snapshot_state 语义单点 = 每次调用恰推一帧、未绑定设备不推、
        # 载荷只带已知事实；失败路径零推送，响应体与状态码零变更。
        # （moecat_home_forward 只依赖 core.user.database/models，顶层 import 无环。）
        if result.get("success"):
            await snapshot_state(device_id)
        return self._json(
            self._unified(result), status=200 if result["success"] else 400
        )

    async def handle_update_role(self, request):
        """更新设备的角色信息（角色名 / 角色描述）。

        body: {"device_id": str, "role_name": str|null, "role_description": str|null}
        仅传入的字段会被更新；设备在线时热更新其当前会话的系统提示词（人设）。
        """
        user_id = self._current_user_id(request)
        if not user_id:
            return self._json(
                {"success": False, "message": "未登录或登录态已失效"}, status=401
            )
        try:
            body = await request.json()
        except Exception:
            return self._json({"success": False, "message": "请求体需为 JSON"}, status=400)

        device_id = (body.get("device_id") or "").strip()
        role_name = body.get("role_name")
        role_description = body.get("role_description")
        if not device_id:
            return self._json({"success": False, "message": "设备ID不能为空"}, status=400)

        loop = asyncio.get_event_loop()
        result = await loop.run_in_executor(
            None,
            self.device_service.update_device_role,
            user_id,
            device_id,
            role_name,
            role_description,
        )
        if not result["success"]:
            return self._json(result, status=400)

        # 设备在线时，将最新角色描述热更新到其当前会话（人设即时生效，无需重连）
        device = result.get("device") or {}
        self._push_role_to_live(device_id, device.get("role_description"))
        return self._json(result, status=200)

    def _push_role_to_live(self, device_id: str, role_description) -> None:
        """将角色描述热更新到该设备的所有在线连接。"""
        ws = self.websocket_server
        if ws is None:
            return
        for conn in getattr(ws, "_connections", []):
            if getattr(conn, "device_id", None) == device_id and hasattr(
                conn, "apply_device_role"
            ):
                try:
                    conn.apply_device_role(role_description or "")
                except Exception as e:
                    self.logger.bind(tag=TAG).warning(f"热更新设备角色失败: {e}")
