# -*- coding: utf-8 -*-
"""IP-18（断言⑦侧 · DDL 面）：唤醒词存储迁移实跑 AC-137（20261118_wakenet-switch）。

真实依赖：V20261119101500 迁移 SQL 在临时库实跑（SQLite 方言，DROP COLUMN 需 ≥3.35）。
锁定口径：迁移后 t_devices 有 wake_word VARCHAR(64) 列、bot_name 列不存在；
存量行保留（wake_word 全 NULL = 默认词口径）；前向-only 重复执行由 db_migrate
版本表防重放（此处只验 SQL 本体幂等面单次执行）。
运行：cd xiaozhi-esp32-server && pytest tests/test_wake_word_migration.py -v
"""
import sqlite3
from pathlib import Path

MIG = Path(__file__).resolve().parent.parent / "sql" / "migrations" / (
    "V20261119101500__add_devices_wake_word_drop_bot_name.sql"
)


def _columns(conn, table="t_devices"):
    return [r[1] for r in conn.execute(f"PRAGMA table_info({table})")]


class TestWakeWordMigration_AC137:
    def test_AC137_migration_applies_and_drops_bot_name(self, tmp_path):
        """旧 schema（含 bot_name）→ 实跑迁移 → wake_word 在位、bot_name 删除、存量行保留。"""
        db = tmp_path / "mig.db"
        conn = sqlite3.connect(db)
        # 旧形态基线（bot_name 列在位，含一条存量数据）
        conn.execute(
            "CREATE TABLE t_devices (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "user_id INTEGER NOT NULL, device_id VARCHAR(64) UNIQUE NOT NULL, "
            "device_name VARCHAR(128) NOT NULL, is_default BOOLEAN NOT NULL, "
            "bot_name VARCHAR(32) NULL)"
        )
        conn.execute(
            "INSERT INTO t_devices (user_id, device_id, device_name, is_default, "
            "bot_name) VALUES (1, 'dev-old', '旧设备', 1, '老称呼')"
        )
        conn.commit()
        assert "bot_name" in _columns(conn)
        assert "wake_word" not in _columns(conn)

        conn.executescript(MIG.read_text(encoding="utf-8"))
        conn.commit()

        cols = _columns(conn)
        assert "wake_word" in cols
        assert "bot_name" not in cols
        row = conn.execute(
            "SELECT device_id, wake_word FROM t_devices"
        ).fetchone()
        assert row == ("dev-old", None)  # 存量行保留、wake_word NULL = 默认词
        conn.close()
