# 任务清单：db-schema（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> 本文件记录「按什么顺序做」的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_db-schema/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。T 号沿用旧 `tasks.md` 原号（T-1~T-18），迁移轮起向后追加（组件内唯一、跨需求递增）。

## 历史轮归档（2026-09-07 ~ 2026-09-08，旧四文件时代的已闭环工作）[converged]

> 旧 `specs/db-schema/tasks.md` 的 T-1~T-18 逐项 [x] 归档于此（按 `.loop-state.json` 五轮组织），证据细节见 `specs/changes/20261020_db-schema/20261020_db-schema_report.md` 与 `review/review.md`。**其中 T-16 的「requirements.txt 去 alembic」子项与现码不符（漂移 D-1/偏差①），归档保留原文、不追改**——纠偏另立 T-23。

- [x] **T-1~T-9（Round 1，2026-09-07）Alembic 时代基线**：requirements.txt 加 alembic；`alembic.ini`、`migrations/env.py`、`script.py.mako`、`versions/0001_initial.py`（基线建表）；新增 `sql/schema.sql`（DDL 快照）；`database.py` 删 create_all + `_migrate_columns` 改 `_run_migrations()`（既有库 stamp）；新增 `tests/test_db_migration.py` 跑通（AC-1~AC-5）；收敛回写 design 偏差、状态置 done、更新 specs/README 索引。VERIFY PASS（pytest 3 passed）。
- [x] **T-10~T-13（Round 2~3，2026-09-07）表重命名**：0002 users→t_users、devices→t_devices + 索引重建；models `__tablename__` 改 t_*；既有库 stamp 链适配；schema.sql 最终态 + 测试 + AGENTS.md 命名现状。VERIFY PASS（AC-6，pytest 3 passed；Round 3 并入 alarms→t_alarms、repeat→repeat_mask、label→remark）。
- [x] **T-14~T-17（Round 3~4，2026-09-08）Flyway 风格纯 SQL 改造**：单一基线 `V20260908200824__init_schema.sql`（合并原多步迁移，直接建最终态）；`core/db_migrate.py` 运行器（schema_migrations 记账、时间戳排序、旧库护栏报错、CLI）；`database.py` 接入运行器；移除 Alembic（~~requirements.txt~~/alembic.ini/migrations py 含残留 0003——**requirements.txt 子项现码证实未执行**，见偏差①）；测试更新 + AGENTS.md + schema.sql 最终态。VERIFY PASS（pytest 4 passed）。
- [x] **T-18（Round 5，2026-09-08）命名规约定稿**：迁移文件命名 V+日期+时分秒+描述（`V<yyyymmddHHMMSS>__<描述>.sql`，版本号=时间戳）。VERIFY PASS（pytest 4 passed + CLI 冒烟已应用 `['20260908200824']`；grep 无 Alembic 残留——扫描范围为 py 文件，依赖行漏网记偏差①）。

## 20261020_db-schema 结构迁移 + 实现对齐

- [x] **T-19 [← 20261020_db-schema] 五件套落位**：`spec/`（spec.md F-1~F-6 + 不变量/约束、unittest.md TP-1~12、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md、quickstart.md、checklist.md、xiaozhi-esp32-server-api.md）+ 本 tasks + `review/review.md` + `.loop-state.json`。
- [x] **T-20 [← 20261020_db-schema] 实现对齐核实**（代码为事实源逐项 grep/read，禁跑命令）：AC-7 Alembic 移除条款与现码不符（requirements.txt 第 46~47 行依赖残留，git blame 1b0db5f 证实从未删）→ 偏差①/D-1，AC-7 标 PARTIAL；schema.sql/测试注释 V0003/V0001 陈旧引用 → 偏差②；REQ-2 Alembic 方案/「可回滚」/多步 onboarding/alembic_version DROP 均按现状口径重写并标废止（偏差③）；REQ-5「alarms 保持原名」按 Round 3 改裁修正（偏差④）；补录已落码未在册能力 AC-8（内外映射）/AC-9（惰性初始化+显式 url）及记账表结构、pool_pre_ping 入册；mcp 组件与 specs/README 的旧路径引用登记为跨组件收口项（偏差⑤）。
- [x] **T-21 [← 20261020_db-schema] 迁移自检**：REQ-1~6 全量映射 F-1~F-6（映射表见 spec.md 开头）；AC-1~7 编号零变更 + 新增 AC-8~9（向后追加带补录注记）；TP-1~12 首编号（旧 design §三 无 TP 号，用例组逐项映射）；命令归 quickstart、符号归 plan（F 正文零符号）；三方一致性（模型/迁移/快照）核对通过。运行级复跑：本轮按并行纪律未执行，记 SKIPPED(migration-round-no-exec)，承接 2026-09-08 历史 PASS。
- [ ] **T-22 [← 20261020_db-schema] 收口登记（本迁移 agent 无权限，归主流程/人工执行）**：共享索引 `specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 的 db-schema 行改指 `specs/specs/db-schema/`（状态按本对齐结论应为 implementing 而非 done）；旧目录 `specs/db-schema/` 处置（迁移后删除或标注 superseded）；`specs/specs/mcp/plan/*` 内 `specs/db-schema` 旧路径引用随 mcp 组件收口改指。
- [ ] **T-23 [← 20261020_db-schema] 纠偏：删除 requirements.txt alembic 残留**（偏差①/D-1，checklist DEC-1）：删 `xiaozhi-esp32-server/requirements.txt` 第 46 行注释与第 47 行 `alembic>=1.13.0`（纯配置改动、不动代码逻辑）；完成后 quickstart §2 Alembic 扫描三项全空、AC-7 补核为 PASS。**属代码/配置改动，须 implement 轮执行**（本轮禁改）。
- [ ] **T-24 [← 20261020_db-schema] 纠偏：注释级陈旧编号同步**（偏差②/DEC-2）：`sql/schema.sql` 头部与 t_alarms 注释的「V0003」「V<下一个序号>」措辞、`tests/test_db_migration.py` docstring 的「V0001/记账 0001」改指单一基线 `V20260908200824` 与时间戳口径；注释改动不动行为，可随 T-23 同轮顺做。**属代码文件改动，须 implement 轮执行**。

## 未闭环与下轮目标

- **V1 T-23/T-24 纠偏落地**：alembic 依赖行删除 + 注释同步（AC-7 由 PARTIAL 转 PASS 的唯一缺口）；随 implement 轮执行后按 quickstart §2 复扫。
- **V2 运行级复跑**：pytest 4 用例 + CLI 冒烟 + 内存库快照执行（quickstart §1/§3/§4，TP-1/4/7/8/9/11/12）——本轮 SKIPPED 的唯一验证缺口；历史证据 2026-09-08 全绿，环境前提见 quickstart 头部。
- **V3 T-22 索引与旧目录收口**：共享索引三处 + mcp 旧路径引用 + 旧 `specs/db-schema/` 目录处置，归主流程/人工执行（本迁移 agent 硬约束不动）。
- **V4 候选（非 AC）**:MySQL 方言迁移支持（F-4 边界「当前不做」，真切换时另走需求回流）。

## 20261028_specs-rewrite

- [x] 落盘结构重写（承接上轮已完成主体，本轮收口）：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-server-api.md）；缺的 checklists.md / integration-test.md 本轮补齐（integration-test.md 自 plan/unittest.md 按 IP/IT 改写，旧 TP/UT 映射见其文末）；specify 与 tasks/review 内全部旧路径引用改写；需求与判据零变更。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。
