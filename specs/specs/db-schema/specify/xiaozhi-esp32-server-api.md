# xiaozhi-esp32-server-api.md — db-schema xiaozhi-esp32-server 接口契约

宪法符合性：沿袭 design.md 门禁结论。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./xiaozhi-esp32-server-api.md` 平移；历史看 git。）

- 契约来源：本文件即服务端「迁移运行器行为 / 记账表 / 迁移命名规约 / 初始化接入」契约的定义处；表结构本体见 `data-model.md`。
- 落点：`xiaozhi-esp32-server/core/db_migrate.py`（运行器 + CLI）、`xiaozhi-esp32-server/core/user/database.py`（引擎/会话/接入）、`xiaozhi-esp32-server/sql/`（快照 + 迁移链）。
- 分层：schema 演进与业务 handler 解耦；对外字段映射消费点（alarm REST/MCP handler）只引用本契约的映射不变量。

## 1. 迁移运行器 `core/db_migrate.py` 行为契约  [覆盖 AC-2, AC-5, AC-7]  [稳定性：契约不变]

- `run_migrations(engine, logger=None)`：幂等、可重复调用。流程（顺序即契约）：
  1. `_discover()`：扫 `sql/migrations/`，正则 `^V(\d+)__(.+)\.sql$` 解析，按 `int(version)` 升序；
  2. `_check_legacy()`：命中旧版表（users/devices/alarms 任一）→ `RuntimeError`（文案含「旧版数据库表」+ 重新初始化指引），**拒绝而非迁移**；
  3. 自建 `schema_migrations` 记账表（`version VARCHAR(16) PK, name VARCHAR(128) NOT NULL, applied_at DATETIME DEFAULT CURRENT_TIMESTAMP`）；
  4. onboarding：`schema_migrations` 为空且 t_* 任一表已存在 → 补记基线（V20260908200824/init_schema）视为已应用；
  5. 逐个应用未应用脚本：`_split_statements()`（行尾分号断句、整行 `--` 注释跳过、无尾分号的末段仍作一条语句兜底）→ 逐条执行 → **脚本与记账 INSERT 同一事务提交**（SQLite 事务性 DDL；MySQL DDL 非事务，切方言时注意）；
  6. 已应用版本跳过（禁改已应用文件：改了也不生效，按版本号判定）。
- 失败语义：任一脚本失败该事务回滚、异常上抛（启动即失败，不静默半迁移）。
- 已知局限（如实记录）：不支持含分号的触发器/存储过程体；迁移 SQL 为 SQLite 方言。
- 变更记录：
  - `20261020_db-schema` 迁移登记（现码 `core/db_migrate.py` 逐项核对）；旧 §七 的 `_infer_applied` 多步推断与 `alembic_version` DROP 条款标注废止（随 2026-09-08 Round 4 单一基线决定，代码从未含/已不含该逻辑——以现码为准）。

## 2. 初始化接入 `core/user/database.py` 契约  [覆盖 AC-2, AC-3, AC-4, AC-9]  [稳定性：契约不变]

- `get_database_url(config=None)`：优先级 环境变量 `XIAOZHI_DATABASE_URL` > `config.database.url` > 默认 `sqlite:///<server>/data/xiaozhi.db`。
- `Database.init(config=None, url=None)`：`url` 显式参数**最高优先**（测试/多环境通道，AC-9）；SQLite 附 `check_same_thread=False`（aiohttp 线程池）；`pool_pre_ping=True`（连接活性）；导入模型注册元数据后调 `_run_migrations(engine)` → `core.db_migrate.run_migrations(engine, logger)`。
- 惰性自愈：`engine` / `get_session()` 在未初始化时自动 `init()`（AC-9）。
- 移除项（AC-3）：无 `Base.metadata.create_all`、无 `_migrate_columns`（生产码；测试用例以 create_all 模拟外部建表属 TP-7 设计）。
- 启动接线：`core/http_server.py` 启动路径调用 `init_db(config)`（AC-2 的「启动自动迁移」唯一入口）。
- 变更记录：
  - `20261020_db-schema` 迁移登记（含 pool_pre_ping/check_same_thread 两项运行保障的正式入册，旧清单未承载）。

## 3. 迁移文件命名与演进规约  [覆盖 AC-2, AC-6, AC-7]  [稳定性：规约不变]

- 命名：`V<yyyymmddHHMMSS>__<描述>.sql`（Flyway 风格；版本号=创建时间戳，14 位；排序即时间序）。
- 基线：`V20260908200824__init_schema.sql`（单一基线，直接建最终态：t_* 表名 + repeat_mask/remark 列名）。
- 演进流程（AGENTS.md 强制）：改 `models.py` → 手写新时间戳迁移 → 启动/CLI 自动应用 → **手工同步 `sql/schema.sql`** 最终态快照（三方一致：模型/迁移链/快照）。
- 前向-only：无 down 文件、无回滚脚本；回退=写新迁移。
- CLI：`python -m core.db_migrate`（独立解析连接串→迁移→打印已应用/待应用版本）。
- 变更记录：
  - `20261020_db-schema` 迁移登记；旧 `V<三位序号>` 命名（Round 3）与多步链（V001/V002/0001~0003 py）为历史演进，已随 Round 4/5 收敛为现规约，历史原文见需求台账。

## 4. 对外字段映射不变量  [覆盖 AC-8]  [稳定性：契约不变]

- 库内列 `repeat_mask`/`remark` ↔ 对外 JSON 键 `repeat`/`label`：`Alarm.to_dict()` 输出 `repeat`（取 repeat_mask）、`label`（取 remark）、`repeat_text()`（位掩码→「工作日/周末/每天/周X…」可读文本）；`core/api/alarm_handler.py` 与 `core/providers/tools/device_mcp/mcp_handler.py` 按对外键读写并映射至内部列。内部列名不得出现在对外 JSON。
- 变更记录：
  - `20261020_db-schema` 迁移登记（旧 design 注记升格为在册契约条款）。

## 5. 偏差与对齐记录（2026-10-20 迁移对齐轮，代码为事实源）

- **偏差①（漂移 · AC-7 未满足条款）**：`requirements.txt` 第 46~47 行仍含 `# 数据库迁移管理工具…（替代原 database.py 的 _migrate_columns 手工 ALTER）` 注释与 `alembic>=1.13.0` 依赖。git 证据：1b0db5f（2026-09-07）加入，06df48d（2026-09-08）删 `alembic.ini`/`migrations/`（env.py、script.py.mako、0001_initial.py 等）时**未同步删依赖行**；此后 requirements.txt 无变更。与旧 T-16「[x] 移除 Alembic（requirements.txt/…）」及 Round 5「grep 无 Alembic 残留」记载不符（当时扫描范围为 py 文件）。处置：AC-7 标 PARTIAL，纠偏=删两行（T-23，checklist DEC-1）。运行影响：无（运行时零 alembic 导入，仅安装冗余）。
- **偏差②（注释级陈旧引用）**：`sql/schema.sql` 头注与 t_alarms 注释引用「V0003 重命名」「V<下一个序号>」、`tests/test_db_migration.py` docstring/注释引用「V0001 基线」「记账 0001」——所指编号迁移已不存在（Round 4/5 合并为单一时间戳基线）。不判 FAIL，纠偏 T-24。
- **偏差③（口径修正）**：REQ-2 原文「引入 Alembic…可回滚…alembic upgrade head」与旧 design §一/§二 Alembic 方案、§五 stamp 策略、§七 多步 onboarding/alembic_version DROP——均已被 REQ-6 + Round 4 取代（现码为内置运行器、前向-only、拒绝旧库、补记基线单一护栏）。spec 正文按现状重写、台账留档原文、spec 内标注废止（checklist DEC-3）。
- **偏差④（正文修正）**：REQ-5 原文「alarms 表经确认保持原名」与现状不符（Round 3 改裁 `t_alarms` + 保留字列改名，已落基线）。F-5 正文按现状承载、原文台账留档。
- **偏差⑤（跨组件引用旧路径）**：`specs/specs/mcp/specify/data-model.md`（及同组件 design.md/checklists.md——20261028_specs-rewrite 起改置 specify/）引用 `specs/db-schema` 旧目录路径；`specs/README.md` 索引行仍指 `specs/db-schema/`（状态 done）。本组件不动他目录与共享索引（硬约束）；改指 `specs/specs/db-schema/` 归索引收口流程（tasks T-22）。README 的 done 状态与本组件 implementing 判定不一致，以现码核实结论为准、记入 loop-state。
- **补录（2026-10-20）**：内外字段映射不变量（AC-8）、访问层惰性初始化/显式 url 覆盖（AC-9）、记账表结构入册（data-model §4）、pool_pre_ping/check_same_thread 运行保障入册（§2）——均已落码、旧四文件清单未承载或仅以注记承载。
