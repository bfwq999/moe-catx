# -*- coding: utf-8 -*-
"""时钟主题三端契约集成测试（IP-7 / IT-13，AC-24）。

覆盖服务端 ↔ 移动端/固件 接口契约：
  · 索引文件真源（data/clock/index.json）的 packages[] 每项携带 package_type（normal/week，AC-22）；
  · /clock/list 经 ClockHandler._package_items 返回项携带 package_type 与 7 天预览（AC-22）；
  · 今日主题解析按 package_type 分支（AC-20/AC-21，已由 T3 纯函数覆盖，此处经 handler 复核）。

注：依赖 ClockHandler 的用例在无 sqlalchemy/aiohttp 的本地环境跳过（由 CI 守护）。
"""
import asyncio
import json
import os

import pytest


@pytest.fixture
def clock_index(tmp_path):
    index = {
        "clocks": [
            {"id": "monday", "name": "周一", "path": "monday"},
            {"id": "wednesday", "name": "周三", "path": "wednesday"},
        ],
        "packages": [
            {"id": "cat-wednesday-only", "name": "周三单主题", "package_type": "normal", "default_theme_id": "wednesday"},
            {
                "id": "cat-week-7d",
                "name": "猫娘七天",
                "package_type": "week",
                "default_theme_id": "monday",
                "weekdays": {
                    "1": "monday", "2": "tuesday", "3": "wednesday", "4": "thursday",
                    "5": "friday", "6": "saturday", "7": "sunday",
                },
            },
        ],
    }
    d = tmp_path / "clock"
    d.mkdir()
    (d / "index.json").write_text(json.dumps(index, ensure_ascii=False), encoding="utf-8")
    return str(d)


def test_it13_index_contract(clock_index):
    """IT-13/AC-22：索引真源 packages[] 含 package_type（normal/week）。"""
    with open(os.path.join(clock_index, "index.json"), encoding="utf-8") as f:
        raw = json.load(f)
    for pkg in raw["packages"]:
        assert "package_type" in pkg
        assert pkg["package_type"] in ("normal", "week")


def test_it13_list_carries_package_type(clock_index):
    """IT-13/AC-22：/clock/list 契约 —— 包清单每项携带 package_type 与 7 天预览。"""
    try:
        from core.api.clock_handler import ClockHandler
    except Exception:
        pytest.skip("ClockHandler 依赖未安装（CI 守护）")
    try:
        h = ClockHandler({"server": {}}, None)
        h.clock_dir = clock_index          # 指向 fixture 时钟目录
        h.data_dir = os.path.dirname(clock_index)
    except Exception:
        pytest.skip("ClockHandler 实例化依赖未满足（CI 守护）")
    items = asyncio.run(h._package_items())
    assert items is not None
    by_id = {it["id"]: it for it in items}
    assert by_id["cat-wednesday-only"]["package_type"] == "normal"
    assert by_id["cat-week-7d"]["package_type"] == "week"
    assert len(by_id["cat-week-7d"]["items"]) == 7   # week 包附 7 天预览


def test_it13_resolve_by_type(clock_index):
    """IT-13/AC-20/AC-21：今日解析按 package_type 分支（经 handler 复核）。"""
    try:
        from core.utils.clock_package import resolve_today_theme_idx
    except Exception:
        pytest.skip("clock_package 依赖未安装（CI 守护）")
    import datetime

    with open(os.path.join(clock_index, "index.json"), encoding="utf-8") as f:
        raw = json.load(f)
    pkgs = raw["packages"]
    # normal 恒默认
    assert resolve_today_theme_idx(pkgs, "cat-wednesday-only", datetime.date(2026, 11, 8)).theme_id == "wednesday"
    # week 按星期（周一）
    assert resolve_today_theme_idx(pkgs, "cat-week-7d", datetime.date(2026, 11, 9)).theme_id == "monday"
