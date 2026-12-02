# -*- coding: utf-8 -*-
"""时钟主题包解析单测（20261108 裁定：索引文件真源）。

覆盖：
  · AC-20 normal 包恒取默认主题（任意日期返回同一主题）
  · AC-21 week 包按星期三级优先级（节假日 > 星期 > 默认）
  · AC-22 解析按 package_type 分支（normal 不看 weekday；list 字段由 IT-13 server 段端到端守护）

解析函数 resolve_today_theme_idx 为纯函数，不连库表（models 保留但运行期不读）。
"""
import datetime

import pytest

from core.utils.clock_package import resolve_today_theme_idx

BASE_PACKAGES = [
    {
        "id": "cat-wednesday-only",
        "name": "周三单主题",
        "package_type": "normal",
        "default_theme_id": "wednesday",
    },
    {
        "id": "cat-week-7d",
        "name": "猫娘七天",
        "package_type": "week",
        "default_theme_id": "monday",
        "weekdays": {
            "1": "monday",
            "2": "tuesday",
            "3": "wednesday",
            "4": "thursday",
            "5": "friday",
            "6": "saturday",
            "7": "sunday",
        },
    },
]


def test_ac20_normal_constant():
    """AC-20：normal 包任意日期恒取默认主题。"""
    pkg = next(p for p in BASE_PACKAGES if p["id"] == "cat-wednesday-only")
    for d in (
        datetime.date(2026, 11, 8),
        datetime.date(2026, 1, 1),
        datetime.date(2026, 12, 31),
    ):
        r = resolve_today_theme_idx([pkg], pkg["id"], d)
        assert r.ok is True
        assert r.code == "OK"
        assert r.theme_id == "wednesday"


def test_ac21_week_weekday_branch():
    """AC-21：week 包按星期返回对应主题。"""
    pkg = next(p for p in BASE_PACKAGES if p["id"] == "cat-week-7d")
    # 2026-11-09 周一 → monday
    r = resolve_today_theme_idx([pkg], pkg["id"], datetime.date(2026, 11, 9))
    assert r.ok and r.theme_id == "monday"
    # 2026-11-15 周日 → sunday
    r = resolve_today_theme_idx([pkg], pkg["id"], datetime.date(2026, 11, 15))
    assert r.ok and r.theme_id == "sunday"


def test_ac21_week_holiday_priority():
    """AC-21 三级优先级：节假日 > 星期 > 默认。"""
    pkg = {
        "id": "cat-week-7d",
        "package_type": "week",
        "default_theme_id": "monday",
        "weekdays": {"1": "monday", "2": "tuesday"},
        "holidays": [
            {"month_day": "11-09", "theme_id": "festival", "holiday_year": None}
        ],
    }
    # 2026-11-09 周一，但命中节假日 → festival 优先于 weekday=monday
    r = resolve_today_theme_idx([pkg], pkg["id"], datetime.date(2026, 11, 9))
    assert r.ok and r.theme_id == "festival"


def test_ac21_week_fallback_default():
    """AC-21：week 包星期未覆盖时回默认。"""
    pkg = {
        "id": "cat-week-7d",
        "package_type": "week",
        "default_theme_id": "monday",
        "weekdays": {"1": "monday"},  # 仅周一有覆盖
    }
    # 周二不在 weekdays → 回默认 monday
    r = resolve_today_theme_idx([pkg], pkg["id"], datetime.date(2026, 11, 10))
    assert r.ok and r.theme_id == "monday"


def test_ac22_package_type_branch():
    """AC-22：解析按 package_type 分支——normal 即便带 weekdays 也忽略，恒默认。"""
    pkg = {
        "id": "normal-with-extra",
        "package_type": "normal",
        "default_theme_id": "x",
        "weekdays": {"1": "y"},  # 不应被读取
    }
    r = resolve_today_theme_idx([pkg], pkg["id"], datetime.date(2026, 11, 9))  # 周一
    assert r.ok and r.theme_id == "x"


def test_ac22_unknown_package():
    """AC-22 兜底：包不存在返回 PACKAGE_DISABLED，不静默按 week 处理。"""
    r = resolve_today_theme_idx(BASE_PACKAGES, "not-exist", datetime.date(2026, 11, 9))
    assert r.ok is False
    assert r.code == "PACKAGE_DISABLED"
