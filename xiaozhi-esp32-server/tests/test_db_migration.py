# -*- coding: utf-8 -*-
"""数据库迁移管理测试（db-schema feature，Flyway 风格纯 SQL 迁移）。

覆盖：V0001 基线迁移、schema_migrations 记账、幂等、旧版库拒绝迁移。
运行：
    cd xiaozhi-esp32-server
    pytest tests/test_db_migration.py -v
"""
import os
import sqlite3
import sys
import tempfile

import pytest
from sqlalchemy import create_engine, inspect, text

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if SERVER_ROOT not in sys.path:
    sys.path.insert(0, SERVER_ROOT)

from core.user.database import Database, get_database_url


def _fresh_db_url():
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)  # 让迁移全新建库
    return f"sqlite:///{path}", path


def _assert_final_state(engine):
    """断言基线最终态：t_* 表 + 新索引 + 列重命名 + 记账全链。

    20261115_xiaozhi-role 文件模式（D-CHA-03）：t_roles 表不建（角色定义唯一
    真源 = data/roles.json），迁移仅承载 t_devices.role_id 列。
    """
    insp = inspect(engine)
    for table in ("t_users", "t_devices", "t_alarms", "schema_migrations"):
        assert insp.has_table(table), f"缺少表 {table}"
    assert not insp.has_table("t_roles"), "文件模式下不应存在 t_roles 表"
    for old in ("users", "devices", "alarms", "alembic_version"):
        assert not insp.has_table(old), f"不应存在 {old}"

    assert "ix_t_users_username" in {i["name"] for i in insp.get_indexes("t_users")}
    assert "ix_t_devices_device_id" in {i["name"] for i in insp.get_indexes("t_devices")}
    assert "ix_t_alarms_device_id" in {i["name"] for i in insp.get_indexes("t_alarms")}

    cols = {c["name"] for c in insp.get_columns("t_devices")}
    for col in (
        "is_default",
        "role_name",
        "role_description",
        "current_emoji_id",
        "current_clock_id",
        "role_id",  # 20261115_xiaozhi-role（V20261115120000）：设备角色关联列（JSON 角色 id）
    ):
        assert col in cols, f"t_devices 缺少列 {col}"

    # 字段不使用 MySQL 保留字：repeat -> repeat_mask、label -> remark
    alarm_cols = {c["name"] for c in insp.get_columns("t_alarms")}
    assert "repeat_mask" in alarm_cols and "remark" in alarm_cols
    assert "repeat" not in alarm_cols and "label" not in alarm_cols

    with engine.connect() as conn:
        rows = conn.execute(text("SELECT version FROM schema_migrations")).fetchall()
    # 记账集合与迁移目录实跑对拍（动态真源；避免逐需求手工续写本断言）
    migrations_dir = os.path.join(SERVER_ROOT, "sql", "migrations")
    expected_versions = {
        name[1:].split("__", 1)[0]
        for name in os.listdir(migrations_dir)
        if name.startswith("V") and "__" in name
    }
    assert {r[0] for r in rows} == expected_versions
    assert "20261115120000" in expected_versions  # 20261115_xiaozhi-role 已入链


def test_fresh_db_migrates_to_final_state():
    """全新库经 V0001 基线迁移到最终态并记账。"""
    url, path = _fresh_db_url()
    try:
        db = Database()
        db.init(url=url)
        _assert_final_state(db.engine)
        # 幂等：重复 init 不报错、状态不变
        db.init(url=url)
        _assert_final_state(db.engine)
    finally:
        if os.path.exists(path):
            os.remove(path)


def test_existing_t_tables_without_records_gets_recorded():
    """t_* 表已存在但无记账（外部建表）时补记基线，不重复建表。"""
    url, path = _fresh_db_url()
    try:
        eng = create_engine(url, connect_args={"check_same_thread": False})
        from core.user.database import Base
        from core.user import models  # noqa: F401

        Base.metadata.create_all(eng)

        db = Database()
        db.init(url=url)  # 不应抛 "table already exists"
        _assert_final_state(db.engine)
    finally:
        if os.path.exists(path):
            os.remove(path)


def test_legacy_db_requires_reinit():
    """旧版表结构（无 t_ 前缀）不再自动迁移：报警并拒绝启动。"""
    url, path = _fresh_db_url()
    try:
        con = sqlite3.connect(path)
        con.executescript(
            """
            CREATE TABLE users (id INTEGER PRIMARY KEY, username VARCHAR(64));
            CREATE TABLE devices (id INTEGER PRIMARY KEY, device_id VARCHAR(64));
            CREATE TABLE alarms (id INTEGER PRIMARY KEY, device_id VARCHAR(64));
            """
        )
        con.commit()
        con.close()

        db = Database()
        with pytest.raises(RuntimeError, match="旧版数据库表"):
            db.init(url=url)
    finally:
        if os.path.exists(path):
            os.remove(path)


def test_get_database_url_mysql_env():
    """XIAOZHI_DATABASE_URL 优先解析为 MySQL 连接串。"""
    old = os.environ.get("XIAOZHI_DATABASE_URL")
    os.environ["XIAOZHI_DATABASE_URL"] = "mysql+pymysql://u:p@127.0.0.1:3306/xiaozhi"
    try:
        assert get_database_url().startswith("mysql+pymysql://")
    finally:
        if old is None:
            os.environ.pop("XIAOZHI_DATABASE_URL", None)
        else:
            os.environ["XIAOZHI_DATABASE_URL"] = old
