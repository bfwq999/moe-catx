# 数据模型：moecat-remind

> 本份是组件表/字段/索引/迁移与文案·令牌·字典键集的唯一定义处；`-api.md` 与 `-ui.md` 只引用不复制。公共一份、不加子工程前缀。
> **状态**：设计冻结（2026-11-14 第 5 轮范围升级重冻结；单表 `t_reminders` / 双写 / 语音 MCP / 设备端三种提醒执行）。CHK-1~17、DEC-1~11 裁定；第 5 轮 DEC-12 裁定；契约冻结。
> **核对基线（设计前置）**：按 workspace 规则禁用 `vp-config`；已核对工程内 `sql/schema.sql`、`sql/migrations/`、`core/user/models.py`。判定：本期**合并为单张表** `t_reminders`（kind 区分 alarm/custom/pomodoro），既有 `t_alarms` 经迁移脚本并入并标记废弃（去向待 CHK-17）。

## 1. 定位与归属

- 聚合根：`moecat-remind`。三类提醒配置（闹钟 / 自定义提醒 / 番茄钟）统一存于**单张表** `t_reminders`，用 `kind` 列（`alarm`|`custom`|`pomodoro`）区分；**服务端数据库为配置真相与跨会话源**，**设备端本地存储为服务端派生的离线副本**（断网仍可触发，但以服务端为准重建/覆盖；设备端同步失败不回滚服务端、仅告警）。移动端只持渲染快照。运行态（番茄钟阶段/剩余/轮次/是否运行）不落库、属会话态。[← 20261102_moecat-remind]
- 方言：SQLite；表名 `t_` 前缀、小写下划线；列名避开 MySQL 保留字（`repeat`→`repeat_mask`、`label`→`remark`、`from/to`→`start_time/end_time`、`text`→`content`）。
- DDL 只落 `xiaozhi-esp32-server/sql/migrations/` 与 `sql/schema.sql`，运行时事实源 `core/user/models.py`；禁止 Python 内 `CREATE TABLE` / `ALTER TABLE`。

## 2. 表条目

### DM-1 `t_reminders`（单表 · 承载 alarm / custom / pomodoro 三类）

> 用户要求「三张表合并成一张」；本期把既有 `t_alarms`、拟新建的 `t_reminders` / `t_pomodoro_configs` 合并为单表，以 `kind` 列区分；各 kind 只用其相关列，其余列置 NULL。既有 `t_alarms` 数据经迁移脚本并入本表（`kind='alarm'`），`t_alarms` 标记废弃；`alarm_handler` 改读写本表（是否迁移/改写待 CHK-17 裁定，含零回归要求）。

用途：保存用户全部提醒类配置（闹钟定时 / 自定义提醒 / 番茄钟）；归属用户与默认设备；与服务端为准、设备端为派生离线副本的口径一致。

| 编号 | 字段 | 类型 | 必填 | 口径 / 来源与回写（按 `kind`） |
| --- | --- | --- | --- | --- |
| DM-1.F-1 | `id` | INTEGER PK 自增 | 是 | 对外 `id` |
| DM-1.F-2 | `user_id` | INTEGER NOT NULL | 是 | 取 `request["user_id"]`；数据权限「本人」 |
| DM-1.F-3 | `kind` | VARCHAR(16) NOT NULL | 是 | 枚举 `alarm`/`custom`/`pomodoro` |
| DM-1.F-4 | `device_id` | VARCHAR(64) NULL | 否 | 关联默认设备，用于下发；`alarm`/`custom`/`pomodoro` 均经对应固件工具下发（AC-41/AC-44） |
| DM-1.F-5 | `device_slot` | INTEGER NULL | 否 | 仅 `alarm`；设备本地 id 0–9，服务端下发为 NULL；无 DB 唯一约束（去重应用层，或见唯一约束） |
| DM-1.F-6 | `title` | VARCHAR(64) NULL | 否 | `custom` 提醒名称，对外 `title`；`alarm` 可 NULL |
| DM-1.F-7 | `content` | VARCHAR(256) NULL | 否 | `custom` 播报内容，对外 `content`；设备端播报形态＝在线经小智服务/大模型返回提示、离线本地铃声+表情+屏显文字（AC-27 升级交付，DEC-12a） |
| DM-1.F-8 | `hour` | INTEGER NULL | 否 | `alarm` 时 0–23，对外 `hour` |
| DM-1.F-9 | `minute` | INTEGER NULL | 否 | `alarm` 分 0–59，对外 `minute` |
| DM-1.F-10 | `repeat_mask` | INTEGER NULL | 否 | `alarm` 重复周位掩码 0–127（0=单次，对外 `repeat`）；取值见 DM-6 |
| DM-1.F-11 | `days_mask` | INTEGER NULL | 否 | `custom` 重复日周位掩码 0–127（0=每天，对外 `days`）；与 `repeat_mask` 的 0=单次语义不同 |
| DM-1.F-12 | `interval_minutes` | INTEGER NULL | 否 | `custom` 间隔 1–1440，对外 `intervalMinutes` |
| DM-1.F-13 | `start_time` | VARCHAR(5) NULL | 否 | `custom` 生效起始 `HH:MM`，对外 `startTime`；须早于 `end_time` |
| DM-1.F-14 | `end_time` | VARCHAR(5) NULL | 否 | `custom` 生效结束 `HH:MM`，对外 `endTime` |
| DM-1.F-15 | `focus_minutes` | INTEGER NULL | 否 | `pomodoro` 专注 15/25/45，对外 `focusMinutes` |
| DM-1.F-16 | `rest_minutes` | INTEGER NULL | 否 | `pomodoro` 休息 5/10，对外 `restMinutes` |
| DM-1.F-17 | `rounds` | INTEGER NULL | 否 | `pomodoro` 轮次，本期固定 4，对外 `rounds` |
| DM-1.F-18 | `sound` | VARCHAR(32) NOT NULL DEFAULT 'meow' | 是 | `alarm` 铃声枚举 `meow`/`bird`，对外 `sound`；取值见 DM-6 |
| DM-1.F-19 | `remark` | VARCHAR(128) NULL | 否 | `alarm` 标签，对外 `label` |
| DM-1.F-20 | `enabled` | BOOLEAN NOT NULL DEFAULT 1 | 是 | 启用状态（三类通用） |
| DM-1.F-21 | `created_at` | DATETIME | 否 | `CURRENT_TIMESTAMP` |
| DM-1.F-22 | `updated_at` | DATETIME | 否 | `CURRENT_TIMESTAMP` + `onupdate` |

- 索引：`ix_t_reminders_user_id(user_id)`、`ix_t_reminders_user_kind(user_id, kind)`。
- 唯一约束（部分索引）：`ix_t_reminders_pomodoro(user_id) WHERE kind='pomodoro'`（每用户一条番茄钟）；`ix_t_reminders_alarm_slot(user_id, device_slot) WHERE kind='alarm'`（0–9 槽位唯一）；`custom` 无唯一约束。
- 迁移与回滚：`CREATE TABLE t_reminders(...)`；并把既有 `t_alarms` 数据并入——`INSERT INTO t_reminders(kind, user_id, device_id, device_slot, hour, minute, repeat_mask, sound, remark, enabled, created_at, updated_at) SELECT 'alarm', user_id, device_id, device_alarm_id, hour, minute, repeat_mask, 'meow', remark, enabled, created_at, updated_at FROM t_alarms`；`t_alarms` 保留不 DROP、标记废弃（便于回滚观察）；前向-only。
- 变更记录：`20261102_moecat-remind` 合并单表（DM-CHA-02，受影响 AC-7~AC-13, AC-15, AC-16, AC-22~AC-26, AC-28, AC-29, AC-32~AC-34）；**需要迁移**。

### DM-4 文案键集 `remind.*`（新增）

用途：本组件全部用户可见文案的唯一键集；`zh` / `en` 两语种取值表全量必填（`Record<MoeCatTextKey, string>`，缺键编译期暴露）。完整逐元素清单与 G1~G3 对账表见 `xiaozhi-esp32-mobile-ui.md` §文案/资源键集对账表；本处只记键集分组与登记处，不复述译文。

| 分组 | 键（示例，完整集见对账表） | 登记处 |
| --- | --- | --- |
| 屏/导航 | `remind.title`、`remind.back.a11y`、`remind.tab.alarm/pomo/custom` | `src/moecat/remind/i18n-entries.ts` → `i18n/schema.ts` → `locales/{zh,en}.ts` |
| 闹钟 | `remind.alarm.add`、`remind.alarm.hint`、`remind.alarm.switch.a11y`、`remind.alarm.limit`、`remind.alarm.sub` | 同上 |
| 番茄钟 | `remind.pomo.phase.focus/rest`、`remind.pomo.round`、`remind.pomo.focus/rest/minutes/start/pause/reset/hint` | 同上 |
| 自定义提醒 | `remind.reminder.add/hint/sub/subDays/switch.a11y` | 同上 |
| 表单与状态 | `remind.form.*`、`remind.empty.*`、`remind.error.*`、`remind.retry`、`remind.offline` | 同上 |
| 重复/铃声枚举 | `remind.repeat.*`、`remind.sound.*` | 同上；取值见 DM-6 |

- 变更记录：`20261102_moecat-remind` 新建（DM-CHA-01，受影响 AC-4, AC-6, AC-12, AC-22）；**不需要迁移**（代码内键集）。

### DM-5 主题令牌域组 `remind.*`（新增）

用途：本组件页面全部色值/尺寸的唯一取值；`theme/schema.ts` 声明键集（零取值）、`theme/values.ts` 唯一取值表，页面只经 `tokens` 取用。

| 键组 | 用途 | 原型来源 |
| --- | --- | --- |
| `remind.cardGradient` / `cardBorder` | 列表卡底与描边 | `rgba(36,24,84,0.8)` / `rgba(150,110,255,0.25)` |
| `remind.tabBar` / `tabBorder` / `tabActiveGradient` | 切换条底/边/选中渐变 | 原型 tablist / `linear-gradient(90deg,#FF5FD2,#8F7BFF)` |
| `remind.switchOnGradient` / `switchOffBg` / `switchKnob` | 开关两态 | 原型开关 |
| `remind.pomoTrack` / `pomoProgress` / `pomoPhase` | 环形进度底/进/阶段文案 | `#2A1F5E` / `#FF6A8A` / `#FFB0C2` |
| `remind.primaryGradient` / `primaryShadow` / `addBorder` / `addText` | 主按钮、虚线添加按钮 | 原型按钮 |
| `remind.iconWater` / `iconSedentary` / `iconWaterBg` / `iconSedentaryBg` | 两枚自定义提醒图标 | 原型水滴 / 人形 SVG |
| `remind.layout.*` | 几何常量（tabHeight 46、contentTop 176、inset 16、cardRadius 20、alarmRow 80、reminderRow 76、switch 52×32、ring 210） | 原型几何（AC-5） |

- 变更记录：`20261102_moecat-remind` 新建（DM-CHA-01，受影响 AC-4, AC-5）；**不需要迁移**。

### DM-6 字典取值（全量写全）

> 本工程字典为前端文案枚举 + 服务端参数枚举，由代码常量与文案键承载，**不是 VP 平台数据字典**，不落平台配置、不调 `vp-config`。

| 字典 | 显示名（`text`） | 存储值（`value`） | 默认 | 说明 |
| --- | --- | --- | --- | --- |
| 重复周期 `repeat` | 单次 | `0` | 否 | 掩码 0（`alarm.repeat_mask`） |
| 重复周期 | 工作日 | `31` | 是 | bit0–bit4 |
| 重复周期 | 周六、周日 | `96` | 否 | bit5–bit6 |
| 重复周期 | 每天 | `127` | 否 | bit0–bit6 |
| 重复周期 | 自定义 | 用户所选 1–127 的其它掩码 | 否 | 多选周几逐位或 |
| 铃声 `sound` | 喵喵起床 | `meow` | 是 | `t_reminders.sound` 默认 |
| 铃声 | 轻柔鸟鸣 | `bird` | 否 | 原型第二例 |
| 专注档位 `focusMinutes` | 15 分 / 25 分 / 45 分 | `15` / `25` / `45` | 25 | 原型三档 |
| 休息档位 `restMinutes` | 5 分 / 10 分 | `5` / `10` | 5 | 原型两档 |
| 提醒间隔 `intervalMinutes` | 每 N 分钟 | `1`–`1440` 整数 | 60（表单默认） | 自由输入，非固定枚举 |
| 重复日 `days` | 每天 / 工作日 / 周末 / 自定义 | `0` / `31` / `96` / 其它掩码 | 31 | **0=每天**，与 `alarm.repeat_mask` 0=单次不同，映射须分两处 |

## 7. 编码预检

- 单表名 `t_reminders` 为 `t_` 前缀、小写下划线，长度合规；既有 `t_alarms` 标记废弃、经迁移并入，不再新建对应 ORM。
- 新增/复用列名避开 MySQL 保留字；`repeat`、`label`、`from`、`to`、`text`、`order`、`key` 一律不进列名（`label`→`remark`）。
- 对外 JSON 键（驼峰 `repeat` / `label` / `sound` / `intervalMinutes` 等）与列名解耦，映射单点在 `core/api/remind_handler.py`（按 `kind` 路由）与移动端 `remind/api.ts`，两处取值表必须与 DM-6 一致。
- 本工程不使用 VP 平台 `scode` / `idatatype` 等平台编码要素，故平台硬约束预检不适用（依据：workspace 规则）。

## 8. 跨份一致性

| 字段 / 取值 | `spec.md` | `data-model.md` | `server-api.md` | `mobile-ui.md` |
| --- | --- | --- | --- | --- |
| 闹钟（kind=alarm）字段 | AC-7~AC-13 | DM-1（F-5~F-10,F-18,F-19,F-20） | API-1/API-2/API-3 | UI-C1 闹钟区、UI-C2 |
| 自定义提醒（kind=custom）字段 | AC-22~AC-26 | DM-1（F-6~F-14,F-20） | API-1/API-4/API-5 | UI-C1 自定义区、UI-C3 |
| 番茄钟（kind=pomodoro）配置与运行态 | AC-15~AC-20 | DM-1（F-15~F-17,F-20） | API-1/API-6 | UI-C1 番茄钟区 |
| 语音 MCP 添加 | AC-32~AC-34 | DM-1（全 kind） | C-7 `self.reminder.add` | — |
| 统一响应体与错误码 | AC-9/AC-30/INV-3 | — | API-0 | 模块契约附录（只引用） |
| 文案键 / 令牌键 | AC-4/AC-5 | DM-4/DM-5 | — | 对账表 + 逐跳清单 |

## 9. 变更记录

- `20261102_moecat-remind` 数据模型建立（DM-CHA-01，`batchId=20261110_moecat_remind_spec_01`）：DM-4 文案键集、DM-5 令牌域组、DM-6 字典全量；状态 `pending-impl-sync`。
- `20261102_moecat-remind` [设计 第 1 轮修订 · 用户纠偏] 合并单表（DM-CHA-02）：原 DM-1/DM-2/DM-3 三张表合并为单表 `t_reminders`（kind 区分 alarm/custom/pomodoro 宽表）；既有 `t_alarms` 经迁移脚本并入并标记废弃，`alarm_handler` 改写待 CHK-17；DM-6 铃声存储位置注记改为 `t_reminders.sound`；状态 `pending-impl-sync`。
- `20261102_moecat-remind` [设计 第 4 轮修订 · 扩范围] 固件本地存储（DM-CHA-03）：新增 DM-7 设备本地副本模型（littlefs 条目本体 + NVS 同步元数据，CHK-20/21 裁定口径）；服务端 `device_slot` 语义注记回填来源（F-7 工具回包）。
- `20261102_moecat-remind` [设计 第 5 轮范围升级 · 用户裁定] 三种提醒设备执行（DM-CHA-04）：DM-7 扩为「闹钟 / 自定义提醒 / 番茄钟」三类本地副本——新增 DM-7.1 自定义提醒副本（`/reminder/reminders.json`，≤10，DEC-12b）、DM-7.2 番茄钟配置（`/pomodoro/config.json`，单条，DEC-12c）；DM-1.F-4/F-7 注释同步（三种均下发、AC-27 升级交付）；状态 `pending-impl-sync`。（受影响 AC-21, AC-27, AC-41~AC-46）

### DM-7 设备本地提醒副本（闹钟 / 自定义提醒 / 番茄钟 · 固件 · F-7 · 不落服务端库）

> 存储载体（CHK-21 / DEC-12b）：三类提醒各自独立条目集，统一存于 littlefs（统一存储门面，掉电安全）：闹钟本体 `/alarm/alarms.json`（≤10 条）、自定义提醒本体 `/reminder/reminders.json`（≤10 条，DEC-12b）、番茄钟配置 `/pomodoro/config.json`（单条）；同步元数据 = NVS 键。本模型为**设备端本地形状**，与服务端 `t_reminders` 经 `self.alarm.*` / `self.reminder.*` / `self.pomodoro.*` 工具参数对应，非服务端表。

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `slot` | INTEGER 0–9 | 是 | 设备本地槽位 id；`add` 由固件分配并回包（服务端回填 `device_slot`），`update/delete` 按此寻址 |
| `hour` / `minute` | INTEGER | 是 | 0–23 / 0–59，与 DM-1.F-8/F-9 同口径 |
| `repeat` | INTEGER 0–127 | 是 | 周位掩码（0=单次，对外 `repeat`），与 DM-1.F-10 同口径；设备本地推算下一次触发 |
| `enabled` | BOOLEAN | 是 | 停用条目保留在副本、不排程 |
| `label` | VARCHAR(128) | 否 | 与 DM-1.F-6 同源（`remark`） |

| NVS 键 | 类型 | 说明 |
| --- | --- | --- |
| `alarm.copy_ver` | INTEGER | 本地副本版本号（每次工具落盘 +1；`sync` 全量覆盖后以服务端版本为准） |
| `alarm.last_sync_ms` | INTEGER | 最后一次全量同步的 `server_now_epoch_ms`（墙钟校正与排程基准的一部分） |

#### DM-7.1 设备本地自定义提醒副本（固件 · F-7 · DEC-12）

> 与 DM-7 闹钟副本同机制，独立条目集 `/reminder/reminders.json`（≤10 条，DEC-12b）；与服务端 `t_reminders`（kind=custom）经 `self.reminder.*` 工具参数对应。

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `slot` | INTEGER 0–9 | 是 | 设备本地槽位 id；`add` 由固件分配并回包（服务端回填 `device_slot`），`update/delete` 按此寻址 |
| `title` | VARCHAR(64) | 否 | 提醒名称，与 DM-1.F-6 同源 |
| `content` | VARCHAR(256) | 是 | 播报内容，与 DM-1.F-7 同源；在线经小智服务/大模型返回提示、离线本地铃声+表情+屏显文字（DEC-12a） |
| `interval_minutes` | INTEGER 1–1440 | 是 | 间隔分钟，与 DM-1.F-11 同口径；设备本地推算下一次触发 |
| `start_time` / `end_time` | TIME `HH:MM` | 否 | 生效时间段，与 DM-1.F-12/F-13 同口径；超出不触发 |
| `days` | INTEGER 0–127 | 是 | 重复日掩码，与 DM-1.F-14 同口径 |
| `enabled` | BOOLEAN | 是 | 停用条目保留在副本、不排程 |
| `last_sync_ms` | INTEGER | 是 | 最后一次同步的 `server_now_epoch_ms`（墙钟校正与排程基准） |

#### DM-7.2 设备本地番茄钟配置（固件 · F-7 · DEC-12）

> 单条配置 `/pomodoro/config.json`；与服务端 `t_reminders`（kind=pomodoro）经 `self.pomodoro.config` 工具参数对应；`start`/`stop` 仅由服务端下发触发（DEC-12c），设备本地不持久化运行态。

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `focus_minutes` | INTEGER 15/25/45 | 是 | 专注分钟，与 DM-1.F-15 同口径 |
| `rest_minutes` | INTEGER 5/10 | 是 | 休息分钟，与 DM-1.F-16 同口径 |
| `rounds` | INTEGER | 是 | 轮次，与 DM-1.F-17 同口径（本期固定 4） |
| `last_sync_ms` | INTEGER | 是 | 最后一次同步的 `server_now_epoch_ms`（墙钟校正基准） |

## 10. 落地边界

- 全部 DDL 只落 `xiaozhi-esp32-server/sql/migrations/`（前向-only）与 `sql/schema.sql`（最终态快照）；`core/user/models.py` 为运行时事实源，三处手工同步。
- **不调用 `vp-config`、不建 VP 实体/字段/视图/数据字典/菜单配置**（workspace 用户级规则）；本份 DM-4/DM-5/DM-6 是工程内代码键集与取值表，不属平台配置对象。
- 运行时状态（番茄钟阶段/剩余/轮次/是否运行）不落库；移动端 `remind` 分区 `persist: 'none'`。
- 既有 `t_alarms` 迁移与 `alarm_handler` 改写（CHK-17）；既有 `/xiaozhi/alarm/*` 四端点与 `tests/test_alarm.py` 14 条断言须零回归（SC-3）；旧迁移前向-only。
