# 服务端数据库表设计与迁移管理需求台账（合并总工单 20261020_db-schema）

> 本工单聚合 db-schema 组件（`specs/specs/db-schema/`）2026-09-07 ~ 2026-09-08 共 5 个同源实现轮（旧四文件时代的 REQ-1~6 与其 changelog）+ 1 个迁移对齐轮，按时间顺序分节保留原文（照搬旧 `specs/db-schema/requirements.md` 的背景/范围/REQ 原文与 changelog，不丢失追溯）；完成报告见 `20261020_db-schema_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/db-schema/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构迁入时建立。旧时代各轮为**同一 spec 的分轮增量**（REQ-5/REQ-6 为同源追加），无独立需求 ID；下文节名 `20260907_*`/`20260908_*` 为**归档时回溯编号**，正文以对应 REQ 组为原需求 ID 留档。REQ-x 编号为映射溯源键（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n 归属。
> 涉及子工程：`xiaozhi-esp32-server`（唯一，Python 服务端）。

## 20260907_db-schema 初版：表设计快照 + 版本化迁移管理（REQ-1~4）

- 需求 ID：`20260907_db-schema`（回溯编号；旧时代 Round 1）
- 创建时间：2026-09-07
- 状态：done（当时）→ 现状口径见组件 spec（REQ-2 方案已被 REQ-6 取代）
- 涉及子工程：xiaozhi-esp32-server
- 组件现状入口：`specs/specs/db-schema/spec/spec.md`（F-1 / F-2 / F-3 / F-4 + 工程约束）

#### 背景 / 范围（原文留档，旧 requirements.md）

服务端当前用 SQLAlchemy ORM，表结构定义散落在 `core/user/models.py`（users / devices / alarms 三张表），建表依赖 `Base.metadata.create_all` 加一段临时的 `_migrate_columns` 手工 ALTER 补列逻辑。问题：表设计没有集中、可读、可评审的单一事实源；schema 演进靠零碎 ALTER，无版本、无回滚、易漂移；新成员难以一眼看清数据库现状。目标：把表设计整理成独立 SQL 文件，并引入版本化迁移管理、移除临时补列逻辑。范围：仅服务端，不涉及 embedded/mobile/manager-api；不涉及任何产品功能行为变更，只改 schema 的「定义与演进方式」。

#### 原始需求（原文留档）

- **REQ-1**：服务端须提供独立的、可读的数据库表设计 SQL 文件 `sql/schema.sql`，集中描述当前所有表（users / devices / alarms）的表名、字段、类型、约束、索引与注释，作为表设计单一事实源的快照，供评审与新建库参考。
- **REQ-2**：引入 Alembic 作为 SQL 迁移管理工具；版本化、可回滚地管理 schema 变更；`init_db` 启动时自动执行最新迁移（`alembic upgrade head`）。
- **REQ-3**：移除临时的 `_migrate_columns` 手工 ALTER 补列逻辑与 `Base.metadata.create_all` 直接建表；schema 演进统一由 Alembic 迁移脚本负责。迁移对既有数据库必须幂等（不破坏已有数据、不重复建表）。
- **REQ-4**：保留既有数据库连接能力（SQLite 默认；MySQL 可经 `XIAOZHI_DATABASE_URL` 或 `config.database.url` 切换），迁移工具须兼容两种方言（SQLite 需开启 batch ALTER 支持）。

> 后续修订（以组件 spec 现状为准）：REQ-2 的 Alembic 方案于 2026-09-08 被 REQ-6 取代（Flyway 风格纯 SQL + 内置零依赖运行器），「可回滚」口径修正为前向-only；REQ-4 的 batch ALTER 细节随 Alembic 移除失效，方言兼容改记「迁移 SQL 为 SQLite 方言、MySQL 需按方言扩展」。

## 20260907_db-schema-rename 表命名规范（REQ-5，Round 2~3）

- 需求 ID：`20260907_db-schema-rename`（回溯编号）
- 创建时间：2026-09-07
- 状态：done
- 涉及子工程：xiaozhi-esp32-server
- 组件现状入口：`specs/specs/db-schema/spec/spec.md`（F-5）

#### 原始需求（原文留档）

- **REQ-5**：按 AGENTS.md 命名规范，将 `users` 表重命名为 `t_users`、`devices` 表重命名为 `t_devices`（迁移须保留既有数据）；`alarms` 表经确认保持原名，不做处理。

#### 追加轮 changelog（原文留档）

- 2026-09-07：追加 REQ-5（users/devices 按命名规范重命名为 t_*，alarms 经确认不改），状态回 implementing。
- 2026-09-07 Round 3 补充（旧 design §五注记）：`alarms` 也统一纳入 `t_alarms` 命名规范，并补齐保留字列重命名（`repeat`/`label` 为 MySQL 保留字）——**推翻原文「alarms 保持原名」**；对外 JSON 契约仍用 `repeat`/`label`（组件现状 F-6/AC-8 承载该不变量）。

## 20260908_db-schema-flyway Flyway 风格纯 SQL 迁移（REQ-6，Round 3）

- 需求 ID：`20260908_db-schema-flyway`（回溯编号）
- 创建时间：2026-09-08
- 状态：done
- 涉及子工程：xiaozhi-esp32-server
- 组件现状入口：`specs/specs/db-schema/spec/spec.md`（F-2 / F-3）

#### 原始需求（原文留档）

- **REQ-6**：迁移脚本为 Flyway 风格的**纯 SQL 文件**：`sql/migrations/V<yyyymmddHHMMSS>__<描述>.sql`（版本号=创建时间戳，按时间排序应用），应用记录存库内 `schema_migrations` 表；前向-only（不提供 down）。由内置 `core/db_migrate.py` 执行（零第三方依赖），启动时自动迁移。2026-09-08 用户决定**重新初始化数据库**：迁移历史合并为单一基线 `V20260908200824__init_schema.sql`（直接建最终态：t_* 表名 + repeat_mask/remark 列名），不保留改名过程迁移，也不自动迁移旧版表结构（检测到旧版表即报错要求重新初始化）。

#### 追加轮 changelog（原文留档）

- 2026-09-08：追加 REQ-6（Flyway 风格纯 SQL 迁移，移除 Alembic），状态回 implementing。
- 2026-09-08 Round 4：用户决定重新初始化数据库，迁移合并为单一基线（V20260908200824），删除改名过程迁移与旧库自动迁移。
- 2026-09-08 Round 5：迁移文件命名改为 V+日期+时分秒+描述。VERIFY 全 PASS（pytest 4 passed + CLI 冒烟），状态置 done。
- 旧 design §七 曾载 Round 3 过渡方案（多步 V001/V002 迁移、既有库 `_infer_applied` 多步推断、残留 alembic_version 一并 DROP）——均随 Round 4 单一基线决定**废止**，原文照档于此备查，组件 spec 按现状口径承载。

## 20261020_db-schema 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_db-schema`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身，结构面；组件整体 status=implementing——AC-7 依赖移除漂移未闭环 + 运行级待复跑）
- 涉及子工程：specs（规格资产），不动服务端代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

将旧四文件规格 `specs/db-schema/`（requirements/design/spec/tasks/.loop-state.json）迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/db-schema/`，并新建需求台账 `specs/changes/20261020_db-schema/`。范围=**迁移+重新对齐实现**：逐条对照当前代码（xiaozhi-esp32-server Python 服务端）修正漂移；已落地但旧规格未承载的能力向后追加补录；写了但未落地的条目保留并如实标未落地。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；AC-1~7 原号保留，新增 AC-8~9。
- 对齐修正（口径变更点）：① REQ-2 Alembic/可回滚表述按 REQ-6 现状取代并标废止历史条款（stamp 链、多步推断、alembic_version DROP、batch ALTER）；② REQ-5 原文 alarms 表述按 Round 3 改裁修正；③ **AC-7 依赖移除条款经现码核实为漂移未满足**（requirements.txt alembic 行残留，git blame 证实）→ 标 PARTIAL、纠偏 T-23，组件状态由 done 校正 implementing；④ 补录内外字段映射（AC-8）、访问层护栏（AC-9）、记账表结构入册。
- 跨组件：mcp 组件与 specs/README.md 的旧路径引用 `specs/db-schema/` 待索引收口改指（本 agent 无权限，tasks T-22）。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `xiaozhi-esp32-server/core/db_migrate.py`、`core/user/database.py`、`core/user/models.py`、`sql/schema.sql`、`sql/migrations/V20260908200824__init_schema.sql`、`tests/test_db_migration.py`、`requirements.txt` 现码为行为事实源（2026-10-20 grep/read 逐项核实；未执行任何命令）。
- U-2：git 只读考古证实 alembic 依赖行自 1b0db5f（2026-09-07）加入后无删除提交（06df48d 删 alembic.ini/migrations 未触及 requirements.txt）——旧 Round 5「无残留」记载与现码矛盾，按现码为准。
- U-3：历史运行级证据（2026-09-08 pytest 4 passed + CLI 冒烟）采信旧 `.loop-state.json` 归档，本轮不复核、不重跑（并行纪律），记 SKIPPED。
- U-4：`.speckit/constitution.md` 不存在（2026-10-20 时点），公共红线以 `xiaozhi-esp32-server/AGENTS.md` 第 99~109 行为准。

#### 完成报告

见同目录 `20261020_db-schema_report.md`。

## 验收标准原文留档（AC-1~7，旧 `spec.md` 逐条原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/db-schema/plan/quickstart.md`；本节保留旧文原始判据作追溯。

- **AC-1 (REQ-1)**：存在 `sql/schema.sql`，含 t_users/t_devices/t_alarms 三表完整 DDL（与 `core/user/models.py` 一致，含 repeat_mask/remark，且含头部说明注释）。验证：人工核对 + 空库可执行建表。
- **AC-2 (REQ-2)**：`init_db` 启动时经 `core/db_migrate.py` 自动应用 `sql/migrations/V*.sql` 至最新，记录于 `schema_migrations`。验证：pytest fresh 用例断言表存在且记账 = {20260908200824}。
- **AC-3 (REQ-3)**：`core/user/database.py` 不再调用 `Base.metadata.create_all` 与 `_migrate_columns`。验证：grep 确认不存在；pytest 重复 init 幂等不报错。
- **AC-4 (REQ-4)**：`init_db` 仍经 `get_database_url`（env > config > 默认 SQLite）解析连接；迁移 SQL 为 SQLite 方言。验证：pytest 默认 SQLite 用例 + MySQL URL 解析用例。
- **AC-5 (REQ-3/REQ-6 幂等与护栏)**：t_* 表已存在但无记账 → 补记基线不重复建表；旧版表 → RuntimeError 要求重新初始化。验证：pytest 两用例。
- **AC-6 (REQ-5)**：最终态表名 t_users/t_devices/t_alarms，索引 ix_t_*，列 repeat_mask/remark（无 repeat/label）。验证：pytest `_assert_final_state`。
- **AC-7 (REQ-6)**：Flyway 风格纯 SQL 单一基线 V20260908200824__init_schema.sql；Alembic（依赖/alembic.ini/migrations py）已全部移除且 grep 无残留；`python -m core.db_migrate` 可手动触发。验证：pytest + grep + CLI 冒烟（临时库）。
  - 20261020_db-schema 对齐注：本条「依赖移除」子项现码未满足（requirements.txt 残留），状态 PARTIAL（见组件 spec AC-7 与 checklist DEC-1）。

> 新增（20261020_db-schema）：**AC-8** 对外 JSON 键 repeat/label/repeat_text 与内部列 repeat_mask/remark 的内外映射不变量；**AC-9** 访问层惰性自愈与显式连接串最高优先（判据见 quickstart §2）。
