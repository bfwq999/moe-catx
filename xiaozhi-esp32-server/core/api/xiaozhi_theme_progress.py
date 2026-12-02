# -*- coding: utf-8 -*-
"""xiaozhi_theme_progress 报文受理（20261106_dh-expr-pack-ui · AC-93 / IT-11）。

设备在主题包下载期间经既有 WS 上行通道周期上报进度（xiaozhi-esp32-embedded2-api
§1.3.x）：校验设备绑定用户 + 主题登记项 → 写 ``t_user_theme.download_progress``
（该用户行；无行仅记日志不建行）→ ``progress=100`` 或 ``status="failed"`` 终态清空。
非法载荷 / 未登记主题 / 非 JSON 由消息处理链路保证不中断连接：本模块只告警丢弃。
"""
import asyncio
import os
from typing import Any, Dict

from config.logger import setup_logging
from core.api.xiaozhi_handler import find_theme_entry, load_theme_entries
from core.user.database import get_session
from core.user.models import Device, UserTheme

TAG = __name__
_LOGGER = setup_logging()

# 终态语义：progress==100 成功送达；status=="failed" 设备侧失败终态。两者均清空进度。
SUCCESS_PROGRESS = 100
FAILED_STATUS = "failed"


def _sync_bound_user_ids(device_id: str) -> list:
    """查询设备在 t_devices 中的绑定用户 id 列表（失败返回空列表，不抛出）。"""
    try:
        with get_session() as session:
            rows = (
                session.query(Device.user_id)
                .filter(Device.device_id == device_id)
                .all()
            )
            return [r[0] for r in rows]
    except Exception as exc:
        _LOGGER.bind(tag=TAG).warning(f"查询设备绑定用户失败: {type(exc).__name__}")
        return []


def _sync_write_progress(user_ids: list, theme_id: str, progress) -> int:
    """写匹配行（用户 ∈ 绑定用户 且 theme_id == 当前应用主题）的 download_progress。

    仅更新已存在行（无行仅由调用方记日志，不建行）；``progress=None`` 表示终态清空。
    返回更新行数；写库失败按 0 处理（仅由调用方告警，不影响连接）。
    """
    updated = 0
    if not user_ids:
        return 0
    try:
        with get_session() as session:
            rows = (
                session.query(UserTheme)
                .filter(UserTheme.user_id.in_(user_ids))
                .filter(UserTheme.theme_id == theme_id)
                .all()
            )
            for row in rows:
                row.download_progress = progress
                updated += 1
            session.commit()
    except Exception as exc:
        _LOGGER.bind(tag=TAG).warning(f"写入主题下载进度失败: {type(exc).__name__}")
        return 0
    return updated


async def handle_xiaozhi_theme_progress(conn, msg_json: Dict[str, Any]) -> None:
    """受理设备主题包下载进度上报（AC-93）。

    载荷：``{"type":"xiaozhi_theme_progress","theme_id":<id>,"progress":0~100,
    "status":"downloading"(缺省)|"failed"}``。成功补发 ``progress=100``；失败发
    ``status:"failed"``（终态载荷）。节流由设备侧负责（10% 或 ≥1s，先到者为准）。
    """
    try:
        theme_id = msg_json.get("theme_id")
        progress = msg_json.get("progress")
        status = msg_json.get("status") or "downloading"

        # ── 载荷校验：非法即告警丢弃（不中断连接，AC-93 失败语义）──
        if not isinstance(theme_id, str) or not theme_id:
            _LOGGER.bind(tag=TAG).warning("主题进度上报缺少合法 theme_id，丢弃")
            return
        if status not in ("downloading", "failed"):
            _LOGGER.bind(tag=TAG).warning(f"主题进度上报未知 status={status!r}，丢弃")
            return
        if status != FAILED_STATUS:
            if not isinstance(progress, int) or isinstance(progress, bool) or not (
                0 <= progress <= SUCCESS_PROGRESS
            ):
                _LOGGER.bind(tag=TAG).warning("主题进度上报 progress 非 0~100 整数，丢弃")
                return

        # ── 主题登记校验：未登记主题忽略 ──
        xiaozhi_dir = os.path.join(os.getcwd(), "data", "xiaozhi")
        if find_theme_entry(load_theme_entries(xiaozhi_dir), theme_id) is None:
            _LOGGER.bind(tag=TAG).warning(f"主题进度上报未登记主题 theme_id={theme_id}，忽略")
            return

        device_id = getattr(conn, "device_id", None)
        if not device_id:
            _LOGGER.bind(tag=TAG).warning("主题进度上报连接缺少 device_id，忽略")
            return

        user_ids = await asyncio.to_thread(_sync_bound_user_ids, device_id)
        # 终态判定：失败载荷即终态；成功路径 progress==100 即终态（写值清空 → NULL）
        terminal = status == FAILED_STATUS or progress == SUCCESS_PROGRESS
        write_value = None if terminal else progress
        updated = await asyncio.to_thread(_sync_write_progress, user_ids, theme_id, write_value)

        if updated == 0:
            # 无行（用户未应用过主题）或非当前应用主题 → 仅记日志不建行、不报错
            _LOGGER.bind(tag=TAG).info(
                f"主题进度上报无匹配行（未应用或非当前应用主题）: device_id={device_id}, theme_id={theme_id}"
            )
            return
        _LOGGER.bind(tag=TAG).info(
            f"主题下载进度已更新: theme_id={theme_id}, progress={write_value}, rows={updated}"
        )
    except Exception as exc:
        # 任何异常只告警，绝不中断设备连接（受理链路安全兜底）
        _LOGGER.bind(tag=TAG).warning(f"主题进度受理异常: {type(exc).__name__}")
