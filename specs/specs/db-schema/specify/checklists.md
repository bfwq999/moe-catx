# 确认区（CHK 澄清 + DEC 决策）：db-schema（服务端数据库表设计与迁移管理）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。
> **20261028_specs-rewrite 注记**：按新规范（specify/ 单目录）由旧 `spec/checklists.md` + `plan/checklist.md` 合并落盘；历史 CHK/DEC 已全部闭环回写，无待答项。

（暂无待澄清/待决策分节。历史闭环留痕摘要：）

- **20261020_db-schema 迁移对齐 DEC-1 AC-7 漂移处置（alembic 依赖残留）**：迁移核实现码 `xiaozhi-esp32-server/requirements.txt` 仍含 `alembic>=1.13.0` 及旧注释（git blame：06df48d 2026-09-08 删 alembic.ini/migrations/ 时未删依赖行——旧 T-16 与 Round 5「grep 无残留」记载仅覆盖 py 范围）。裁定：**保留 AC-7 原号原判据、状态标 PARTIAL（漂移）**，纠偏=删除依赖行（纯配置改动，登记 T-23 待 implement 轮执行），不回改历史留档；不修订判据迁就漂移、不迁移轮顺带删码。组件状态据此定 implementing。（回写：`./spec.md` AC-7/F-2、`./xiaozhi-esp32-server-api.md` 偏差①、`../tasks/tasks.md` T-23 与未闭环节、`.loop-state.json`）
- **20261020_db-schema 迁移对齐 DEC-2 注释级陈旧编号处置**：`sql/schema.sql` 头部与 `tests/test_db_migration.py` docstring 中「V0001/V0003/多步迁移」措辞为已删除的多步迁移时代残留文字，语义不失真（AC-1/AC-7 判据均不受影响）。裁定：登记纠偏 T-24（改指单一基线与时间戳口径），不立 AC、不判 FAIL。（回写：`./quickstart.md` §4 已知偏差注记、`../tasks/tasks.md` 未闭环节）
- **20261020_db-schema 迁移对齐 DEC-3 已废止历史条款处置**：旧 design §七 的既有库多步版本推断（`_infer_applied`）、「残留 alembic_version → DROP」onboarding、REQ-4 的 Alembic batch ALTER——均随 Round 4「单一基线 + 重新初始化」用户决定失去载体。裁定：F 正文按现状口径重写，原文在需求台账按轮留档、spec 内标注废止而非删除。（回写：`./spec.md` F-3/映射表、`./data-model.md` §4 变更记录）
- **已闭环决策摘要（历史留档，非待答项）**：① 弃 Alembic 改 Flyway 风格纯 SQL + 自研运行器（2026-09-08 用户裁定，Round 3 / REQ-6；总纲 §6.2 基础设施复用原则的显式偏离，候选 Alembic 与 Flyway 均被否，零第三方依赖优先，取舍详情见 `./design.md` §4）；② 重新初始化、迁移链合并单一基线（2026-09-08，Round 4：改名过程迁移删除、旧版表不自动迁移，检测到即 RuntimeError 要求删库重建）；③ 迁移命名 `V<yyyymmddHHMMSS>__<描述>.sql`（2026-09-08，Round 5：版本号=创建时间戳、`int(version)` 排序即时间序）；④ alarms 统一 `t_alarms` + 保留字列改名（2026-09-07 Round 3 补充裁定，推翻 REQ-5 原文「保持原名」；对外 JSON 键 `repeat`/`label` 不变——内外映射后升格 AC-8）；⑤ 布尔列显式 `server_default`（Round 1 偏差确认：`is_active`/`enabled`→1、`is_default`→0）。
- **20261020_db-schema 结构迁移轮（无待澄清项）**：旧四文件 → 聚合根五件套仅组织重切（REQ→F 映射表见 `./spec.md` 开头）与实现符号分层下沉；三处现状对齐（REQ-2 Alembic 表述被 REQ-6 取代并按现状修正「可回滚」口径、REQ-5 alarms 条款按 Round 3 修订改记、内外映射/访问层护栏补录为 AC-8/9）均属人工批准的迁移范围；核查结论：AC-1~7 编号全保留，新增 AC-8~9 均有既有落码行为支撑，已废止历史条款标注废止而非删除，漂移项（AC-7）如实标 PARTIAL。（过程查 git 与 `specs/changes/20261020_db-schema/`）
