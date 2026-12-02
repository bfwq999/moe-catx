# 代码审核与验证留档：db-schema（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论**依据旧 `.loop-state.json` 与旧 requirements.md changelog / design.md 记载归档**（照录其判定，不新增伪造结论）；组件现状以 `specify/` 为准。命令判据见 `../specify/quickstart.md`。

## Round 1（2026-09-07）：Alembic 迁移管理 + sql/schema.sql 基线（REQ-1~4）

- **旧档 VERIFY**：「AC-1~AC-5 全 PASS（pytest 3 passed）」。落地：`sql/schema.sql` 快照、alembic.ini/env.py/0001_initial.py 基线、`database.py` 移除 create_all + `_migrate_columns` 改 `_run_migrations`、测试 `tests/test_db_migration.py`。
- **旧档偏差**：布尔列显式 server_default（安全增强，覆盖原 `_migrate_columns` 的 is_default DEFAULT 0）；既有库兼容采 stamp 而非 upgrade（用例 `test_existing_db_is_stamped_not_recreated`）；`alembic.ini` 加 `path_separator = os` 消除弃用告警。
- 归档注：本 round 的 Alembic 产物在 Round 3~4 已全部删除，此处结论为当时事实，现状口径见 spec F-2。

## Round 2（2026-09-07）：表重命名 users→t_users、devices→t_devices（REQ-5）

- **旧档 VERIFY**：「AC-6 PASS（pytest 3 passed）」。
- **旧档偏差**：既有库 stamp 策略调整为 stamp 0001 后继续 upgrade head。

## Round 3（2026-09-07~08）：Flyway 风格纯 SQL 迁移、移除 Alembic（REQ-6）+ alarms 并入 t_* 与保留字列改名

- **旧档 VERIFY**：「pytest 4 passed + CLI 冒烟通过」。
- **旧档记载**：合并用户手改意图——alarms→t_alarms、repeat→repeat_mask、label→remark（MySQL 保留字/拟关键字规避；对外 JSON 契约不变）；迁移改纯 SQL 文件 + `core/db_migrate.py` 零依赖运行器 + `schema_migrations` 记账；REQ-5 原文「alarms 保持原名」在此改裁。
- **2026-10-20 对齐补注**：本 round 的「多步迁移 V001/V002 + `_infer_applied` 推断 + alembic_version DROP」方案随即被 Round 4 取代，未单独交付留存。

## Round 4（2026-09-08）：重新初始化决定——迁移合并单一基线（REQ-6 修订）

- **旧档 VERIFY**：「pytest 4 passed（含旧库报错护栏用例）」。
- **旧档偏差**：用户决定重新初始化数据库；改名过程迁移删除；旧版表检测到即 RuntimeError 要求重新初始化（不再自动迁移）。

## Round 5（2026-09-08）：迁移命名 V<yyyymmddHHMMSS>__<描述>.sql

- **旧档 VERIFY**：「pytest 4 passed + CLI 冒烟（已应用版本 ['20260908200824']）；grep 无 Alembic 残留（仅测试断言其不存在）」；状态置 done。
- **2026-10-20 对齐复核**：「grep 无 Alembic 残留」当时扫描范围为 py 文件——`requirements.txt` 第 46~47 行 `alembic>=1.13.0` 依赖行（1b0db5f 加入）从未删除（git 证据：删 alembic.ini/migrations 的 06df48d 未触及 requirements.txt），AC-7 依赖移除条款**实际未满足**，迁移轮改标 PARTIAL 并立纠偏 T-23（偏差①/D-1，本复核不追改旧档、如实登记矛盾）。

## 20261020_db-schema 结构迁移 + 实现对齐（2026-10-20）

- **AI 初审（grep/read 静态核实，未跑命令）**：
  - 五件套齐套（plan/unittest.md/checklists + plan 五份 + tasks + review + .loop-state.json）；REQ-1~6 全量映射 F-1~F-6，AC-1~7 原号零变更，新增 AC-8~9；TP-1~12 首编号。
  - 三方一致性：`core/user/models.py` ↔ `sql/schema.sql` ↔ `sql/migrations/V20260908200824__init_schema.sql` 逐表逐列索引核对一致（t_users/t_devices/t_alarms + ix_t_* + repeat_mask/remark）；`schema_migrations` DDL 与 `core/db_migrate.py::_VERSION_TABLE_DDL` 一致。
  - 护栏与接入：`_check_legacy`（拒绝旧表）/补记基线/同事务记账/CLI 在位；`core/http_server.py` 启动调用 `init_db(config)`；生产码无 create_all/`_migrate_columns`。
  - 漂移与残留核实：AC-7 alembic 依赖行残留（**D-1，唯一功能级漂移，PARTIAL**）；schema.sql 与测试注释 V0003/V0001 陈旧编号（D-2/3 注释级）；`requirements.txt` 注释文字仍描述 _migrate_columns 替代（随 T-23 一并删）。
  - 补录核实：`Alarm.to_dict()` repeat/label/repeat_text 映射 + alarm_handler/mcp_handler 内外键消费点在位（AC-8）；`engine`/`get_session` 惰性守卫 + `init(url=)` 优先级（AC-9）。
  - 旧状态矛盾：旧四文件 `status: done` 与 README 索引 done——按现码核实（AC-7 PARTIAL）迁移后定为 implementing，判据口径记 spec 验证状态汇总表。
  - 跨组件引用：`specs/specs/mcp/plan/data-model.md` 与 `specs/README.md` 指旧路径 `specs/db-schema/`（偏差⑤），收口归主流程（tasks T-22），本组件目录未动他处。
- **验证**：结构面判据（quickstart §2/§4c）全 PASS；运行级（§1/§3/§4a/§4b）SKIPPED(migration-round-no-exec)——迁移轮禁执行构建/测试/连库命令，历史证据承接 2026-09-08 Round 5，待 converge 轮复跑（tasks V2）。
- **人工终审**：待用户复核本迁移（结构变更 + 口径对齐；需求语义除 AC-7 漂移标注与废止条款注记外无变更）与 checklist DEC-1~3 处置口径。


## 20261028_specs-rewrite 迁移快照

> 自 `spec/spec.md`「验证状态汇总」原文照抄迁移（不校真伪）；现行规范下覆盖状态以 changes 报告与测试代码为准。

| 组 | 状态 |
| --- | --- |
| AC-1、3、4、5、6（结构/一致性断言） | 结构面 PASS（2026-10-20 grep/read 复核）；运行级 SKIPPED（本轮禁跑，承接 2026-09-08 pytest 4 passed 历史证据） |
| AC-2（启动自动迁移+记账） | 结构面 PASS（接线点核实）；运行级 SKIPPED（同左） |
| AC-7 | **PARTIAL（漂移）**：alembic.ini/migrations py 已删、CLI 在位；`requirements.txt` alembic 依赖行残留未删（纠偏 T-23） |
| AC-8、9（补录） | 结构面 PASS（2026-10-20 核实已落码） |
| 注释级陈旧编号残留（快照/测试文字） | 不判 FAIL（语义不失真），纠偏 T-24 |
