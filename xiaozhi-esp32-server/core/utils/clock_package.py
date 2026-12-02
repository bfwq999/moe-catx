# -*- coding: utf-8 -*-
"""今日主题解析与主题包引用完整性（clock-theme，T-22 / T-23）。

规格来源：specs/specs/clock-theme/specify/data-model.md §5.4 / §5.6
          specs/specs/clock-theme/specify/xiaozhi-server-api.md §1.4

要点：
  · **判定权在服务端**：设备只取回解析结果，不在本地做星期 / 节假日判断；
  · 三级优先级自上而下**命中即止**：节假日 > 星期 > 默认；
  · 解析本身**不写库**（下发成功才回写 t_devices.current_clock_id）；
  · 均不命中时返回明确错误码，设备侧按 AC-17 保持当前主题不变、仅记一次失败。

本模块只依赖 SQLAlchemy 会话，可在临时 SQLite 上直接单测。
"""

import datetime
from typing import NamedTuple, Optional

from sqlalchemy import or_, select

from core.user.models import (
    ClockPackage,
    ClockPackageTheme,
    ClockTheme,
)

# 解析结果错误码（移动端 ClockPushResponse.code 与设备侧共用）
CODE_OK = "OK"
CODE_NO_PACKAGE = "NO_PACKAGE"            # 未绑定包
CODE_PACKAGE_DISABLED = "PACKAGE_DISABLED"  # 包不存在或已停用
CODE_NO_THEME = "NO_THEME"                # 包内无可用主题（含三类槽位全停用 / 缺失）


class TodayTheme(NamedTuple):
    """今日主题解析结果。"""

    ok: bool
    code: str
    theme_id: Optional[str]
    bin_path: Optional[str]


def _enabled_theme(session, theme_id):
    """取启用中的主题；不存在或已停用返回 None（解析时视为未命中，继续降级）。"""
    if not theme_id:
        return None
    row = session.get(ClockTheme, theme_id)
    if row is None or not row.enabled:
        return None
    return row


def _candidate_themes(session, rows):
    """按裁决序依次取第一个「存在且启用」的主题。"""
    for row in rows:
        theme = _enabled_theme(session, row.theme_id)
        if theme is not None:
            return theme
    return None


def resolve_today_theme(session, package_id, date: Optional[datetime.date] = None) -> TodayTheme:
    """〔已废弃 · 20261108 裁定：库表口径〕解析设备当日应展示的时钟主题。

    Args:
        session: SQLAlchemy 会话
        package_id: 设备绑定的主题包 id（t_devices.current_clock_package_id）
        date: 设备本地日期；缺省按服务端当日

    Returns:
        TodayTheme(ok, code, theme_id, bin_path)
    """
    if not package_id:
        return TodayTheme(False, CODE_NO_PACKAGE, None, None)

    package = session.get(ClockPackage, package_id)
    if package is None or not package.enabled:
        return TodayTheme(False, CODE_PACKAGE_DISABLED, None, None)

    day = date or datetime.date.today()
    month_day = day.strftime("%m-%d")
    iso_weekday = day.isoweekday()   # 1=周一 … 7=周日

    # ① 节假日：当月日命中且（通配或具体当年）；
    #    多条命中时「有具体年份者优先」，其次 sort_order 升序、再其次 id 升序
    holiday_rows = session.execute(
        select(ClockPackageTheme).where(
            ClockPackageTheme.package_id == package_id,
            ClockPackageTheme.slot_type == "holiday",
            ClockPackageTheme.month_day == month_day,
            or_(
                ClockPackageTheme.holiday_year.is_(None),
                ClockPackageTheme.holiday_year == day.year,
            ),
        )
    ).scalars().all()
    holiday_rows.sort(key=lambda r: (0 if r.holiday_year is not None else 1, r.sort_order, r.id))
    theme = _candidate_themes(session, holiday_rows)
    if theme is not None:
        return TodayTheme(True, CODE_OK, theme.id, theme.bin_path)

    # ② 星期
    weekday_rows = session.execute(
        select(ClockPackageTheme).where(
            ClockPackageTheme.package_id == package_id,
            ClockPackageTheme.slot_type == "weekday",
            ClockPackageTheme.weekday == iso_weekday,
        )
    ).scalars().all()
    weekday_rows.sort(key=lambda r: (r.sort_order, r.id))
    theme = _candidate_themes(session, weekday_rows)
    if theme is not None:
        return TodayTheme(True, CODE_OK, theme.id, theme.bin_path)

    # ③ 默认（包表 default_theme_id）
    theme = _enabled_theme(session, package.default_theme_id)
    if theme is not None:
        return TodayTheme(True, CODE_OK, theme.id, theme.bin_path)

    # ④ 均不命中
    return TodayTheme(False, CODE_NO_THEME, None, None)


def resolve_today_theme_idx(packages: list, package_id: str, date: Optional[datetime.date] = None) -> TodayTheme:
    """〔20261108 裁定 · 真源回归索引文件〕按 `data/clock/index.json` 的 `packages[]` 解析今日主题。

    不依赖库表（models 保留但运行期不读）。判定权在服务端；三级优先级命中即止：
    节假日 > 星期 > 默认；`package_type=="week"` 走 `weekdays`/`holidays` 内嵌分支，
    `"normal"`（或字段缺失）恒取 `default_theme_id`。

    Args:
        packages: index.json 的 packages 数组（list[dict]）
        package_id: 设备绑定的主题包 id
        date: 设备本地日期；缺省按服务端当日

    Returns:
        TodayTheme(ok, code, theme_id, bin_path=None)；bin_path 交由调用方按 index/clocks 推导
    """
    if not package_id:
        return TodayTheme(False, CODE_NO_PACKAGE, None, None)
    pkg = next((p for p in (packages or []) if p.get("id") == package_id), None)
    if pkg is None:
        return TodayTheme(False, CODE_PACKAGE_DISABLED, None, None)
    if pkg.get("enabled", True) is False:
        return TodayTheme(False, CODE_PACKAGE_DISABLED, None, None)

    pkg_type = pkg.get("package_type", "normal")
    day = date or datetime.date.today()
    month_day = day.strftime("%m-%d")
    iso_weekday = day.isoweekday()

    if pkg_type == "week":
        # ① 节假日（内嵌 holidays，可选，当月日命中且通配或当年）
        holidays = pkg.get("holidays") or []
        hol_hit = [
            h for h in holidays
            if h.get("month_day") == month_day
            and (h.get("holiday_year") is None or h.get("holiday_year") == day.year)
        ]
        hol_hit.sort(key=lambda h: (0 if h.get("holiday_year") is not None else 1, h.get("sort_order", 0)))
        if hol_hit:
            return TodayTheme(True, CODE_OK, hol_hit[0].get("theme_id"), None)
        # ② 星期（weekdays 字典，键 "1".."7"）
        weekdays = pkg.get("weekdays") or {}
        weekday_theme = weekdays.get(str(iso_weekday))
        if weekday_theme:
            return TodayTheme(True, CODE_OK, weekday_theme, None)

    # ③ 默认（normal 包与 week 包兜底均走此）
    default_id = pkg.get("default_theme_id")
    if default_id:
        return TodayTheme(True, CODE_OK, default_id, None)

    return TodayTheme(False, CODE_NO_THEME, None, None)


def download_url(base_url: str, theme_id: str) -> str:
    """今日主题的下载地址（设备下载的是单个 CLKP 容器，id 为**主题 id**）。"""
    return f"{base_url}/xiaozhi/clock/download/{theme_id}"


def delete_theme(session, theme_id: str) -> tuple:
    """删除时钟主题；被任一包引用时拒绝物理删除（引用完整性，§5.4 规则 2）。

    Returns:
        (ok: bool, code: str, message: str)
    """
    theme = session.get(ClockTheme, theme_id)
    if theme is None:
        return False, "NOT_FOUND", f"时钟主题 '{theme_id}' 不存在"

    used_by = session.execute(
        select(ClockPackageTheme).where(ClockPackageTheme.theme_id == theme_id)
    ).scalars().all()
    if used_by:
        packages = sorted({row.package_id for row in used_by})
        return (
            False,
            "THEME_IN_USE",
            f"时钟主题 '{theme_id}' 仍被主题包引用（{', '.join(packages)}），"
            f"请先解除映射或改用停用（enabled=0）",
        )

    session.delete(theme)
    session.flush()
    return True, "OK", f"已删除时钟主题 '{theme_id}'"


def disable_theme(session, theme_id: str) -> tuple:
    """停用时钟主题（下线走 enabled=0，不物理删除）。"""
    theme = session.get(ClockTheme, theme_id)
    if theme is None:
        return False, "NOT_FOUND", f"时钟主题 '{theme_id}' 不存在"
    theme.enabled = False
    session.flush()
    return True, "OK", f"已停用时钟主题 '{theme_id}'（解析时视为未命中，降级到下一级）"
