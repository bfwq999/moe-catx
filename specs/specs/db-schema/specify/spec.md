# 需求清单（全貌）：db-schema（xiaozhi-esp32-embedded2）

status: implementing（REQ-1~6 对应 F-1~F-6 中，唯 AC-7「Alembic 依赖移除」条款与现码不符——`requirements.txt` 仍含 alembic 依赖行（20261020_db-schema 对齐核实，git blame 证实从未删除），已登记纠偏任务 T-23；运行级验证本轮 SKIPPED，承接 2026-09-08 历史 PASS 待复跑）

索引：
- 需求台账（原始需求留档 + 完成报告）：`specs/changes/20261020_db-schema/`（旧 `specs/db-schema/` 四文件的背景/REQ-1~6 原文与 2026-09-07~09-08 五轮 changelog 按轮分节迁入，不丢失追溯）
- 设计（怎么做）：`./`（design.md 主纲 / data-model.md 表与迁移数据模型 / xiaozhi-esp32-server-api.md 服务端契约 / quickstart.md 端到端验证）——**实现符号（路径/文件名/函数名/常量/配置键）的单点真源在 specify/ 设计份，本清单只引用不定义**
- 任务（按什么顺序做）：`../tasks/tasks.md`（按需求 ID 分节）
- 评审留档：`../review/review.md`；每轮 VERIFY 明细：`../.loop-state.json`

> **结构迁移口径（2026-10-20）**：本组件自旧四文件结构（`requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入聚合根五件套，并**按当前实现重新对齐**：REQ-2 的 Alembic 方案表述已被 REQ-6（Flyway 风格纯 SQL + 内置迁移运行器）取代，「可回滚」口径按现状修正为「前向-only、回退=写新迁移」；旧 design §七 的既有库多步推断与 `alembic_version` 表清理条款随 Round 4「单一基线 + 重新初始化」决定废止（正文按现状口径重写，历史原文见需求台账）。需求条目按**能力域**单一维度重切为 F-1~F-6；**AC-1~7 编号全部保留原号**，下游 plan/tasks/review 的 AC 引用不受影响；新增 AC-8~9（向后追加，迁移对齐补录）。
>
> **正文即现状**：各 F/P 条目正文为该条目**当前最终设计的完整描述**，读者只读正文即得全貌；末尾变更记录仅为需求 ID 回链日志。

## 范围与非目标

- **范围**：xiaozhi-esp32-server 表设计快照（`sql/schema.sql`）+ Flyway 风格版本化纯 SQL 迁移（`sql/migrations/V<时间戳>__<描述>.sql` + 内置运行器 `core/db_migrate.py` 记账 `schema_migrations`）+ 演进入口统一与幂等/拒绝护栏 + 双方言连接能力 + t_* 命名规范与 MySQL 保留字消除 + 内外字段映射与访问层护栏。
- **非目标**：Alembic 依赖（已被 REQ-6 内置零依赖运行器取代，requirements.txt 残留行属纠偏任务 T-23）；回滚迁移（前向-only，回退=写新迁移）；既有库多步自动推断迁移（Round 4 裁决废止，改「单一基线 + 重新初始化」）；账户密码等业务语义（归账户功能）。

## 需求追溯（旧 REQ → F 映射）


| 旧 REQ | 去处 | 处置理由 |
| --- | --- | --- |
| REQ-1 | **F-1 表设计单一事实源快照** | 快照文件承载评审与新库参考，独立能力域 |
| REQ-2、REQ-6 | **F-2 版本化纯 SQL 迁移与启动自动应用** | REQ-2（Alembic）已被 REQ-6 取代：版本化/自动应用的**意图**保留、落地方式换为内置零依赖运行器（2026-09-08 用户裁定）；「可回滚」按现状修正为前向-only |
| REQ-3 | **F-3 schema 演进入口统一与幂等护栏**（AC-3、AC-5） | 移除旧建表/补列路径与幂等/拒绝语义同域 |
| REQ-4 | **F-4 双方言连接能力保持**（AC-4） | 连接解析优先级独立能力域；SQLite 方言迁移的 MySQL 边界随 REQ-6 并入本条口径 |
| REQ-5 | **F-5 命名规范落地与保留字消除**（AC-6） | t_* 表名 + repeat_mask/remark 列名同域 |
| REQ-5/REQ-6 的 design 注记（未立 AC 承载的现状能力） | **F-6 内外字段映射与访问层护栏（补录）** | 迁移对齐补录：内外映射不变量、惰性初始化/显式连接串覆盖均已落码，旧清单无对应 AC（新增 AC-8/AC-9） |


## 组件契约与不变量


- **双事实源分工**：ORM 模型为运行时事实源，迁移 SQL 链为演进事实源，快照文件为最终态评审参考（三者语义一致，快照靠手工同步）（20261020_db-schema，承 REQ-1/3/6）。
- **已应用迁移不可变更**：迁移按版本号判定只执行一次，修改已应用文件不生效；新增变更只能追加新文件（20261020_db-schema，承 REQ-6）。
- **前向-only**：不提供 down；回退=写新迁移（20261020_db-schema，承 REQ-6；修正 REQ-2 原文「可回滚」表述）。
- **旧版表结构不做自动迁移**：检测到无 t_ 前缀历史表即拒绝并要求重新初始化（20261020_db-schema，承 REQ-6 Round 4 决定，2026-09-08 用户裁定）。
- **库内列名改名对外不可见**：对外 JSON 契约字段键保持 `repeat`/`label`，内外映射由模型与 handler 承载（20261020_db-schema，承 REQ-5/6 design 注记，本次升格为 AC-8）。
- **不改变任何产品功能行为**：只改 schema 的「定义与演进方式」（20261020_db-schema，承旧「范围」章节）。


## 需求条目


> **切分维度：能力域**（单一维度；工程约束单列小节、不占 F 号）。
> **符号口径**：F 正文与 AC 判定句只写可观测结果与行为语义；实现符号（路径/函数名/常量名/配置键）仅在 AC「验证手段」括注中出现、单点真源在 specify/ 设计份。

### F-1 表设计单一事实源快照

系统须提供一份独立的、可读的数据库表设计 SQL 快照文件，集中描述当前所有表（用户、设备、闹钟三张 t_* 表）的表名、字段、类型、约束、索引与注释，作为表设计**最终态的评审参考与新库建库参考**；快照与迁移链最终态语义一致（人工同步纪律），与 ORM 运行时定义一致。设备在线状态**不入库**（由实时连接推导，历史 status 列已废弃、不入快照）。

**验收标准**：
- **AC-1（REQ-1）**：存在表设计快照文件，含 `t_users` / `t_devices` / `t_alarms` 三表完整 DDL（字段/类型/约束/索引与 ORM 模型一致，含 `repeat_mask`/`remark` 列名，且含头部说明注释）。验证手段：人工核对 `xiaozhi-esp32-server/sql/schema.sql` 与 `core/user/models.py` 逐项一致；空库可执行建表（sqlite3 内存库比对法见 quickstart §4）。**状态：PASS（结构面，2026-10-20 核对；快照头部注释存在 V0003/V0001 历史编号残留引用，属注释级陈旧文字，语义不失真，纠偏记 T-24）。**
- 变更记录：
  - 20261020_db-schema 新增本条（原 REQ-1，2026-09-07 Round 1 落地；AC-1 原号保留）

### F-2 版本化纯 SQL 迁移与启动自动应用

schema 演进须以**版本化的纯 SQL 迁移脚本**管理（Flyway 风格：版本号=创建时间戳、按时间排序、前向-only），由服务端内置的**零第三方依赖迁移运行器**执行；应用启动时自动将数据库迁移至最新版本，每个脚本与其版本记账记录在同一事务内提交；版本记账存于库内专用记账表。可手动触发迁移并查看已应用/待应用状态。迁移 SQL 当前为 SQLite 方言（默认库）；切换 MySQL 需按方言扩展迁移脚本（当前不做，见 F-4）。

- **禁止修改已应用过的迁移文件**（按版本号判定，改了也不生效）；新增变更=追加新时间戳文件。
- 语句切分按行尾分号断言（不支持含分号的触发器/存储过程体，如需再升级）。

**验收标准**：
- **AC-2（REQ-2/REQ-6）**：启动初始化入口经内置运行器自动应用全部未应用迁移并记账；全新库建表至最新态、记账=单一基线。验证手段：pytest fresh 用例断言四表存在且 `schema_migrations` 记账={20260908200824}（`tests/test_db_migration.py::test_fresh_db_migrates_to_final_state`）；启动接线点 grep `core/http_server.py` 的 `init_db(config)` 调用。**状态：PASS（结构面 2026-10-20；运行级 2026-09-08 pytest PASS，本轮未复跑记 SKIPPED，见 quickstart §1 环境前提）。**
- **AC-7（REQ-6）**：迁移为 Flyway 风格纯 SQL、单一基线（命名 V+日期+时分秒+描述）；Alembic 时代产物（`alembic.ini`、`migrations/` py 迁移目录）已全部移除且 grep 无残留；`python -m core.db_migrate` 可手动触发并打印已应用/待应用状态。**状态：PARTIAL（漂移）——`alembic.ini` 与 `migrations/` 已删（现码目录不存在，git 06df48d 证实）、CLI 在位、命名合规；但 `xiaozhi-esp32-server/requirements.txt` 仍含 `alembic>=1.13.0` 依赖行及其注释（git blame 证实 1b0db5f 加入后从未删除，与旧 T-16/AC-7「去依赖」断言不符）；纠偏=删该两行，登记 T-23，本条其余条款维持 PASS。**
- 变更记录：
  - 20261020_db-schema 新增本条（原 REQ-2/REQ-6，2026-09-07~09-08 Round 1/3/4/5 落地；REQ-2 的 Alembic 方案被 REQ-6 取代，「可回滚」表述按现状修正为前向-only；AC-7 的 Alembic 依赖移除条款经 2026-10-20 对齐核实**未满足**，如实标 PARTIAL）

### F-3 schema 演进入口统一与幂等护栏

初始化路径**不得**再使用 ORM 元数据直接建表或零碎手工 ALTER 补列——schema 演进统一由 F-2 的迁移链负责；迁移对既有数据库**幂等**（重复初始化不报错、不重复建表、数据保留）。护栏口径（现状，单一基线时代）：

- t_* 表已存在但无迁移记账（外部/手工建表）→ **补记基线**后继续，不重复建表；
- 检测到旧版表结构（无 t_ 前缀的 `users`/`devices`/`alarms`）→ **报运行时错误并拒绝**，要求备份后删库重新初始化（不做旧库自动迁移，2026-09-08 用户裁定）；
- 旧 design 的「既有库多步版本推断 + 清理 Alembic 残留记账表」条款随单一基线决定**废止**（历史原文见需求台账）。

**验收标准**：
- **AC-3（REQ-3）**：初始化代码不含直接建表与手工补列逻辑；重复初始化幂等不报错。验证手段：grep `core/user/database.py` 无 `Base.metadata.create_all` 调用与 `_migrate_columns` 定义（仅允许注释/测试模拟用例出现）；pytest 重复 init 用例（`test_fresh_db_migrates_to_final_state` 第二段）。**状态：PASS（结构面；运行级同 AC-2 口径）。**
- **AC-5（REQ-3/REQ-6 幂等与护栏）**：t_* 无记账 → 补记基线不重复建表；旧版表 → 报 `RuntimeError` 要求重新初始化。验证手段：pytest 两个对应用例（`test_existing_t_tables_without_records_gets_recorded`、`test_legacy_db_requires_reinit` 断言异常文案含「旧版数据库表」）+ `core/db_migrate.py` 的 `_check_legacy`/补记分支代码审查。**状态：PASS（结构面；运行级同 AC-2 口径）。**
- 变更记录：
  - 20261020_db-schema 新增本条（原 REQ-3 与 AC-5 原号保留；「清理 alembic_version」历史条款标注废止，非删除追溯）

### F-4 双方言连接能力保持

保留既有数据库连接能力：默认 SQLite；可经环境变量 `XIAOZHI_DATABASE_URL` 或配置项 `config.database.url` 切换（优先级：显式传入 > 环境变量 > 配置 > 默认 SQLite）。连接串解析与初始化入口解耦，初始化支持显式连接串覆盖（供测试与多环境）。迁移 SQL 为 SQLite 方言（REQ-6 口径并入本条），MySQL 方言语义（BOOLEAN/AUTOINCREMENT 差异）在快照与迁移文件头注明、当前不生成 MySQL 迁移。

**验收标准**：
- **AC-4（REQ-4）**：连接串按优先级解析；默认 SQLite 路径可用；MySQL URL 解析正确。验证手段：pytest `test_get_database_url_mysql_env`（环境变量优先）+ 代码审查 `core/user/database.py::get_database_url` 三级优先级 + 默认 sqlite 路径断言（判据见 quickstart）。**状态：PASS（结构面；运行级同 AC-2 口径；注：REQ-4 原文的 Alembic batch ALTER 要求已随 REQ-6 换替代换失效，本 AC 按现状纯 SQL 方言口径承载）。**
- 变更记录：
  - 20261020_db-schema 新增本条（原 REQ-4，2026-09-07 Round 1 落地；SQLite batch ALTER 细节随 Alembic 移除而失效，方言兼容口径改记「迁移 SQL 为 SQLite 方言、MySQL 需按方言扩展」）

### F-5 命名规范落地与保留字消除

按子工程 AGENTS.md 命名规范，表名统一 t_ 前缀（`t_users`/`t_devices`/`t_alarms`——闹钟表经 Round 3 修订统一纳入，推翻 REQ-5 原文「保持原名」）、索引统一 `ix_t_*` 前缀；字段名不得使用 MySQL 保留字/拟关键字：`repeat` → `repeat_mask`、`label` → `remark`，并在基线建表时即采用新列名（因 2026-09-08 重新初始化决定，改名过程迁移已删除，最终态直接落基线）。

**验收标准**：
- **AC-6（REQ-5）**：最终态表名 `t_users`/`t_devices`/`t_alarms`，索引 `ix_t_users_*`/`ix_t_devices_*`/`ix_t_alarms_*`，闹钟表列为 `repeat_mask`/`remark`（无 `repeat`/`label` 列名）。验证手段：pytest `_assert_final_state` 断言（表/索引/列名/反列名四组）；ORM `core/user/models.py` `__tablename__` 与列定义 grep 一致；快照与基线 SQL grep 一致。**状态：PASS（结构面，2026-10-20 复核；运行级同 AC-2 口径）。**
- 变更记录：
  - 20261020_db-schema 新增本条（原 REQ-5/AC-6 原号保留；正文按现状修正 REQ-5 原文「alarms 保持原名」——Round 3 已改 `t_alarms`，漂移修正记 review 与 loop-state）

### F-6 内外字段映射与访问层护栏（迁移对齐补录）

库内列名改名（F-5）**对外不可见**：REST/MCP/序列化输出的对外 JSON 字段键保持 `repeat`/`label`，由模型序列化与设备/接口 handler 做内外映射；序列化另提供可读周期文本扩展。数据访问层须**惰性自愈**：引擎/会话工厂未初始化时访问即自动完成初始化（含迁移）；初始化支持显式连接串最高优先覆盖（测试/多环境通道）。SQLite 多线程（aiohttp 线程池）与连接活性（断线重检）为既有运行保障，归服务端契约文档承载。

**验收标准**：
- **AC-8（新增，绑 F-6，20261020_db-schema 迁移对齐补录）**：序列化对外键为 `repeat`/`label`（另含 `repeat_text` 可读文本），值取自 `repeat_mask`/`remark`；REST 与 MCP handler 读写对外键并映射至内部列，内外映射不泄漏内部列名到 JSON。验证手段：grep `core/user/models.py::Alarm.to_dict`（`"repeat": self.repeat_mask`、`"label": self.remark` 两行）与 `core/api/alarm_handler.py`、`core/providers/tools/device_mcp/mcp_handler.py` 的 `repeat`/`label` 取用点；JSON 输出键断言以代码审查 + 序列化函数审查为判据。**状态：PASS（结构面，2026-10-20 核实已落地；旧清单以 design 注记承载、未立 AC，本次升格补录）。**
- **AC-9（新增，绑 F-6，20261020_db-schema 迁移对齐补录）**：未初始化时经引擎/会话访问入口自动完成初始化与迁移；显式传入连接串优先于环境变量/配置/默认。验证手段：grep `core/user/database.py` 的 `engine`/`get_session` 属性内「未初始化即 init」守卫分支与 `init(url=...)` 参数优先级；pytest fresh 用例即以显式临时库 URL 驱动（`db.init(url=url)`）。**状态：PASS（结构面，2026-10-20 核实已落地；旧清单无承载，本次补录）。**
- 变更记录：
  - 20261020_db-schema 新增本条（迁移对齐补录：两能力已落码但旧四文件清单未承载；判据代码点 2026-10-20 grep 核实）


## 流程描述


### P-1 建库与迁移主流程（现状）

进程启动 [F-2] → 连接串按优先级解析 [F-4] → 建引擎/会话工厂（含方言连接参数）[F-4] → 执行迁移：检测旧表拒绝 [F-3] → 建记账表 → t_* 无记账补记基线 [F-3] → 按版本升序逐脚本应用（脚本+记账同事务）[F-2] → 最终态 = 快照语义 [F-1]；业务读写经 ORM（t_* 表名、保留字列名）[F-5]，对外序列化走内外映射 [F-6]。
- 对应测试：TP-1、TP-2、TP-7~TP-12（见 testpoints.md）。
- 变更记录：
  - 20261020_db-schema 新增（串联 F-1~F-6 的现状主线）

### P-2 schema 变更流程（纪律 · 现状）

改 ORM 模型 [F-5 命名纪律] → 手写新迁移文件（当前时间戳命名，禁止改已应用文件）[F-2] → 启动自动应用或手动触发验证 [F-2/F-3] → 手工同步最终态快照 [F-1] → 三处（模型/迁移/快照）一致。
- 对应测试：TP-2、TP-3。
- 变更记录：
  - 20261020_db-schema 新增（承旧「演进流程」纪律，AGENTS.md 强制条款联动）


## 成功度量


- N/A（AC 已覆盖功能级判据；启动迁移一次性开销属约束非独立目标，由 F-2 承载）。


## 验收原则


- 结构断言（grep 静态扫描 + 代码审查 + 快照/模型/迁移三方一致性核对）为第一事实源；运行级断言（pytest 建库用例、CLI 冒烟、内存库执行快照）依赖 Python 测试环境与 sqlite3 可用——本轮（2026-10-20 迁移对齐）按并行纪律**未执行任何构建/测试/连库命令**，运行级一律记 `SKIPPED(migration-round-no-exec)` 承接 2026-09-08 历史 PASS，**不判 FAIL、不伪造 PASS**，待 converge/implement 轮按 quickstart 复跑。
- 禁止以「读文件源码断言关键词命中」替代机制验证：幂等/拒绝/事务类行为以 pytest 对真实 SQLite 库的行为断言为最终判据，静态 grep 仅作结构面初筛。
- 各 AC/TP 的执行步骤、命令与环境限制见 `./quickstart.md`（本清单不承载命令，避免双写漂移）。


## 条目变更记录

- 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。
