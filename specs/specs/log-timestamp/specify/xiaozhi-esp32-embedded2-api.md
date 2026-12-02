# xiaozhi-esp32-embedded2-api.md — log-timestamp（xiaozhi-esp32-embedded2）接口契约

宪法符合性：沿袭 design.md 门禁结论。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./embedded2-api.md` 平移；历史看 git。）

> **契约面极小说明（与 plan.md 合并口径）**：本组件是**纯构建期配置组件**——无 C++/C 对外接口、无函数、无类、无消息通道、无跨子工程调用点，因此本文件不定义任何 `app::*` 符号。embedded2 侧需要作为契约冻结的"接口面"，实际是 **① 两个 Kconfig 配置项的取值组合（真源 `data-model.md` §1）、② 日志时间戳的输出格式（对使用者的可观测契约，§2）、③ 与其它组件的零耦合声明（§3）**。本文件保留以维持聚合根五件套完整性，内容刻意从简；工程主纲与决策依据见 `plan.md`，符号取值表见 `data-model.md`，命令见 `quickstart.md`。

## 1. 配置面契约（本组件唯一的"输入"）

- 提供方：ESP-IDF v6.0.2 `log` 组件的 Kconfig（`LOG_VERSION_*`、`LOG_TIMESTAMP_SOURCE_*`）。本组件**只选择取值，不新增、不包装、不改写 Kconfig**。
- 消费方：ESP-IDF 构建系统（kconfig 求解 → 生成宏 → 参与编译）；所有板、所有子工程共享同一取值（工程级 `sdkconfig.defaults`，板无关）。
- 契约取值（[覆盖 AC-1, AC-2, AC-4]，逐项实测见 `data-model.md` §1 表）：
  - 时间戳源：全量档生效（`CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y`），旧 `SYSTEM`/`RTOS` 档显式关。
  - 日志后端：v2 生效（`CONFIG_LOG_VERSION_2=y`，派生 `CONFIG_LOG_VERSION=2`），v1 显式关——为全量档的 `depends on` 前提。
- 落点契约 [覆盖 REQ-3 / AC-4]：改动只允许出现在 `xiaozhi-esp32-embedded2/sdkconfig.defaults`（声明）与 `xiaozhi-esp32-embedded2/sdkconfig`（同步对齐的 git 跟踪基线）两处，**两处必须同值**；业务源码、板级 `sdkconfig_<board>`、构建脚本零改动。
- 生效机制约束（IDF bool choice 局限）：defaults 无法令 reconfigure 自动取消生成物里已存在的旧 bool choice 值，故第二处的同步翻转是本契约的**强制组成部分**，不是可选清理（详见 `data-model.md` §2）。
- 稳定性：契约不变（改动任一取值须同步两处并重跑 `quickstart.md` §1/§2 判据）。

## 2. 输出面契约（设备日志时间戳格式，可观测）

| 项 | 口径 | 回链 |
| --- | --- | --- |
| 时间戳字段形态 | `YY-MM-DD HH:MM:SS.sss`（日期 + 时间，毫秒三位） | AC-1 / AC-3 |
| 年份位数 | 仅两位（IDF 内置全量档上限，无公开自定义 API） | 工程约束（非目标） |
| 未校时表现 | 自 1970 起计，日期段显示 `70-01-01`；属预期非缺陷 | 组件不变量 |
| 级别/彩色/缓冲 | 不在本契约范围（`LOG_DEFAULT_LEVEL` 等既有固化项归各自语境） | 工程约束（非目标） |
| bootloader 日志 | 独立 choice，不受本组件影响 | `data-model.md` §1.3 |

- 判定归属：本组件只保证"配置生效 → IDF 按其内置渲染路径输出该形态"；渲染实现属 IDF 资产，不构成本仓接口（`data-model.md` §3 记事实依据）。

## 3. 跨组件耦合声明

- **零耦合**：与 `framework` / `transport` / `websocket2` / `ota` / `xiaozhi-service` / `app-manager` 等组件无接口依赖、无事件与消息通道交集；`esp_log_level_set("event", ESP_LOG_WARN)` 等运行期级别压制属 framework/main 既有语境，本组件不改、不受其影响。
- **联动面**：仅"日志可读性"这一使用侧收益——跨日排查时任何组件的日志都带日期前缀，不改变任何组件的行为契约，故不触发跨子工程评审。

## 4. 偏差与对齐记录

- **D-1（2026-09-27，实现轮）**：`idf.py reconfigure` 未把生成物 `sdkconfig` 的时间戳源自动翻到全量档——IDF v6 对 bool choice 的"用户配置优先"处理局限（v2 后端为 int choice，已自动覆盖）。裁定：**不删除重建** `sdkconfig`（会丢 `LOG_DEFAULT_LEVEL_DEBUG` 等固化项并产生大 diff），改为在 `sdkconfig` 同步翻转该 choice 两行，使两处声明完全一致；`reconfigure` 无冲突、`build` 通过。→ 本次迁移把该叙述升格为可判据条目 **AC-4** 并写入 §1 落点契约。
- **对齐核实（20261020_log-timestamp 迁移轮，2026-10-21，grep/read）**：
  - 无值漂移——§1 契约取值与两文件现值逐项一致，REQ-1/2/3 均落地。
  - 引用漂移一处（文档面）：旧文以 `sdkconfig` 行号 2063/2064 作证据锚点，现该两符号位于 choice 段内另处（行号随配置项波动）；处置为**判据锚符号不锚行号**（`quickstart.md` §1 判读要点）。
  - 补录一处（规格面）：D-1 的对齐约束此前只存在于 design 偏差段，无 AC 承载 → 新增 AC-4 + TP-4，并把"两处同值"写为不变量与回滚纪律。
  - 未落地保留一项：AC-3 运行级 `YY-MM-DD` 观测仍未跑（原口径即定为可选、不阻塞收敛），维持 `SKIPPED(env)` 如实标注，代码级佐证不冒充运行 PASS。
