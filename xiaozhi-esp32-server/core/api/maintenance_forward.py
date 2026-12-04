# -*- coding: utf-8 -*-
"""设备维护命令上行帧受理与 App 推送转发（20261202_device-info-align 第二轮）。

上行帧（ota_trigger_result / ota_progress / ota_result / factory_reset_result）经
textMessageHandlerRegistry 分发到本模块：
① 唤醒等待中的命令 future（accepted / rejected / failed → 结果）；
② 维护内存升级状态机（瞬态，零 DDL）；
③ 经 moecat_app 机制层 `ota` 推送事件转发给设备绑定用户。
"""
import asyncio
from typing import Any, Dict, Optional

from core.api.moecat_home_forward import push_to_bound_users

TAG = __name__

# device_id → asyncio.Future（命令受理等待）；同设备同时最多一条命令在途
_pending: Dict[str, asyncio.Future] = {}
# device_id → 升级状态（idle/triggered/downloading/verifying/writing/success/failed/no_update）
_upgrade_status: Dict[str, str] = {}


def register_pending(device_id: str, future: asyncio.Future) -> None:
    """登记一条命令等待 future（调用方负责超时清理）。"""
    _pending[device_id] = future


def clear_pending(device_id: str, future: Optional[asyncio.Future] = None) -> None:
    """清理命令等待 future（身份比对防误删后到命令）。"""
    if _pending.get(device_id) is future or future is None:
        _pending.pop(device_id, None)


def get_upgrade_status(device_id: str) -> str:
    return _upgrade_status.get(device_id, "idle")


def set_upgrade_status(device_id: str, status: str) -> None:
    _upgrade_status[device_id] = status


def resolve_pending(device_id: str, status: str) -> None:
    """把设备应答送给等待中的 HTTP 处理器（accepted/rejected/failed）。"""
    future = _pending.get(device_id)
    if future is not None and not future.done():
        future.set_result(status)


async def handle_uplink(device_id: str, msg_type: str, payload: Dict[str, Any]) -> None:
    """单帧上行受理：唤醒等待 → 状态推进 → App 推送（旁路，推送失败不阻断）。"""
    if not device_id:
        return
    status = str(payload.get("status", ""))
    if msg_type in ("ota_trigger_result", "factory_reset_result"):
        if status:
            resolve_pending(device_id, status)
        if msg_type == "ota_trigger_result" and status == "rejected":
            set_upgrade_status(device_id, "idle")
    elif msg_type == "ota_progress":
        stage = str(payload.get("stage", ""))
        if stage in ("downloading", "verifying", "writing"):
            set_upgrade_status(device_id, stage)
    elif msg_type == "ota_result":
        if status in ("success", "failed", "no_update"):
            set_upgrade_status(device_id, "idle" if status == "no_update" else status)

    kind = "factory_reset" if msg_type == "factory_reset_result" else "upgrade"
    push_status = status or get_upgrade_status(device_id)
    d: Dict[str, Any] = {
        "device_id": device_id,
        "kind": kind,
        "status": push_status,
    }
    for key in ("stage", "progress", "reason", "from_version", "to_version"):
        if key in payload:
            d[key] = payload[key]
    try:
        await push_to_bound_users(device_id, "ota", d)
    except Exception:
        # 推送为旁路：失败不影响已受理命令与设备侧升级流程
        pass
