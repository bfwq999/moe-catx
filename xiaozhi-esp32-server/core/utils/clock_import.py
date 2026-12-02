# -*- coding: utf-8 -*-
"""时钟主题 / 主题包的一次性导入与产物校验（clock-theme，T-23）。

规格来源：specs/specs/clock-theme/specify/data-model.md §5.2 / §5.3 / §5.4 / §6.1

纪律：
  · `data/clock/index.json` 降级为**一次性导入源**，导入后运行期不再读取（防双写漂移）；
  · 导入整体成功或整体失败，不留半套库表（事务由调用方会话承担，异常即回滚）；
  · 无 `packages[]` 时只导入主题、**不臆造包**（包的星期 / 节假日映射属运营数据，无信息可推导）；
  · 容器合法性按 clock-theme 的 CLKP 契约校验（data-model.md §1.1），
    不合法的产物跳过并给出 reason，不静默写库。
"""

import json
import os
import struct
import zlib

from core.user.models import (
    ClockPackage,
    ClockPackageTheme,
    ClockTheme,
)

CLKP_MAGIC = b"CLKP"
CLKP_HEADER_SIZE = 32
CLKP_VERSION = 1


def validate_clkp_file(path: str) -> tuple:
    """校验一个 CLKP 容器文件。返回 `(ok: bool, reason: str)`。

    reason 取值（先便宜后昂贵、先结构性后语义性）：
        missing / too_small / bad_magic / bad_version / bad_header_crc /
        length_mismatch / bad_full_crc / ok
    """
    if not os.path.isfile(path):
        return False, "missing"
    size = os.path.getsize(path)
    if size < CLKP_HEADER_SIZE:
        return False, "too_small"
    with open(path, "rb") as f:
        head = f.read(CLKP_HEADER_SIZE)
        rest = f.read()
    if head[:4] != CLKP_MAGIC:
        return False, "bad_magic"
    (version,) = struct.unpack_from("<H", head, 4)
    if version != CLKP_VERSION:
        return False, "bad_version"
    (header_crc,) = struct.unpack_from("<I", head, 24)
    if zlib.crc32(head[:24]) & 0xFFFFFFFF != header_crc:
        return False, "bad_header_crc"
    (total_size,) = struct.unpack_from("<I", head, 16)
    if total_size != size:
        return False, "length_mismatch"
    (total_crc,) = struct.unpack_from("<I", head, 20)
    if zlib.crc32(head[CLKP_HEADER_SIZE:] + rest) & 0xFFFFFFFF != total_crc:
        return False, "bad_full_crc"
    return True, "ok"


def _theme_bin_path(clock_dir: str, entry: dict) -> str:
    """容器文件相对 `data/` 的路径（默认 clock/<id>/clock.bin）。"""
    sub = entry.get("path") or entry.get("id") or ""
    return f"clock/{sub}/clock.bin"


def import_from_index(session, clock_dir: str, index_path: str = None) -> dict:
    """把 `data/clock/index.json` 的 clocks[] / packages[] 导入库表。

    Returns:
        {
          "themes_imported": int,
          "themes_skipped": [{"id": str, "reason": str}],
          "packages_imported": int,
          "slots_imported": int,
        }

    Raises:
        FileNotFoundError: index.json 不存在（调用方按硬失败处理）
        ValueError: index.json 结构非法（调用方按硬失败处理）
    """
    index_path = index_path or os.path.join(clock_dir, "index.json")
    with open(index_path, "r", encoding="utf-8") as f:
        index = json.load(f)
    if not isinstance(index, dict):
        raise ValueError("index.json 顶层必须是对象")

    # data/ 目录：bin_path 相对它存放
    data_dir = os.path.dirname(os.path.abspath(clock_dir))

    summary = {
        "themes_imported": 0,
        "themes_skipped": [],
        "packages_imported": 0,
        "slots_imported": 0,
    }

    for entry in index.get("clocks") or []:
        theme_id = entry.get("id")
        if not theme_id:
            continue
        rel = _theme_bin_path(clock_dir, entry)
        abs_path = os.path.join(data_dir, rel)
        ok, reason = validate_clkp_file(abs_path)
        if not ok:
            summary["themes_skipped"].append({"id": theme_id, "reason": reason})
            continue
        size_bytes = os.path.getsize(abs_path)
        row = session.get(ClockTheme, theme_id)
        if row is None:
            row = ClockTheme(id=theme_id)
            session.add(row)
        row.name = entry.get("name") or theme_id
        row.cover = entry.get("cover") or None
        row.bin_path = rel
        row.size_bytes = size_bytes
        row.enabled = True
        summary["themes_imported"] += 1

    session.flush()

    for pkg in index.get("packages") or []:
        pkg_id = pkg.get("id")
        default_theme_id = pkg.get("default_theme_id") or pkg.get("default")
        if not pkg_id or not default_theme_id:
            continue
        row = session.get(ClockPackage, pkg_id)
        if row is None:
            row = ClockPackage(id=pkg_id)
            session.add(row)
        row.name = pkg.get("name") or pkg_id
        row.cover = pkg.get("cover") or None
        row.default_theme_id = default_theme_id
        row.enabled = True
        summary["packages_imported"] += 1
        session.flush()

        # 槽位幂等：同一份 index.json 重复导入时，先清掉本包既有的槽位行，
        # 否则会撞 t_clock_package_themes 的 uq_pkg_slot_weekday 唯一索引。
        session.query(ClockPackageTheme).filter(
            ClockPackageTheme.package_id == pkg_id
        ).delete(synchronize_session=False)
        session.flush()

        # 星期槽位：{"1": "monday", ...}（键 1..7，1=周一）
        for key, theme_id in (pkg.get("weekdays") or {}).items():
            session.add(
                ClockPackageTheme(
                    package_id=pkg_id,
                    theme_id=theme_id,
                    slot_type="weekday",
                    weekday=int(key),
                )
            )
            summary["slots_imported"] += 1

        # 节假日槽位：[{"month_day": "10-01", "theme_id": "x", "year": 2025}]
        for hol in pkg.get("holidays") or []:
            session.add(
                ClockPackageTheme(
                    package_id=pkg_id,
                    theme_id=hol.get("theme_id"),
                    slot_type="holiday",
                    month_day=hol.get("month_day"),
                    holiday_year=hol.get("year"),
                    sort_order=int(hol.get("sort_order") or 0),
                )
            )
            summary["slots_imported"] += 1

    session.flush()
    return summary


def ensure_index_imported(session, clock_dir: str, index_path: str = None) -> dict | None:
    """幂等导入入口：把 index.json 的登记数据落到库表并返回 summary。

    找不到 index.json 时返回 None（视为无需导入），**不抛异常**，以免拖垮调用方
    （例如启动流程）。槽位已做幂等清理，故本函数可安全重复调用——每次都会把
    index.json 的最新登记内容同步进库。
    """
    index_path = index_path or os.path.join(clock_dir, "index.json")
    if not os.path.isfile(index_path):
        return None
    return import_from_index(session, clock_dir, index_path)


def seed_fixture(session, clock_dir: str, themes, packages) -> dict:
    """供测试与初始化使用的**结构化**落库入口（不经 index.json）。

    themes:   [{"id","name","cover","bin_rel","size_bytes","enabled"}]
    packages: [{"id","name","cover","default_theme_id","slots":[...]}]
              slots 元素：{"slot_type":"weekday","weekday":3,"theme_id":"x"}
                        {"slot_type":"holiday","month_day":"10-01","theme_id":"x","holiday_year":2025}
    """
    for t in themes:
        row = session.get(ClockTheme, t["id"])
        if row is None:
            row = ClockTheme(id=t["id"])
            session.add(row)
        row.name = t.get("name") or t["id"]
        row.cover = t.get("cover")
        row.bin_path = t.get("bin_rel") or f"clock/{t['id']}/clock.bin"
        row.size_bytes = t.get("size_bytes")
        row.enabled = bool(t.get("enabled", True))
    session.flush()

    slots = 0
    for p in packages:
        row = session.get(ClockPackage, p["id"])
        if row is None:
            row = ClockPackage(id=p["id"])
            session.add(row)
        row.name = p.get("name") or p["id"]
        row.cover = p.get("cover")
        row.default_theme_id = p["default_theme_id"]
        row.enabled = bool(p.get("enabled", True))
        session.flush()
        for s in p.get("slots") or []:
            session.add(
                ClockPackageTheme(
                    package_id=p["id"],
                    theme_id=s["theme_id"],
                    slot_type=s["slot_type"],
                    weekday=s.get("weekday"),
                    month_day=s.get("month_day"),
                    holiday_year=s.get("holiday_year"),
                    sort_order=int(s.get("sort_order") or 0),
                )
            )
            slots += 1
    session.flush()
    return {"themes": len(themes), "packages": len(packages), "slots": slots}
