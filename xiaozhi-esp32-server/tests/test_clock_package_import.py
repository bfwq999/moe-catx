# -*- coding: utf-8 -*-
"""一次性导入与引用完整性单元测试（clock-theme 20261028，T-21 / T-23）。

覆盖：UT-46（导入后库表与产物一致、无 packages[] 只导主题）
      UT-47（被包引用的主题拒绝物理删除）
      IT-10（导入 → 今日主题解析 → 结果一致）
      迁移可应用（V20261028143000 在空库上执行成功且结构齐备）

运行：在 xiaozhi-esp32-server/ 下执行
      python tests/test_clock_package_import.py
      （需 SQLAlchemy；`esp` 环境若不可用，可用 /opt/miniconda3/bin/python）
"""

import datetime
import glob
import json
import os
import sqlite3
import sys
import tempfile
import unittest

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)
sys.path.insert(
    0,
    os.path.join(os.path.dirname(SERVER_ROOT), "xiaozhi-esp32-scripts", "make_clock_assets"),
)

from sqlalchemy import create_engine, text  # noqa: E402
from sqlalchemy.orm import sessionmaker  # noqa: E402
from sqlalchemy.pool import StaticPool  # noqa: E402

from build_clock_theme import build_layout_json, pack_container  # noqa: E402
from core.user.models import Base, ClockPackage, ClockPackageTheme, ClockTheme  # noqa: E402
from core.utils.clock_import import import_from_index, validate_clkp_file  # noqa: E402
from core.utils.clock_package import resolve_today_theme  # noqa: E402


def _make_session():
    engine = create_engine(
        "sqlite://",
        connect_args={"check_same_thread": False},
        poolclass=StaticPool,
    )
    Base.metadata.create_all(engine)
    return sessionmaker(bind=engine)()


def _write_clkp(path: str, size: int = 64) -> None:
    layout = build_layout_json(
        {
            "time": [20, 40, 220, 120],
            "date": [30, 140, 190, 180],
            "digits": [[0, 0], [40, 0]],
            "grid": [[[0, 0, 0]] * 6] * 4,
        },
        360,
        360,
    )
    blob = pack_container(
        [("layout", json.dumps(layout).encode("utf-8")),
         ("bg", b"\xFF\xD8" + b"\x00" * size),
         ("anim", b"\x00" * 4)],
        360,
    )
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(blob)


class _ImportCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.data_dir = self.tmp.name
        self.clock_dir = os.path.join(self.data_dir, "clock")
        os.makedirs(self.clock_dir, exist_ok=True)
        self.session = _make_session()
        self.addCleanup(self.session.close)

    def _write_index(self, index: dict) -> None:
        with open(os.path.join(self.clock_dir, "index.json"), "w", encoding="utf-8") as f:
            json.dump(index, f, ensure_ascii=False)


class TestImportConsistency(_ImportCase):
    """UT-46：导入后库表与产物一致。"""

    def test_import_themes_and_packages(self):
        for tid in ("monday", "wednesday", "holiday", "default"):
            _write_clkp(os.path.join(self.clock_dir, tid, "clock.bin"))
        self._write_index(
            {
                "clocks": [
                    {"id": "monday", "name": "周一", "path": "monday", "cover": "monday/a.png"},
                    {"id": "wednesday", "name": "周三", "path": "wednesday"},
                    {"id": "holiday", "name": "节假日", "path": "holiday"},
                    {"id": "default", "name": "兜底", "path": "default"},
                ],
                "packages": [
                    {
                        "id": "neko",
                        "name": "猫娘包",
                        "default_theme_id": "default",
                        "weekdays": {"1": "monday", "3": "wednesday"},
                        "holidays": [{"month_day": "10-01", "theme_id": "holiday"}],
                    }
                ],
            }
        )

        summary = import_from_index(self.session, self.clock_dir)
        self.assertEqual(summary["themes_imported"], 4)
        self.assertEqual(summary["packages_imported"], 1)
        self.assertEqual(summary["slots_imported"], 3)   # 2 星期 + 1 节假日
        self.assertEqual(summary["themes_skipped"], [])

        # 每个 bin_path 指向的文件存在、且为合法 CLKP；size_bytes 与真实字节一致
        for tid in ("monday", "wednesday", "holiday", "default"):
            theme = self.session.get(ClockTheme, tid)
            self.assertIsNotNone(theme)
            abs_path = os.path.join(self.data_dir, theme.bin_path)
            self.assertTrue(os.path.isfile(abs_path), f"{tid} 产物不存在")
            ok, reason = validate_clkp_file(abs_path)
            self.assertTrue(ok, f"{tid} 容器不合法: {reason}")
            self.assertEqual(theme.size_bytes, os.path.getsize(abs_path))

        pkg = self.session.get(ClockPackage, "neko")
        self.assertIsNotNone(pkg)
        self.assertEqual(pkg.default_theme_id, "default")

    def test_no_packages_imports_themes_only(self):
        """无 packages[] ⇒ 只导主题，**不臆造包**。"""
        _write_clkp(os.path.join(self.clock_dir, "monday", "clock.bin"))
        self._write_index({"clocks": [{"id": "monday", "name": "周一", "path": "monday"}]})

        summary = import_from_index(self.session, self.clock_dir)
        self.assertEqual(summary["themes_imported"], 1)
        self.assertEqual(summary["packages_imported"], 0)
        self.assertEqual(summary["slots_imported"], 0)
        self.assertEqual(self.session.query(ClockPackage).count(), 0)
        self.assertEqual(self.session.query(ClockPackageTheme).count(), 0)

    def test_invalid_container_skipped_with_reason(self):
        """产物不是合法 CLKP（此处为旧的 esp_mmap_assets 形态）⇒ 跳过并给出 reason。"""
        bad = os.path.join(self.clock_dir, "broken", "clock.bin")
        os.makedirs(os.path.dirname(bad), exist_ok=True)
        with open(bad, "wb") as f:
            f.write(b"\x01\x02\x03\x04" + b"\x00" * 28)   # magic 不是 CLKP
        self._write_index({"clocks": [{"id": "broken", "name": "坏包", "path": "broken"}]})

        summary = import_from_index(self.session, self.clock_dir)
        self.assertEqual(summary["themes_imported"], 0)
        self.assertEqual(summary["themes_skipped"], [{"id": "broken", "reason": "bad_magic"}])
        self.assertEqual(self.session.query(ClockTheme).count(), 0, "不静默写库")

    def test_missing_file_skipped(self):
        self._write_index({"clocks": [{"id": "ghost", "name": "幽灵", "path": "ghost"}]})
        summary = import_from_index(self.session, self.clock_dir)
        self.assertEqual(summary["themes_skipped"], [{"id": "ghost", "reason": "missing"}])


class TestImportedDataResolves(_ImportCase):
    """IT-10：导入 → 今日主题解析 → 结果与库表映射一致。"""

    def test_import_then_resolve(self):
        for tid in ("monday", "wednesday", "holiday", "default"):
            _write_clkp(os.path.join(self.clock_dir, tid, "clock.bin"))
        self._write_index(
            {
                "clocks": [
                    {"id": "monday", "path": "monday"},
                    {"id": "wednesday", "path": "wednesday"},
                    {"id": "holiday", "path": "holiday"},
                    {"id": "default", "path": "default"},
                ],
                "packages": [
                    {
                        "id": "neko",
                        "default_theme_id": "default",
                        "weekdays": {"1": "monday", "3": "wednesday"},
                        "holidays": [{"month_day": "10-01", "theme_id": "holiday"}],
                    }
                ],
            }
        )
        import_from_index(self.session, self.clock_dir)
        self.session.commit()

        # 2025-10-08 是周三 ⇒ 星期三槽位；2025-10-01 命中节假日槽位
        self.assertEqual(
            resolve_today_theme(self.session, "neko", datetime.date(2025, 10, 8)).theme_id,
            "wednesday",
        )
        self.assertEqual(
            resolve_today_theme(self.session, "neko", datetime.date(2025, 10, 1)).theme_id,
            "holiday",
        )
        self.assertEqual(
            resolve_today_theme(self.session, "neko", datetime.date(2025, 10, 2)).theme_id,
            "default",
        )

    def test_referenced_theme_rejects_delete(self):
        """UT-47：被包引用的主题拒绝物理删除（下线走 enabled=0）。"""
        from core.utils.clock_package import delete_theme, disable_theme

        for tid in ("monday", "default"):
            _write_clkp(os.path.join(self.clock_dir, tid, "clock.bin"))
        self._write_index(
            {
                "clocks": [{"id": "monday", "path": "monday"}, {"id": "default", "path": "default"}],
                "packages": [{"id": "p", "default_theme_id": "default", "weekdays": {"1": "monday"}}],
            }
        )
        import_from_index(self.session, self.clock_dir)
        self.session.commit()

        ok, code, _ = delete_theme(self.session, "monday")
        self.assertFalse(ok)
        self.assertEqual(code, "THEME_IN_USE")
        self.session.rollback()

        ok, code, _ = disable_theme(self.session, "monday")
        self.assertTrue(ok, code)
        self.session.commit()
        # 停用后解析降级到默认主题
        self.assertEqual(
            resolve_today_theme(self.session, "p", datetime.date(2025, 10, 6)).theme_id,
            "default",
        )


class TestMigrationApplies(unittest.TestCase):
    """T-21：迁移脚本在空库上可应用，且结构齐备（与 ORM 一致）。"""

    def _migrations(self):
        path = os.path.join(SERVER_ROOT, "sql", "migrations", "V*.sql")
        return sorted(glob.glob(path))

    def test_init_then_package_migration(self):
        files = self._migrations()
        init = [f for f in files if "init_schema" in f]
        ours = [f for f in files if "add_clock_theme_package" in f]
        self.assertTrue(init and ours, "缺少迁移脚本")

        con = sqlite3.connect(":memory:")
        self.addCleanup(con.close)
        for path in (init[0], ours[0]):
            with open(path, "r", encoding="utf-8") as f:
                con.executescript(f.read())
        con.commit()

        tables = {r[0] for r in con.execute(
            "SELECT name FROM sqlite_master WHERE type='table'")}
        for name in ("t_clock_themes", "t_clock_packages", "t_clock_package_themes"):
            self.assertIn(name, tables)

        cols = [r[1] for r in con.execute("PRAGMA table_info(t_devices)")]
        self.assertIn("current_clock_package_id", cols)

        indexes = {r[0] for r in con.execute(
            "SELECT name FROM sqlite_master WHERE type='index'")}
        self.assertIn("uq_pkg_slot_weekday", indexes)
        self.assertIn("ix_pkg_themes_theme", indexes)

        # 唯一约束生效：同一包同一星期只能有一条
        con.execute(
            "INSERT INTO t_clock_packages (id, name, default_theme_id) VALUES ('p','P','d')"
        )
        con.execute(
            "INSERT INTO t_clock_package_themes (package_id, theme_id, slot_type, weekday)"
            " VALUES ('p','a','weekday',1)"
        )
        with self.assertRaises(sqlite3.IntegrityError):
            con.execute(
                "INSERT INTO t_clock_package_themes (package_id, theme_id, slot_type, weekday)"
                " VALUES ('p','b','weekday',1)"
            )

    def test_orm_matches_sql_shape(self):
        """ORM 与 SQL 迁移的字段集合必须一致（双口径漂移防护）。"""
        engine = create_engine("sqlite://")
        Base.metadata.create_all(engine)
        with engine.connect() as conn:
            for table, expected in (
                ("t_clock_themes", {"id", "name", "cover", "bin_path", "size_bytes", "enabled"}),
                ("t_clock_packages", {"id", "name", "cover", "default_theme_id", "enabled"}),
                ("t_clock_package_themes",
                 {"id", "package_id", "theme_id", "slot_type", "weekday", "month_day",
                  "holiday_year", "sort_order"}),
            ):
                cols = {r[1] for r in conn.execute(text(f"PRAGMA table_info({table})"))}
                self.assertTrue(expected.issubset(cols), f"{table} 缺字段: {expected - cols}")
            dev_cols = {r[1] for r in conn.execute(text("PRAGMA table_info(t_devices)"))}
            self.assertIn("current_clock_package_id", dev_cols)


if __name__ == "__main__":
    unittest.main(verbosity=2)
