# -*- coding: utf-8 -*-
"""设备当前主题判定（20261116_standard-emotion-set · T38-7 / server-api §1.12 / DEC-5）。

连接级「设备当前主题」唯一判定实现点（§1.11 渲染 / §1.2 下发解析共用）：

  1. 设备上报为准 —— 连接态内存属性 ``conn.device_theme_id``（经索引校验，
     未登记主题不采纳、不入本属性；本模块判定时再校验一次，防索引变化）；
  2. 回退 ``t_user_theme`` —— 设备所属用户的当前应用主题记录；
  3. 仍无 → ``None`` —— 调用方渲染空段、不下发主题表情（不得臆造）。

索引读取复用 ``core/api/xiaozhi_handler.load_theme_entries``（与清单/下发/进度
受理同一份索引口径）；DB 访问沿工程既有 ``core/user/database.get_session``
会话范式（不自造连接）；查库失败按无记录降级（仅告警，不抛出）。
"""
import os
from typing import Optional

from config.logger import setup_logging
from core.api.xiaozhi_handler import find_theme_entry, load_theme_entries
from core.user.database import get_session
from core.user.models import Device, UserTheme
from core.utils.expression_catalog import get_theme_cards

TAG = __name__
_LOGGER = setup_logging()


def _xiaozhi_dir() -> str:
    """主题仓库目录（与 xiaozhi_handler / xiaozhi_theme_progress 同口径：cwd 定位）。"""
    return os.path.join(os.getcwd(), "data", "xiaozhi")


def get_reported_theme_id(conn) -> Optional[str]:
    """读连接上报的当前主题标识（连接态内存属性 ``conn.device_theme_id``）。

    未上报 / 空串 / 非串 → ``None``；不校验登记（校验由 validate_theme_id 承担）。
    """
    value = getattr(conn, "device_theme_id", None)
    if isinstance(value, str) and value:
        return value
    return None


def validate_theme_id(theme_id) -> Optional[str]:
    """经主题索引校验 theme_id 登记存在性。

    已登记 → 原样返回 theme_id；非串 / 空 / 未登记 → ``None``（不采纳）。
    """
    if not isinstance(theme_id, str) or not theme_id:
        return None
    entry = find_theme_entry(load_theme_entries(_xiaozhi_dir()), theme_id)
    return theme_id if entry is not None else None


def _sync_user_theme_id(device_id: str) -> Optional[str]:
    """设备 → 所属用户 → ``t_user_theme`` 当前应用主题（单点同步查询）。

    设备未绑定 / 用户无主题行 → ``None``；查库失败仅告警降级为无记录（不抛出，
    与 xiaozhi_handler._sync_get_user_theme 读侧降级同口径）。
    """
    try:
        with get_session() as session:
            device = (
                session.query(Device)
                .filter(Device.device_id == device_id)
                .first()
            )
            if device is None or device.user_id is None:
                return None
            row = (
                session.query(UserTheme)
                .filter(UserTheme.user_id == device.user_id)
                .one_or_none()
            )
            return row.theme_id if row is not None else None
    except Exception as exc:
        _LOGGER.bind(tag=TAG).warning(f"读取设备所属用户当前主题失败: {type(exc).__name__}")
        return None


def get_user_theme_id(conn) -> Optional[str]:
    """回退口径：设备 → 所属用户 → ``t_user_theme`` 主题记录。

    设备缺失 / 查不到用户 / 无记录 → ``None``。
    """
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        return None
    return _sync_user_theme_id(device_id)


def get_current_theme_id(conn) -> Optional[str]:
    """判定连接的设备当前主题（§1.12 口径，唯一实现点）。

    上报值（经索引校验）→ 用户 ``t_user_theme`` 回退 → ``None``。
    上报值未登记（含索引变化后摘除）视为无效，继续走用户回退。
    """
    reported = get_reported_theme_id(conn)
    if reported is not None:
        validated = validate_theme_id(reported)
        if validated is not None:
            return validated
    return get_user_theme_id(conn)


def get_current_theme_cards(conn) -> list:
    """当前主题索引条目的 ``cards[]``（§1.11 渲染与 §1.2 下发解析共用来源）。

    无主题 / 条目无卡 → ``[]``（渲染空段、不下发主题表情）。
    """
    theme_id = get_current_theme_id(conn)
    if not theme_id:
        return []
    entry = find_theme_entry(load_theme_entries(_xiaozhi_dir()), theme_id)
    return get_theme_cards(entry)
