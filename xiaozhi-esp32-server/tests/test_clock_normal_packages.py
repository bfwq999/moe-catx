# -*- coding: utf-8 -*-
"""正式 normal 包实例交付测试（20261112_watch-align-themes）。

覆盖：
  · AC-26：/clock/list 数据真源含「经典款」「极简款」2 个正式 normal 包，
    default_theme_id 指向真实存在且合法的主题目录
  · AC-27：应用 normal 包恒解析其 default_theme_id（复用既有 normal 分支）；
    应用 cat-week-7d 按星期解析

数据侧：直接读取仓库真实 data/clock/index.json（运行期真源，git 跟踪）与磁盘文件；
解析侧复用 core.utils.clock_package.resolve_today_theme_idx 纯函数（不连库表）。
"""
import datetime
import json
import os

from core.utils.clock_package import resolve_today_theme_idx

CLOCK_DIR = os.path.join(os.path.dirname(__file__), "..", "data", "clock")

# 经典款/极简款 预期口径（CHK-2 拍板：default_theme_id 取视觉差异化的 monday / sunday 主题）
EXPECTED_NORMAL_PACKAGES = {
    "cat-classic": {"name": "经典款", "default_theme_id": "monday"},
    "cat-minimal": {"name": "极简款", "default_theme_id": "sunday"},
}


def _load_index() -> dict:
    with open(os.path.join(CLOCK_DIR, "index.json"), encoding="utf-8") as f:
        return json.load(f)


def _theme_dir_of(index: dict, theme_id: str) -> str:
    for c in index["clocks"]:
        if c["id"] == theme_id:
            return os.path.join(CLOCK_DIR, c["path"])
    raise AssertionError(f"index.json 无主题 id: {theme_id}")


def test_ac26_normal_packages_registered_with_real_containers():
    """AC-26：两个正式 normal 包已注册，且被引主题容器真实存在（clock.bin 合法可下）。"""
    index = _load_index()
    packages = {p["id"]: p for p in index["packages"]}
    for pkg_id, expect in EXPECTED_NORMAL_PACKAGES.items():
        assert pkg_id in packages, f"缺少正式 normal 包: {pkg_id}"
        pkg = packages[pkg_id]
        assert pkg["package_type"] == "normal"
        assert pkg["name"] == expect["name"]
        assert pkg["default_theme_id"] == expect["default_theme_id"]
        # 被引主题目录存在且含合法容器
        theme_dir = _theme_dir_of(index, pkg["default_theme_id"])
        assert os.path.isfile(os.path.join(theme_dir, "clock.bin")), theme_dir
        assert os.path.isfile(os.path.join(theme_dir, "manifest.json")), theme_dir
        # 包目录含封面（列表页呈现用）
        pkg_dir = os.path.join(CLOCK_DIR, pkg_id)
        assert os.path.isfile(os.path.join(pkg_dir, "cover.jpg")), pkg_dir
    # 与既有 week 包并存、weekdays 映射齐备（CHK-3 星期表盘成套核对）
    week = packages["cat-week-7d"]
    assert week["package_type"] == "week"
    assert set(week["weekdays"].keys()) == {"1", "2", "3", "4", "5", "6", "7"}


def test_ac27_apply_normal_package_resolves_default_theme():
    """AC-27：应用 normal 包 → 任意日期恒解析其 default_theme_id（AC-20 同口径）。"""
    index = _load_index()
    packages = index["packages"]
    for pkg_id, expect in EXPECTED_NORMAL_PACKAGES.items():
        pkg = next(p for p in packages if p["id"] == pkg_id)
        for d in (datetime.date(2026, 11, 9), datetime.date(2026, 11, 11), datetime.date(2026, 11, 14)):
            r = resolve_today_theme_idx([pkg], pkg["id"], d)  # 跨星期一/三/六任意日期恒默认
            assert r.ok and r.theme_id == expect["default_theme_id"], (pkg_id, d, r)


def test_ac27_apply_week_package_resolves_by_weekday():
    """AC-27：应用 cat-week-7d → 按星期解析（AC-21 口径；无节假日槽位时星期命中）。"""
    index = _load_index()
    week = next(p for p in index["packages"] if p["id"] == "cat-week-7d")
    r = resolve_today_theme_idx([week], week["id"], datetime.date(2026, 11, 11))  # 周三
    assert r.ok and r.theme_id == "wednesday"
    r = resolve_today_theme_idx([week], week["id"], datetime.date(2026, 11, 15))  # 周日
    assert r.ok and r.theme_id == "sunday"
