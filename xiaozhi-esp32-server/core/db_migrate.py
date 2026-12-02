# -*- coding: utf-8 -*-
"""Flyway 风格的轻量 SQL 迁移运行器（零第三方依赖）。

约定：
- 迁移脚本：``sql/migrations/V<yyyymmddHHMMSS>__<描述>.sql``，纯 SQL（SQLite 方言），手写。
  版本号即创建时间戳，天然按时间排序（如 ``V20260908200824__init_schema.sql``）。
- 记账：库内 ``schema_migrations(version, name, applied_at)`` 表。
- 语义：前向-only（与 Flyway 一致，不提供 down；回退 = 写新迁移）。
  每个脚本与其记账记录在同一事务内提交（SQLite 支持事务性 DDL；
  MySQL 的 DDL 非事务，切换方言时需注意）。
- 已应用过的脚本禁止修改：按版本号判定，改动不会再生效。
- 语句切分：按行尾分号断句，不支持含分号的触发器/存储过程体（如需再升级）。
- 旧版数据库（无 t_ 前缀历史表）不做自动迁移：检测到即报错，要求重新初始化。

CLI 手动触发（迁移 + 打印状态）::

    python -m core.db_migrate
"""
import os
import re

from sqlalchemy import create_engine, inspect, text

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MIGRATIONS_DIR = os.path.join(SERVER_ROOT, "sql", "migrations")

_FILENAME_RE = re.compile(r"^V(\d+)__(.+)\.sql$")

# 基线迁移（迁移链的第一个文件）的版本号与描述；历史遗留表名（无 t_ 前缀）
_BASELINE_VERSION = "20260908200824"
_BASELINE_NAME = "init_schema"
_LEGACY_TABLES = ("users", "devices", "alarms")

_VERSION_TABLE_DDL = (
    "CREATE TABLE IF NOT EXISTS schema_migrations ("
    " version VARCHAR(16) PRIMARY KEY,"
    " name VARCHAR(128) NOT NULL,"
    " applied_at DATETIME DEFAULT CURRENT_TIMESTAMP)"
)


def _log(logger, msg: str, warning: bool = False) -> None:
    if logger is None:
        print(msg)
    else:
        bound = logger.bind(tag="db_migrate")
        bound.warning(msg) if warning else bound.info(msg)


def _discover():
    """返回 [(version, name, path)]，按版本号升序。"""
    if not os.path.isdir(MIGRATIONS_DIR):
        return []
    found = []
    for fn in os.listdir(MIGRATIONS_DIR):
        m = _FILENAME_RE.match(fn)
        if m:
            found.append((m.group(1), m.group(2), os.path.join(MIGRATIONS_DIR, fn)))
    found.sort(key=lambda x: int(x[0]))
    return found


def _split_statements(script: str):
    """按行尾分号切分 SQL 语句（整行注释跳过）。"""
    stmts, buf = [], []
    for line in script.splitlines():
        if line.strip().startswith("--"):
            continue
        buf.append(line)
        if line.rstrip().endswith(";"):
            stmt = "\n".join(buf).strip()
            if stmt:
                stmts.append(stmt)
            buf = []
    tail = "\n".join(buf).strip()
    if tail:
        stmts.append(tail)
    return stmts


def _applied(engine) -> set:
    """已应用版本集合（记账表不存在时为空集）。"""
    insp = inspect(engine)
    if not insp.has_table("schema_migrations"):
        return set()
    with engine.connect() as conn:
        rows = conn.execute(text("SELECT version FROM schema_migrations")).fetchall()
    return {r[0] for r in rows}


def _check_legacy(insp, logger) -> None:
    """旧版表结构（历史 create_all 产物）不支持自动迁移，要求重新初始化。"""
    legacy = [t for t in _LEGACY_TABLES if insp.has_table(t)]
    if legacy:
        msg = (
            f"检测到旧版数据库表 {legacy}（无 t_ 前缀、不在迁移管理内），"
            "已不再自动迁移。请备份后删除数据库文件（默认 data/xiaozhi.db）重新初始化，"
            "或手工 DROP 旧表后重启。"
        )
        _log(logger, msg, warning=True)
        raise RuntimeError(msg)


def run_migrations(engine, logger=None) -> None:
    """将数据库迁移到最新版本（幂等，可重复调用）。"""
    migrations = _discover()
    insp = inspect(engine)
    _check_legacy(insp, logger)
    applied = _applied(engine)

    with engine.begin() as conn:
        conn.execute(text(_VERSION_TABLE_DDL))

    if not applied and any(
        insp.has_table(t) for t in ("t_users", "t_devices", "t_alarms")
    ):
        # t_* 表已存在但无记账（如手工/外部建表）：补记基线后视为已应用
        with engine.begin() as conn:
            _record(conn, _BASELINE_VERSION, _BASELINE_NAME)
        applied = {_BASELINE_VERSION}
        _log(logger, f"检测到已存在的 t_* 表且无迁移记账，补记基线 V{_BASELINE_VERSION}")

    for version, name, path in migrations:
        if version in applied:
            continue
        with open(path, "r", encoding="utf-8") as f:
            script = f.read()
        with engine.begin() as conn:
            for stmt in _split_statements(script):
                conn.execute(text(stmt))
            _record(conn, version, name)
        _log(logger, f"已应用迁移 V{version}__{name}")


def _record(conn, version: str, name: str) -> None:
    conn.execute(
        text("INSERT INTO schema_migrations (version, name) VALUES (:v, :n)"),
        {"v": version, "n": name},
    )


def main() -> None:
    from core.user.database import get_database_url
    from config.logger import setup_logging

    url = get_database_url()
    connect_args = {"check_same_thread": False} if url.startswith("sqlite") else {}
    engine = create_engine(url, connect_args=connect_args, future=True)
    logger = setup_logging()

    run_migrations(engine, logger)

    applied = sorted(_applied(engine))
    pending = [v for v, _, _ in _discover() if v not in applied]
    _log(logger, f"当前已应用版本: {applied}")
    _log(logger, f"待应用版本: {pending if pending else '无（已是最新）'}")


if __name__ == "__main__":
    main()
