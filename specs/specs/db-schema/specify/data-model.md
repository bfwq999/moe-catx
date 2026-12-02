# data-model.md — db-schema 公共·数据模型

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./data-model.md` 平移；历史看 git。）

> 本组件即服务端数据库表结构本身的真源文档（跨子工程共享口径，公共一份）。消费方组件按引用不复制：`specs/specs/xiaozhi-service/specify/data-model.md`（声明「本组件无新增数据库表」、只读消费设备/用户数据）、`specs/specs/mcp/specify/data-model.md`（声明工具缓存不落库、不涉本组件；其文中 `specs/db-schema` 旧路径引用待 mcp 侧收口改指 `specs/specs/db-schema/`，见 api 偏差⑤）。
> 事实源分工：ORM（运行时）/ 迁移链（演进）/ 快照（评审参考）三方一致；本文与其冲突时**以现码为准**并记偏差。

## 0. 总则

- 方言：SQLite（默认库 `data/xiaozhi.db`）。切 MySQL：BOOLEAN→TINYINT(1)、AUTOINCREMENT→AUTO_INCREMENT（迁移脚本需按方言扩展，当前不做）。
- 命名：表 `t_` 前缀；索引 `ix_t_*`；字段避 MySQL 保留字（`repeat`→`repeat_mask`、`label`→`remark`）。
- 时间列：`created_at`/`updated_at` DDL 均 `DEFAULT CURRENT_TIMESTAMP`；SQLite 无 ON UPDATE 子句，`updated_at` 刷新由 ORM `onupdate=func.now()` 承载（应用层行为，非库层）。ORM 侧声明 `DateTime(timezone=True)`，SQLite DATETIME 实际不存时区（现状如实记录，不构成功能偏差）。
- 布尔列：DDL 显式 `DEFAULT 1/0`（server_default），ORM 侧仅 Python `default=`——基线时代已确认的安全增强（非 ORM 直插 NOT NULL 布尔列不报错），承自旧 design §十偏差记录。

## 1. t_users 用户账户表

| 字段 | 类型 | 约束 | 索引 |
| --- | --- | --- | --- |
| id | INTEGER PK | autoincrement | — |
| username | VARCHAR(64) | NOT NULL, UNIQUE | ix_t_users_username |
| email | VARCHAR(128) | NULL, UNIQUE | ix_t_users_email |
| password_hash | VARCHAR(256) | NOT NULL | — |
| nickname | VARCHAR(64) | NULL | — |
| is_active | BOOLEAN | NOT NULL DEFAULT 1 | — |
| created_at | DATETIME | server_default CURRENT_TIMESTAMP | — |
| updated_at | DATETIME | server_default CURRENT_TIMESTAMP | — |

**变更记录**
- 20260907（历史轮）：建表于 `users`；随 REQ-5 重命名 `t_users`（改名过程迁移已在 Round 4 删除，最终态直接入基线）。
- 20260908200824：基线 `V20260908200824__init_schema.sql` 以最终态收录；`is_active` 显式 server_default=1。
- 20261020_db-schema 迁移登记：与现码核对一致（sql/schema.sql / V 基线 / models.py 三方），无需迁移。

## 2. t_devices 用户绑定设备表

一台设备全局唯一（device_id UNIQUE）；一用户可绑多台（user_id 可重复）。**设备在线状态不入库**（由 WebSocket 实时连接推导，见 DeviceService；历史 `status` 列已废弃、不在结构内）。

| 字段 | 类型 | 约束 | 索引 |
| --- | --- | --- | --- |
| id | INTEGER PK | autoincrement | — |
| user_id | INTEGER | NOT NULL | ix_t_devices_user_id |
| device_id | VARCHAR(64) | NOT NULL, UNIQUE | ix_t_devices_device_id |
| device_name | VARCHAR(128) | NOT NULL | — |
| is_default | BOOLEAN | NOT NULL DEFAULT 0 | ix_t_devices_is_default |
| role_name | VARCHAR(128) | NULL | — |
| role_description | TEXT | NULL | — |
| current_emoji_id | VARCHAR(64) | NULL | ix_t_devices_current_emoji_id |
| current_clock_id | VARCHAR(64) | NULL | ix_t_devices_current_clock_id |
| created_at | DATETIME | server_default CURRENT_TIMESTAMP | — |
| updated_at | DATETIME | server_default CURRENT_TIMESTAMP | — |

**变更记录**
- 20260907（历史轮）：`is_default`/`role_name`/`role_description` 曾由临时 `_migrate_columns` 手工 ALTER 补列——该路径已随 REQ-3 移除，全部列入基线；`current_emoji_id`/`current_clock_id` 为表情/时钟主题组件消费的服务端事实列（本组件承载结构、语义归各功能组件）。
- 20260908200824：基线以 `t_devices` 最终态收录；`is_default` 显式 server_default=0。
- 20261020_db-schema 迁移登记：与现码核对一致，无需迁移。

## 3. t_alarms 用户闹钟表

与默认设备绑定（device_id）；落库后经 MCP 工具 `self.alarm.*` 同步设备端。**对外 JSON 键 `repeat`/`label`，库内列名 `repeat_mask`/`remark`**（内外映射不变量，spec F-6/AC-8）。`repeat_mask` 为周位掩码（bit0=周一…bit6=周日），0=仅一次。

| 字段 | 类型 | 约束 | 索引 |
| --- | --- | --- | --- |
| id | INTEGER PK | autoincrement | — |
| user_id | INTEGER | NOT NULL | ix_t_alarms_user_id |
| device_id | VARCHAR(64) | NOT NULL | ix_t_alarms_device_id |
| device_alarm_id | INTEGER | NULL | ix_t_alarms_device_alarm_id |
| hour | INTEGER | NOT NULL | — |
| minute | INTEGER | NOT NULL | — |
| repeat_mask | INTEGER | NOT NULL DEFAULT 0 | — |
| remark | VARCHAR(128) | NULL | — |
| enabled | BOOLEAN | NOT NULL DEFAULT 1 | — |
| created_at | DATETIME | server_default CURRENT_TIMESTAMP | — |
| updated_at | DATETIME | server_default CURRENT_TIMESTAMP | — |

**变更记录**
- 20260907~0908（历史轮）：原 REQ-5 裁定 `alarms` 保持原名，Round 3（2026-09-07 补充）改裁统一 `t_alarms` 并做保留字列改名（`repeat`→`repeat_mask`、`label`→`remark`，MySQL 保留字/拟关键字规避）；改名过程迁移在 Round 4 随重新初始化决定删除，最终态直接入基线。`device_alarm_id` 为设备上报闹钟去重 id（0-9），服务端下发为 NULL。
- 20260908200824：基线收录；`enabled` 显式 server_default=1。
- 20261020_db-schema 迁移登记：与现码核对一致；快照/测试注释中「V0003/V0001」历史编号残留引用为注释级陈旧文字（编号迁移文件已不存在），纠偏 T-24，结构不受影响。

## 4. schema_migrations 迁移记账表（运行器专属）

由 `core/db_migrate.py` 首启自建（不在业务迁移脚本内建，防鸡生蛋）；每应用一个脚本，与其记账 INSERT 同事务提交。

| 字段 | 类型 | 约束 |
| --- | --- | --- |
| version | VARCHAR(16) | PRIMARY KEY（14 位时间戳可容纳） |
| name | VARCHAR(128) | NOT NULL（文件名描述段） |
| applied_at | DATETIME | DEFAULT CURRENT_TIMESTAMP |

**变更记录**
- 20260908200824 前后（Round 3 引入，Flyway 风格改造）：替代 `alembic_version`；旧 design §七 的「残留 alembic_version → 一并 DROP」条款随 Round 4 单一基线/重新初始化决定**废止**（现码不再清理，旧库直接拒绝）。
- 20261020_db-schema 迁移登记：与 `core/db_migrate.py::_VERSION_TABLE_DDL` 核对一致，无需迁移。

## 5. 迁移与回滚

- **迁移链现状**：单一基线 `V20260908200824__init_schema.sql`（直接建最终态三表 + 全部索引）；后续演进=追加 `V<新时间戳>__<描述>.sql`，禁改已应用文件。
- **回滚口径**：前向-only，无 down；回退=写新迁移（REQ-2 原文「可回滚」已按现状修正，见 spec 映射表）。
- **onboarding/护栏**：全新库→应用基线；t_* 已存在且无记账→补记基线（视为已应用）；旧版无前缀表（users/devices/alarms）→RuntimeError 拒绝、要求删库重建；重复 init 幂等。
- **是否需要迁移（本轮结论）**：无——20261020_db-schema 迁移对齐轮未改表结构；仅登记两处非结构纠偏（T-23 依赖行删除、T-24 注释同步），均不产生新迁移文件。

## 6. 变更记录（本文级）

- 20261020_db-schema 迁移新建：自旧 `design.md` §二/§五/§七/§九/§十 拆分迁入并按现码逐表核对（`xiaozhi-esp32-server/sql/schema.sql`、`sql/migrations/V20260908200824__init_schema.sql`、`core/user/models.py`、`core/db_migrate.py` 四方一致）；新增 §4 记账表正式入册（补录，旧清单仅 REQ-6 文中提及）、§0 总则补记 ORM onupdate/timezone/server_default 三条现状说明。
