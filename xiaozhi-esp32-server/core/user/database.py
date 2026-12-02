# -*- coding: utf-8 -*-
"""数据库引擎与会话管理。

当前默认使用 SQLite，后续升级到 MySQL 只需修改数据库连接串即可：
    - 通过环境变量 XIAOZHI_DATABASE_URL 指定
    - 或在 config.yaml 的 database.url 中配置
    - 例如 MySQL: mysql+pymysql://user:password@host:3306/xiaozhi
其余 ORM 代码无需改动（SQLAlchemy 屏蔽了方言差异）。
"""
import os

from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker, declarative_base
from config.logger import setup_logging

# 所有 ORM 模型共用的声明基类
Base = declarative_base()


def get_database_url(config: dict = None) -> str:
    """解析数据库连接串，优先级：环境变量 > config > 默认 SQLite。

    Args:
        config: 项目全局配置字典（可选）

    Returns:
        str: SQLAlchemy 连接串
    """
    env_url = os.getenv("XIAOZHI_DATABASE_URL")
    if env_url:
        return env_url

    if config:
        db_cfg = config.get("database") or {}
        url = db_cfg.get("url")
        if url:
            return url

    # 默认 SQLite，文件存放在 xiaozhi-server/data/xiaozhi.db
    project_root = os.path.dirname(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    )
    db_path = os.path.join(project_root, "data", "xiaozhi.db")
    return f"sqlite:///{db_path}"


class Database:
    """数据库单例封装，负责引擎与会话工厂的创建与表结构初始化。"""

    def __init__(self):
        self._engine = None
        self._session_factory = None
        self.logger = setup_logging()

    def init(self, config: dict = None, url: str = None) -> None:
        """初始化引擎与会话工厂，并创建所有表。

        Args:
            config: 项目全局配置字典（可选）
            url: 显式指定连接串（可选，优先级最高）
        """
        db_url = url or get_database_url(config)

        # SQLite 在多线程（aiohttp 线程池）下需关闭单线程检查
        connect_args = {}
        if db_url.startswith("sqlite"):
            connect_args = {"check_same_thread": False}

        self._engine = create_engine(
            db_url, connect_args=connect_args, future=True, pool_pre_ping=True
        )
        self._session_factory = sessionmaker(
            bind=self._engine, autoflush=False, autocommit=False, future=True
        )

        # 导入模型以注册到 Base.metadata
        from core.user import models  # noqa: F401

        # schema 演进统一由 Flyway 风格 SQL 迁移脚本负责（不再使用 create_all / 手工 ALTER）
        self._run_migrations(self._engine)

        # 时钟主题的初始导入：data/clock/index.json 作为一次性导入源（clock-theme §6.1）
        self._import_clock_index()

    def _run_migrations(self, engine) -> None:
        """执行 SQL 迁移（Flyway 风格，见 core/db_migrate.py），幂等。

        - 全新库：依次应用 sql/migrations/V*.sql。
        - 既有库（有业务表、无记账记录）：按现存表推断已应用版本补记后，
          继续应用未应用的迁移（含表重命名），数据保留。
        """
        from core.db_migrate import run_migrations

        run_migrations(engine, self.logger)

    def _import_clock_index(self) -> None:
        """把 `data/clock/index.json` 的主题 / 主题包导入库表（**幂等**）。

        clock-theme §6.1：「初始数据导入（一次性）」——把既有 index.json 的
        `clocks[]` 导入 `t_clock_themes`、`packages[]` 导入 `t_clock_packages`
        与 `t_clock_package_themes`。槽位已做幂等清理，故重复调用安全。

        任何异常都**不阻断服务启动**，仅记录日志；届时清单接口会退回旧口径
        （见 core/api/clock_handler.py 的 `_legacy_items`）。
        """
        try:
            # 延迟导入：clock_import 依赖 ORM 模型，避免在模块加载期形成循环依赖
            from core.utils.clock_import import ensure_index_imported

            clock_dir = os.path.join("data", "clock")
            with self._session_factory() as session:
                summary = ensure_index_imported(session, clock_dir)
            if summary:
                self.logger.info(f"时钟主题/主题包导入完成: {summary}")
        except Exception as e:
            self.logger.warning(f"时钟主题初始导入失败（不影响启动）: {e}")

    @property
    def engine(self):
        if self._engine is None:
            self.init()
        return self._engine

    def get_session(self):
        """返回一个新会话，建议配合 `with` 使用。"""
        if self._session_factory is None:
            self.init()
        return self._session_factory()


# 全局单例
db = Database()


def init_db(config: dict = None, url: str = None) -> None:
    """便捷初始化入口（供 app 启动时调用）。"""
    db.init(config=config, url=url)


def get_session():
    """便捷获取会话入口。"""
    return db.get_session()
