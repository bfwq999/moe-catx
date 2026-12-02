# data-model.md — log-timestamp 公共·数据模型

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./data-model.md` 平移；历史看 git。）

> **本组件无数据库表、无 NVS 键、无内存结构**（纯工程级构建期配置改动，无运行期数据实体）——此点按要求显式写明。本文承载的"数据模型"即**配置项契约**：涉及的 Kconfig 符号、其在 `sdkconfig.defaults`（工程级基线）与 `sdkconfig`（git 跟踪生成物基线）两处的实际取值、以及 ESP-IDF v6 对 bool 类型 choice 的处理局限。

## 1. 配置项契约（两文件双处取值）

### 1.1 时间戳源 choice（bool 类型 choice · 本组件核心）

| Kconfig 符号 | 类型 | `sdkconfig.defaults` 现值 | `sdkconfig` 现值 | 语义 |
| --- | --- | --- | --- | --- |
| `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL` | bool（choice 成员） | `=y` | `=y` | 系统时间全量档，输出 `YY-MM-DD HH:MM:SS.sss`（本组件目标） |
| `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM` | bool（choice 成员） | 显式 `is not set` | 显式 `is not set` | 旧档（v1 路径，仅 `HH:MM:SS.mmm` 无日期）——须被压制 |
| `CONFIG_LOG_TIMESTAMP_SOURCE_RTOS` | bool（choice 成员） | 显式 `is not set` | 显式 `is not set` | RTOS tick 档，未选用 |
| `CONFIG_LOG_TIMESTAMP_SOURCE_NONE` | bool（choice 成员） | 未声明（取默认关） | `is not set` | 无时间戳档 |
| `CONFIG_LOG_TIMESTAMP_SOURCE_UNIX` | bool（choice 成员） | 未声明（取默认关） | `is not set` | Unix 时间戳档 |
| `CONFIG_LOG_TIMESTAMP_SUPPORT` | bool | 未声明（IDF 默认开） | `=y` | 时间戳总开关，本组件不改 |

- choice 不变量：**恰有一档生效**（现为全量档），其余档 `is not set`；defaults 只声明与压制与本需求相关的三档（FULL=、SYSTEM 关、RTOS 关），NONE/UNIX 依默认。

### 1.2 日志后端版本 choice（int 类型 choice · 全量档的依赖前提）

| Kconfig 符号 | 类型 | `sdkconfig.defaults` 现值 | `sdkconfig` 现值 | 语义 |
| --- | --- | --- | --- | --- |
| `CONFIG_LOG_VERSION_2` | int choice 成员 | `=y` | `=y` | 启用日志 v2 后端（`SYSTEM_FULL` 的 `depends on`） |
| `CONFIG_LOG_VERSION_1` | int choice 成员 | 显式 `is not set` | 显式 `is not set` | 旧 v1 后端，须取消 |
| `CONFIG_LOG_VERSION` | 派生 int | 未声明（由上两项推导） | `2` | 生效后端版本号，应为 2 |

### 1.3 相邻但不在本组件范围的日志项

| 符号 | 现值 | 归属说明 |
| --- | --- | --- |
| `CONFIG_LOG_DEFAULT_LEVEL_DEBUG` / `CONFIG_LOG_DEFAULT_LEVEL=4` | defaults 与 sdkconfig 均固化 | 全局默认级别，另有语境（framework `evt` 诊断埋点需要 DEBUG），本组件明确不动（非目标） |
| `CONFIG_LOG_COLORS` / `CONFIG_LOG_COLORS_SUPPORT` | `is not set` | 彩色输出，非目标 |
| `CONFIG_BOOTLOADER_LOG_*` | bootloader 侧独立 choice | 与本组件无关，不参与判定 |

**变更记录**
- 20261020_log-timestamp 迁移登记：上表取值为 2026-10-21 grep 实测现值（defaults 日志段 / sdkconfig 的 LOG_VERSION 段与时间戳 choice 段）；与旧 `design.md` 声明一致，**无值漂移**；新增 §1.3 相邻项边界表（旧 design 未承载，防后续误扩范围）。

## 2. IDF v6 bool choice 处理局限（配置生效机制契约）

- **现象**：只改 `sdkconfig.defaults`（旧 `SYSTEM` 置 `is not set`、全量档置 `=y`）后，`idf.py reconfigure` 生成的 `sdkconfig` 中时间戳源**仍停留旧 `SYSTEM`**。
- **根因**：`LOG_TIMESTAMP_SOURCE_*` 为 **bool 类型 choice**；生成物 `sdkconfig` 中已存在的旧 choice 值被 kconfig 视为"用户已配置"，优先级高于 `sdkconfig.defaults` 里的 `is not set`，故 defaults 无法自动取消它。对照：`LOG_VERSION` 是 **int choice**，默认可覆盖，故 v2 后端项被自动翻转成功。
- **处置（本组件的落点约束，spec F-2/AC-4 承载）**：`sdkconfig` 是 git 跟踪的配置基线，不删除重建（重建会丢失 `LOG_DEFAULT_LEVEL=DEBUG`、FreeRTOS 运行时统计等既有固化项并产生大 diff）；改为在 `sdkconfig` 中**同步翻转该 choice 两行**（取消旧 SYSTEM、启用 SYSTEM_FULL），使两文件在日志时间戳段声明一致。
- **后续维护纪律**：任何再动时间戳源 choice 的改动，必须同时改 defaults 与 sdkconfig 两处并 grep 复核同值；否则 reconfigure 后基线漂移（判据见 quickstart.md §1/§2）。

**变更记录**
- 20261020_log-timestamp 迁移登记：内容自旧 `design.md` §实现偏差记录 D-1 迁入并显式化为契约（旧文件仅在偏差段叙述、无 AC 承载）。

## 3. 渲染路径事实（行为依据，非本组件资产）

- ESP-IDF v6.0.2：全量档标注 "System Time (YY-MM-DD HH:MM:SS.sss)" 且 `depends on LOG_VERSION_2`；文本格式化路径调用 `esp_log_timestamp_str()`，该档下年份取 `(tm_year+1900)%100`（**仅两位**，四位数年份无公开 API）；旧 `SYSTEM` 档走 `esp_log_system_timestamp()` 硬编码 `HH:MM:SS.mmm`。真源为 IDF 组件源码，本组件只声明消费口径、不修改。
- 时间戳基于 `gettimeofday`：未校时（RTC/SNTP 未同步）自 1970 起计显示 `70-01-01`，属预期。

## 4. 迁移与回滚

- N/A：无数据库/NVS 结构迁移。配置改动随固件重编译生效；回滚 = 同时回退 `sdkconfig.defaults` 与 `sdkconfig` 两处该 choice 与后端版本行（单文件回退会因 §2 的 bool choice 局限产生基线漂移）。
