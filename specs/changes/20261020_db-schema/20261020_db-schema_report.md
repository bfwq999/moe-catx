# 服务端数据库表设计与迁移管理完成报告（合并总工单 20261020_db-schema）

> 本文件聚合旧时代 5 个实现轮（需求原文见 `requirement.md` 对应分节）+ 本次迁移对齐轮的完成报告，逐轮追加不覆盖。VERIFY 判定明细另见组件 `specs/specs/db-schema/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。历史轮结论照录旧档（`.loop-state.json` / changelog），不新增伪造。

## 20260907_db-schema（Round 1，2026-09-07）

#### [specify→implement] 首轮：表设计快照 + Alembic 迁移管理（VERIFY：AC-1~5 全 PASS，pytest 3 passed）

- **实现**（旧档照录）：新增 `sql/schema.sql` 基线 DDL 快照；引入 Alembic（alembic.ini、migrations/env.py、script.py.mako、versions/0001_initial.py）；`core/user/database.py` 删 `Base.metadata.create_all` 与 `_migrate_columns`，改 `_run_migrations()`（既有库 stamp 兼容）；requirements.txt 加 `alembic>=1.13`；新增 `tests/test_db_migration.py`。
- **偏差**（旧档）：布尔列显式 server_default（is_active/enabled→1、is_default→0，安全增强）；既有库兼容采 stamp 而非 upgrade；alembic.ini 加 `path_separator = os`。
- **归档注**：本轮 Alembic 产物于 2026-09-08 Round 3~4 被纯 SQL 方案整体替换（见下轮），当前唯一存续物为 `sql/schema.sql` 快照职责与测试文件骨架。

## 20260907_db-schema-rename（Round 2~3，2026-09-07）

#### [implement] 表命名规范 t_*（VERIFY：AC-6 PASS，pytest 3 passed）

- **实现**（旧档照录）：Alembic 0002 users→t_users、devices→t_devices + 索引重建；models `__tablename__` 改 t_*；既有库 stamp 链适配；schema.sql 更新最终态；AGENTS.md 命名现状登记。Round 3 补充改裁：alarms→t_alarms、repeat→repeat_mask、label→remark（0003 迁移；SQLite batch ALTER）。
- **说明**：改名过程迁移（0002/0003）已随 Round 4 重新初始化决定删除，最终态直接入单一基线；「alarms 保持原名」原文废止留档于 requirement.md 对应节。

## 20260908_db-schema-flyway（Round 3~5，2026-09-08）

#### [implement] Flyway 风格纯 SQL 迁移 + 单一基线 + 时间戳命名（VERIFY：pytest 4 passed + CLI 冒烟，状态置 done）

- **实现**（旧档照录）：新增 `core/db_migrate.py` 零依赖运行器（`schema_migrations` 记账、脚本+记账同事务、行尾分号切分、`python -m core.db_migrate` CLI）；迁移合并为单一基线 `V20260908200824__init_schema.sql`（直接建最终态 t_* + repeat_mask/remark）；移除 Alembic（alembic.ini、migrations/ py 含残留 0003）；旧版表检测即 RuntimeError 拒绝自动迁移、t_* 无记账补记基线；命名规约定稿 V<yyyymmddHHMMSS>__<描述>.sql。
- **验证**（旧档）：Round 5 pytest 4 passed（fresh 终态/补记基线/旧库拒绝/MySQL URL 解析）+ CLI 冒烟已应用 `['20260908200824']`；grep 无 Alembic 残留。
- **归档注（2026-10-20 对齐复核）**：「移除 Alembic（requirements.txt）」子项实际未执行——依赖行残留至今码（见下轮 D-1）；当时 grep 范围仅 py 文件致漏检。Round 3 过渡方案（多步 V001/V002、_infer_applied、alembic_version DROP）被 Round 4 取代、从未/已不存续。

## 20261020_db-schema 结构迁移 + 实现对齐（2026-10-20）

#### [migration+realignment]（VERIFY：结构面 PASS；运行级 SKIPPED(migration-round-no-exec)；组件状态定 implementing）

- **交付**：旧四文件（`specs/db-schema/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/db-schema/`（spec 六条 F + 不变量/约束 + P-1/P-2；unittest TP-1~12（首编号，旧 design §三 用例组映射）；plan 五份：plan.md、data-model.md、quickstart.md、checklist.md、xiaozhi-esp32-server-api.md；tasks T-1~T-24（历史 [converged] 归档 + 本迁移轮）+ 未闭环 V1~V4；review 六节归档；`.loop-state.json` 迁移轮）+ 本合并总工单。
- **对齐修正**（代码为事实源，逐条）：漂移修正 6 条——D-1 `requirements.txt` alembic 依赖行残留（AC-7 标 PARTIAL，git blame 1b0db5f 证实从未删，纠偏 T-23）；D-2/D-3 schema.sql 与测试注释 V0003/V0001 陈旧编号（T-24）；D-4 REQ-2 Alembic/可回滚与旧 design 多步 onboarding/alembic_version DROP/batch ALTER 条款按现状标废止；D-5 REQ-5「alarms 保持原名」按 Round 3 改裁修正；D-6 AGENTS.md 结构树 V<序号> 措辞不一致（仅观察）。补录 2 条 AC——AC-8 内外字段映射不变量（to_dict/handler 映射点已落码）、AC-9 访问层惰性自愈+显式 url 优先（另记账表结构、pool_pre_ping/check_same_thread 入册 plan）。未落地保留——T-22/T-23/T-24（收口与纠偏属 implement/主流程权限）+ 运行级复跑 V2。
- **验证**：结构面判据（quickstart §2/§4c 的 grep/read 三方一致性）全 PASS；**本轮未执行任何构建/测试/连库命令**（并行迁移纪律），运行级承接 2026-09-08 历史 pytest 4 passed 证据并记 SKIPPED，不伪造 PASS。旧 done 状态与 README 索引行同 AC-7 漂移冲突，以现码为准统一校正 implementing。
- **遗留（转 tasks 未闭环）**：V1 T-23/T-24 纠偏落地、V2 运行级复跑、V3 T-22 索引/旧目录/mcp 旧路径引用收口、V4 MySQL 方言候选。
