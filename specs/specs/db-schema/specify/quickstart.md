# quickstart.md — db-schema 公共·可运行端到端验证

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./quickstart.md` 平移；历史看 git。）

> 各 AC/TP 的执行命令与环境纪律的**单一归宿**（spec/testpoints 只留指针，不复制命令）。pytest/CLI 类命令在 `xiaozhi-esp32-server/` 目录执行（Python 3.10 venv，依赖 `requirements.txt`，需 `SQLAlchemy` 可导入）；sqlite3 类判据需系统 `sqlite3` CLI。**2026-10-20 迁移对齐轮按并行纪律未执行任何构建/测试/连库命令**——下文运行级命令均为「待复跑」状态，历史执行证据见 §5；结构面判据（grep/read）为本轮实际核实手段。

## 1. pytest 行为断言主闸（AC-2/3/4/5/6 · TP-1/7/8/9/12）【运行级，本轮 SKIPPED】

```bash
cd xiaozhi-esp32-server && pytest tests/test_db_migration.py -v
# 期望 4 passed：
#   test_fresh_db_migrates_to_final_state          终态三表+记账表、旧表名/alembic_version 不存在、
#                                                  索引 ix_t_*、扩展列在位、repeat_mask/remark 且无 repeat/label、
#                                                  记账={20260908200824}；同库二次 init 幂等（含 AC-9 显式 url 通道）
#   test_existing_t_tables_without_records_gets_recorded  t_* 无记账→补记基线不重复建表（AC-3/5）
#   test_legacy_db_requires_reinit                 旧表→RuntimeError（文案含「旧版数据库表」）（AC-5）
#   test_get_database_url_mysql_env                环境变量优先解析 MySQL URL（AC-4）
```

- 环境前提：临时目录可写（用例自建/自删 SQLite 临时文件）；不连真实 `data/xiaozhi.db`。
- 不可达/未跑时记 `SKIPPED(env)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**。

## 2. 结构断言组（静态扫描类 AC 判据；符号真源见 xiaozhi-esp32-server-api.md / data-model.md）

```bash
cd xiaozhi-esp32-server
# AC-3（TP-9 结构面）：直建表/手工补列路径已移除——生产码零命中（注释与测试模拟用例除外）
grep -nE "Base\.metadata\.create_all|_migrate_columns" core/user/database.py        # 期望空
# AC-4（TP-12 结构面）：连接串三级优先级 + 显式 url 通道
grep -nE "XIAOZHI_DATABASE_URL|def get_database_url|def init\(self, config" core/user/database.py
# AC-6（TP-10）：最终态表名/列名三点一致
grep -rnE "__tablename__|repeat_mask|remark" core/user/models.py
grep -cE "t_users|t_devices|t_alarms" sql/schema.sql sql/migrations/V20260908200824__init_schema.sql
# AC-7（TP-3）：Alembic 移除扫描——前两项须为空；requirements 项当前命中=漂移证据（T-23 纠偏后须为空）
ls alembic.ini migrations 2>/dev/null                                               # 期望空（目录/文件不存在）
grep -rn "alembic" --include="*.py" core/ | grep -v __pycache__                     # 期望空
grep -ni "alembic" requirements.txt                                                 # 现状命中第 46~47 行（漂移 D-1）
# AC-2（TP-1 结构面）：启动接线点 + 运行器接入
grep -nE "init_db" core/http_server.py | head -2
grep -nE "run_migrations|db_migrate" core/user/database.py
# AC-8（TP-5）：内外字段映射不变量
grep -nE '"repeat": self\.repeat_mask|"label": self\.remark|repeat_text' core/user/models.py
grep -nE 'alarm\.get\("repeat"\)|alarm\.get\("label"\)' core/providers/tools/device_mcp/mcp_handler.py core/api/alarm_handler.py
# AC-9（TP-6）：惰性初始化守卫
grep -nE "if self\._(engine|session_factory) is None" core/user/database.py
```

- 判定口径：断言以 grep 命中/为空计数为准；事务性、幂等、拒绝等行为**必须**以 §1 pytest 对真实库的行为断言收尾，静态 grep 仅作结构面初筛（禁止以关键词命中冒充机制验证）。

## 3. CLI 冒烟（AC-2/7 · TP-4）【运行级，本轮 SKIPPED】

```bash
cd xiaozhi-esp32-server
XIAOZHI_DATABASE_URL="sqlite:////tmp/dbschema_smoke.db" python -m core.db_migrate
# 期望：输出「已应用迁移 V20260908200824__init_schema」→「当前已应用版本: ['20260908200824']」「待应用版本: 无（已是最新）」
# 复跑一次：应显示无新迁移可应用（幂等）；验证后 rm /tmp/dbschema_smoke.db
```

- 环境前提：`/tmp` 可写；不指向真实 `data/xiaozhi.db`。

## 4. 快照可执行性与三方一致性（AC-1 · TP-2/TP-11）

```bash
cd xiaozhi-esp32-server
# 4a. 内存库执行快照（运行级，本轮 SKIPPED；需 sqlite3 CLI）
sqlite3 ":memory:" < sql/schema.sql ".tables"
# 期望输出 t_alarms t_devices t_users（快照即建库参考）
# 4b. 快照 vs 基线迁移 schema 语义 diff（运行级，本轮 SKIPPED）
sqlite3 ":memory:" ".read sql/schema.sql"   ".schema t_" > /tmp/snap.sql
sqlite3 ":memory:" ".read sql/migrations/V20260908200824__init_schema.sql" ".schema t_" > /tmp/mig.sql
diff <(tr -s ' \n' ' ' < /tmp/snap.sql) <(tr -s ' \n' ' ' < /tmp/mig.sql)   # 期望仅空白/注释级差异
# 4c. 三方核对（结构面，本轮已执行）：sql/schema.sql ↔ sql/migrations/V20260908200824__init_schema.sql ↔ core/user/models.py
```

- 已知注释级偏差（不影响判据，纠偏 T-24）：`sql/schema.sql` 头部与 t_alarms 注释仍引用「V0003 重命名」「V<下一个序号>」旧编号口径、`tests/test_db_migration.py` docstring 仍写「V0001 基线/记账 0001」——对应迁移文件已不存在（并入单一基线）。

## 5. 历史执行证据（非本轮结论）

- 2026-09-08 Round 5（旧 `.loop-state.json` 归档）：`pytest 4 passed` + CLI 冒烟（已应用版本 `['20260908200824']`）；grep 无 Alembic 残留的断言范围当时为 py 文件（requirements.txt 依赖行残留即本组件漏网漂移 D-1，2026-10-20 对齐核实）。
- 各轮 VERIFY 逐轮结论见 `specs/specs/db-schema/review/review.md`。

## 变更记录

- 20261020_db-schema 迁移新建：命令自旧 `spec.md` 验证手段与 `design.md` §三测试计划迁入，按五件套口径重组；新增 §4 快照比对法与 §2 的 AC-8/9/漂移 D-1 判据；全部运行级命令标注本轮未跑（诚实纪律），不提供未落地项（F-5 类比）判据——本组件无未落地 F 条目，仅 AC-7 含 PARTIAL 条款。

## 工程约束（自 spec.md「工程约束（构建/验证纪律）」迁入，20261028_specs-rewrite）

- **命名红线（AGENTS.md 强制）**：表名 t_ 前缀、小写下划线；字段名不得使用 MySQL 保留字/拟关键字，命名变更须同步模型/迁移/快照三处。范围见 `specs/specs/db-schema/plan/xiaozhi-esp32-server-api.md`。
- **基础设施选型（总纲 §6.2 偏离记录）**：迁移运行器为自研轻量实现（零第三方依赖），系 2026-09-08 用户裁定、弃用此前引入的 Alembic；偏离理由与取舍见 ./design.md §4 与 ./checklists.md 历史决策摘要。
- **范围边界（非目标）**：不改任何产品功能行为（闹钟/表情/时钟等业务逻辑）；不涉 embedded/mobile/manager-api；不生成 MySQL 迁移（方言扩展留待切换时）；不做旧版库自动迁移（拒绝并要求重建）。
- 变更记录：
  - 20261020_db-schema 新增（承旧「范围」章节 + AGENTS.md 联动 + §6.2 偏离登记）
