# design.md — db-schema 公共·主纲（设计现状）

## SPEC 增量日志（需求↔设计回流）

（暂无增量；历史回流轨迹见「变更记录」与 changes 台账。）

## 0. 技术方案总览与设计思想

- **迁移机制**：Flyway 风格纯 SQL 版本化迁移（`V<时间戳>__<描述>.sql`）+ 内置零依赖运行器（`core/db_migrate.py`）记账 `schema_migrations`；REQ-2 原 Alembic 方案被 REQ-6 取代（用户裁定），「可回滚」修正为**前向-only、回退=写新迁移**。
- **单一基线**：既有库多步推断与 `alembic_version` 清理条款废止（Round 4「单一基线 + 重新初始化」）；外部建表缺记账 → init 补记基线不重复建表；旧库（users/devices/alarms）拒绝自动迁移并抛错。
- **幂等护栏**：同库重复 init 状态不变；旧建表/补列路径移除，schema 演进唯一入口是版本化迁移。
- **命名规范**：t_* 表名 + MySQL 保留字消除（repeat/label→repeat_mask/remark），内外字段映射收敛在访问层（对外 JSON 不暴露内部列名）。
- **访问层**：未初始化访问惰性自愈 init、显式连接串优先；双方言（SQLite 开发 / MySQL 生产）。
- **已知漂移（待纠偏）**：`requirements.txt` 残留 alembic 依赖行与 AC-7 不符（纠偏任务 T-23 登记）。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `design.md` 重排；章节编号沿袭原文，§0 为新增总览位。）

> 本文是服务端数据库表设计与迁移管理组件的技术主纲（「怎么做」的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-server-api.md`（服务端侧契约：db_migrate 行为、schema_migrations 记账、迁移命名规约、偏差记录）、`data-model.md`（表/字段/索引/迁移与回滚）、`quickstart.md`（端到端验证命令，唯一命令落点）、`checklist.md`（决策确认区，历史裁定留档，当前无未闭环 DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-20 迁移时点核实），公共红线以子工程 `xiaozhi-esp32-server/AGENTS.md` 为准——其 §数据库 schema 演进（Flyway 风格纯 SQL 迁移，强制）与命名规范（t_ 前缀、禁 MySQL 保留字）即本组件的现状规约载体（AGENTS.md 第 99~109 行）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**；总纲 §6.2「基础设施优先复用第三方」存在**已登记的偏离**（自研迁移运行器，用户裁定），见 §4 与 checklist 历史决策摘要。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | Python 3.10（服务端 `xiaozhi-esp32-server`，测试产物 cpython-310 佐证），SQLAlchemy>=2.0 ORM |
| 目标平台 | 服务端进程（aiohttp HTTP + WebSocket）；默认库 SQLite（`data/xiaozhi.db`），MySQL 可切换（连接串三级优先级） |
| 主要依赖 | SQLAlchemy 2.x（engine/inspect/text）；**迁移零第三方依赖**（stdlib os/re + SQLAlchemy 核心能力）；pytest（tests/） |
| 存储 | SQLite 单文件（默认）；记账表 `schema_migrations` 与业务表同库 |
| 测试框架 | pytest（`tests/test_db_migration.py`，4 用例：fresh 终态/补记基线/旧库拒绝/URL 解析）；静态断言（grep）+ 内存库执行（quickstart §4） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：启动一次性迁移、脚本+记账同事务、pool_pre_ping 活性检查 |
| 约束（AGENTS 红线） | ① 表名 `t_` 前缀小写下划线；② 字段名禁 MySQL 保留字（repeat→repeat_mask、label→remark）；③ 禁改已应用迁移文件；④ 前向-only（无 down，回退=写新迁移）；⑤ `sql/schema.sql` 与迁移链手工保持同步；⑥ 迁移 SQL 为 SQLite 方言，MySQL 需按方言扩展（当前不做）；⑦ 命名变更须同步 models/迁移/schema.sql 三处 |
| 规模/范围 | 快照 1 份 + 基线迁移 1 个 + 运行器 `core/db_migrate.py`（约 160 行）+ 接入 `core/user/database.py`；表 3 张业务表 + 1 记账表；不涉及 embedded/mobile/manager-api、不改产品功能行为 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_db-schema/              # 需求台账（旧四文件原文 + 各轮 changelog 分节留档 + 完成报告）
│   └── specs/db-schema/                         # 本组件五件套
├── xiaozhi-esp32-server/                        # 唯一涉及子工程（Python 服务端）· 对应 xiaozhi-esp32-server-api.md
│   ├── sql/schema.sql                           # 最终态 DDL 快照（F-1；手工同步纪律）
│   ├── sql/migrations/V20260908200824__init_schema.sql  # 单一基线迁移（F-2）
│   ├── core/db_migrate.py                       # Flyway 风格零依赖迁移运行器 + CLI（F-2/F-3）
│   ├── core/user/database.py                    # 引擎/会话/连接串解析 + _run_migrations 接入（F-3/F-4/F-6）
│   ├── core/user/models.py                      # ORM 运行时事实源：t_users/t_devices/t_alarms（F-5/F-6）
│   ├── core/http_server.py                      # 启动接线点 init_db(config)（AC-2）
│   ├── core/api/alarm_handler.py、
│   │   core/providers/tools/device_mcp/mcp_handler.py  # 对外 repeat/label ↔ 内部列映射消费点（F-6/AC-8）
│   ├── tests/test_db_migration.py               # 行为断言用例组（TP-1/7/8/9/12）
│   └── AGENTS.md                                # 工程事实与命名红线（§数据库 schema 演进）
└── xiaozhi-esp32-embedded2/ 等                  # 不涉及（本组件纯服务端）
```

## 3. 宪法符合性门禁（沿用迁移前核对结论）
- 命名红线：t_* 表名、repeat_mask/remark 列名、ix_t_* 索引全部落码（AGENTS.md 强制条款 / spec F-5），无违反。
- 演进纪律：单一基线 + 禁改已应用文件 + 前向-only 均写入运行器约定与 AGENTS.md（spec F-2 不变量），无违反。
- 复用第三方（总纲 §6.2）：**偏离已登记**——迁移运行器自研而非 Alembic/Flyway，系 2026-09-08 用户裁定（零第三方依赖、与重新初始化决定配套）；偏离理由与候选取舍记 §4 与 checklist 历史决策摘要，不视为未处置违规。
- 漂移登记：`requirements.txt` alembic 依赖行残留（AC-7 PARTIAL）为本组件对 AGENTS.md 第 99 行「无第三方迁移依赖」事实描述的**唯一现码违背点**，纠偏任务 T-23；其余条款现码全部符合。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（纯文档迁移 + 漂移登记）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 迁移运行器 `core/db_migrate.py` 自研（约 160 行：发现/切分/事务应用/记账/onboarding/拒绝护栏/CLI） | schema 演进需版本化、自动应用、可手动触发，且随「重新初始化」决定大幅简化为单基线护栏模型 | 候选① Alembic：曾引入（Round 1~2）并于 Round 3 由**用户裁定移除**——嫌 env.py/programmatic stamp/alembic.ini 装配重、py 迁移引入运行时依赖；候选② Flyway：Java 生态，Python 服务端不适用。自研面收敛在「按时间戳发现 + 行尾分号切分 + 脚本记账同事务」三点，语义与 Flyway 对齐（前向-only、已应用不可改）。已知局限如实记录：不支持含分号的触发器/存储过程体、MySQL DDL 非事务需切换时注意——记于运行器 docstring 与本表，如触发再升级 |

- 可测性现状：迁移行为已有 host 级 pytest 对真实 SQLite 临时库的行为断言（非关键词断言），无进一步改进项；连接解析/CLI 冒烟判据归 quickstart。

## 5. 变更记录

- 20261020_db-schema 自旧 `specs/db-schema/`（requirements.md / spec.md / design.md / tasks.md / .loop-state.json）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，表结构与迁移数据模型归 `data-model.md`，db_migrate 行为/记账/命名规约归 `xiaozhi-esp32-server-api.md`，验证命令归 `quickstart.md`，历史技术决策归 `checklist.md` 摘要节；并**按当前实现重新对齐**：REQ-2 Alembic 表述废止改记纯 SQL 现状（映射表注）、「可回滚」修正为前向-only、既有库多步推断与 alembic_version 清理条款标注随 Round 4 废止、AC-7 依赖移除条款核实为漂移（PARTIAL，偏差①记 api 文件）、补录 AC-8/AC-9 两现状能力。设计口径变更点逐条见 `xiaozhi-esp32-server-api.md` 偏差段。
