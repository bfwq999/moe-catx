# 日志时间戳带日期需求台账（合并总工单 20261020_log-timestamp）

> 本工单聚合 log-timestamp 组件（`specs/specs/log-timestamp/`）2026-09-27 的 1 个原始需求轮（含同日实现与验证）+ 本迁移对齐轮，按时间顺序分节保留原文（照搬旧 `specs/log-timestamp/` 四文件的背景/范围/REQ/AC/测试计划/偏差原文，不丢失追溯）；完成报告见 `20261020_log-timestamp_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/log-timestamp/` 为准。
>
> 迁移说明（2026-10-20 建单，grep 核验执行于 2026-10-21）：本台账由旧四文件结构（`specs/log-timestamp/requirements.md`/`spec.md`/`design.md`/`tasks.md` + `.loop-state.json`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n / 工程约束 / 基线归属。旧文以 `sdkconfig` 行号（2063/2064）作 AC-2 证据，属历史事实（现该符号位于 2071/2072），现判据一律锚 Kconfig 符号、以组件 quickstart 为准。

## 20260927_log-timestamp 工程级日志时间戳带日期（REQ-1~3）

- 需求 ID：`20260927_log-timestamp`
- 创建时间：2026-09-27（同日实现并验证收敛）
- 状态：done（REQ-1~3 全落地；AC-3 运行级观测按原口径为可选非阻塞项，仍未跑）
- 涉及子工程：xiaozhi-esp32-embedded2（纯工程级配置面）
- 来源轮次：同源判定为**跨 feature 全新能力**（旧 requirements.md changelog 明确记"新建薄 spec `log-timestamp`"），非既有组件增量
- 组件现状入口：`specs/specs/log-timestamp/spec/spec.md`（F-1 时间戳带日期含 v2 前提 / F-2 改动落点与配置基线一致 + 基线 AC 组 + 工程约束）

#### 背景 / 目标（原文留档）

重构工程 `xiaozhi-esp32-embedded2` 当前日志时间戳源为 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM`（日志 v1 后端）。ESP-IDF v6.0.2 的 v1 路径 `esp_log_system_timestamp()` 硬编码格式 `%02d:%02d:%02d.%03d` → `HH:MM:SS.mmm`，**只有时间、没有日期**。跨日排查日志时无法从时间戳直接区分日期，定位困难。

目标：将日志时间戳切换为带日期的格式，输出 `YY-MM-DD HH:MM:SS.sss`，便于按真实日历时间排查问题。

#### 范围（原文留档）

- 在范围内：
  - 启用日志 v2 后端（`CONFIG_LOG_VERSION_2`），因为 `LOG_TIMESTAMP_SOURCE_SYSTEM_FULL` 依赖 v2。
  - 时间戳源从 `SYSTEM` 切到 `SYSTEM_FULL`，输出含 `YY-MM-DD` 日期前缀。
  - 仅改动工程级 `sdkconfig.defaults`（板无关项）。
- 不在范围内（非目标）：
  - 完整四位数年份（`YYYY`）：ESP-IDF v6.0.2 内置 `SYSTEM_FULL` 仅两位年，无公开 API 自定义，本轮不做框架私有代码改造。
  - 切换日志彩色 / 级别 / 缓冲等行为。
  - 未校时（RTC/SNTP 未同步）前时间戳为 `70-01-01` 的预期不变（与现状一致）。

#### 原始需求（原文留档）

- **REQ-1（日志时间戳须含日期）**：系统日志（`ESP_LOG*`）输出时间戳须包含日期，格式为 `YY-MM-DD HH:MM:SS.sss`。
- **REQ-2（启用日志 v2 后端）**：`CONFIG_LOG_VERSION_2=y` 启用（取消 `CONFIG_LOG_VERSION_1`），作为 `SYSTEM_FULL` 的依赖前提。
- **REQ-3（仅改工程级 defaults）**：改动只落在 `xiaozhi-esp32-embedded2/sdkconfig.defaults` 的日志时间戳相关项，不手改生成的 `sdkconfig`、不引入业务代码变更。

> 后续修订（以组件 spec 现状为准）：REQ-3 的"不手改生成的 `sdkconfig`"在实现轮因 ESP-IDF v6 对 bool 类型 choice 的处理局限被**必要偏离**（偏差 D-1）——`sdkconfig` 是 git 跟踪的配置基线，须同步翻转该 choice 两行才能与 defaults 同值，且不删除重建（否则丢 `LOG_DEFAULT_LEVEL=DEBUG` 等固化项）。该约束于 20261020_log-timestamp 迁移轮由 design 偏差段升格为可判据条目 **AC-4**（组件 spec F-2 承载），落点红线"不动业务源码/不动板级配置"保持不变。

#### 设计与技术依据（原文留档，旧 `design.md`）

- 改动点：仅修改 `xiaozhi-esp32-embedded2/sdkconfig.defaults` 日志段——取消 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y` 改 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y`；启用 `CONFIG_LOG_VERSION_2=y` 并显式 `# CONFIG_LOG_VERSION_1 is not set`（满足 `SYSTEM_FULL` 的 `depends on LOG_VERSION_2`）。
- 技术依据：ESP-IDF v6.0.2 Kconfig（`components/log/Kconfig.format`）中 `LOG_TIMESTAMP_SOURCE_SYSTEM_FULL` 标注 "System Time (YY-MM-DD HH:MM:SS.sss)" 且 `depends on LOG_VERSION_2`；渲染路径 `components/log/src/log_format_text.c` → `esp_log_timestamp_str()`，该档下输出 `YY-MM-DD HH:MM:SS.sss`（年份取 `(tm_year+1900)%100`，两位）；旧 `SYSTEM`（v1）路径 `esp_log_system_timestamp()` 硬编码 `HH:MM:SS.mmm` 无日期，本轮不再使用。
- **D-1（sdkconfig 与 defaults 对齐）原文留档**：`idf.py reconfigure` 因 IDF v6 对 `bool` 类型 choice（日志时间戳源）的处理局限——旧的 `sdkconfig` 中已存在的 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y` 作为"用户配置"优先级高于 `sdkconfig.defaults` 里的 `is not set`，无法被默认值自动取消（而 `LOG_VERSION` 是 `int` choice，默认可覆盖，已自动翻转）——导致重新生成后 `sdkconfig` 仍停留在 `SYSTEM`。`sdkconfig` 是 git 跟踪的配置基线，故未删除重建（否则会丢失 `LOG_DEFAULT_LEVEL=DEBUG` 等既有自定义、产生大 diff）；改为在 `sdkconfig` 中同步翻转该 choice 两行（取消 `SYSTEM`、启用 `SYSTEM_FULL`），使其与 `sdkconfig.defaults` 声明完全一致。最终 `sdkconfig` 与 `sdkconfig.defaults` 在日志段一致，`idf.py reconfigure` 无冲突、`idf.py build` 通过。

#### 验收标准原文留档（AC-1~3，旧 `spec.md` + `design.md` 测试计划）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/log-timestamp/plan/quickstart.md`；本节保留旧文原始口径作追溯。

- **AC-1（绑 REQ-1, REQ-2）**：`xiaozhi-esp32-embedded2/sdkconfig.defaults` 含 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y` 与 `CONFIG_LOG_VERSION_2=y`，且不含 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y` 与 `CONFIG_LOG_VERSION_1=y`。验证：TP-1 `grep -nE` 命中与零命中判定。
- **AC-2（绑 REQ-3）**：重新生成的 `sdkconfig` 与 defaults 一致——`idf.py reconfigure` 后 `sdkconfig` 含 `SYSTEM_FULL` 与 `LOG_VERSION_2`、无旧宏；`idf.py build` 通过。验证：TP-2。
- **AC-3（绑 REQ-1）**：固件运行后 `ESP_LOG` 输出前缀含 `YY-MM-DD` 日期。验证：TP-3（QEMU 日志观测，可选不阻塞收敛）。
- 验证手段口径（原文）：结构断言 `grep -rInE` 对 `sdkconfig.defaults` 具体符号判定；构建 `cd xiaozhi-esp32-embedded2 && . /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh && idf.py reconfigure && idf.py build`；行为 QEMU 运行（旧文记端口 5595/5597，须避开 5555/5557）空 NVS 启动观察日志时间戳。
- 测试计划（原文）：TP-1 结构断言（defaults 含两新宏、无两旧宏）；TP-2 构建（reconfigure 后 `sdkconfig` 与 defaults 一致、build 通过）；TP-3 行为（可选，QEMU 观察 `ESP_LOG` 前缀含 `YY-MM-DD`）。
- 任务清单（原文）：T-1 改 defaults 日志段 [x]；T-2 reconfigure 后核对 `sdkconfig` 与 defaults 一致（旧文注"确认：sdkconfig 第 2063/2064 行与 defaults 一致"）[x]；T-3 `idf.py build` 验证通过（`BUILD_EXIT=0`、`Project build complete`）[x]；T-4 可选 QEMU 运行确认前缀含 `YY-MM-DD` [ ]（未跑，理由：QEMU 宿主环境偶发劣化风险；且内置 `esp_log_timestamp_str` 在 SYSTEM_FULL 下输出 `YY-MM-DD` 已由 ESP-IDF 源码与 host_test 正则双重保证，不阻塞收敛）。

#### 完成报告

见同目录 `20261020_log-timestamp_report.md`（2026-09-27 实现轮：AC-1/AC-2 PASS 含构建 0，AC-3 代码级确认未跑运行级）。

## 20261020_log-timestamp 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_log-timestamp`
- 创建时间：2026-10-20（grep/read 核验执行完成于 2026-10-21）
- 状态：done（迁移轮本身；组件整体状态经对齐核实维持 done——REQ-1~3 全落地、两处配置基线无漂移；AC-3 运行级为原口径即定的非阻塞条件项）
- 涉及子工程：specs（规格资产），**不动固件代码与配置文件**
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「把旧四文件规格 `specs/log-timestamp/` 迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/log-timestamp/`，并新建需求台账 `specs/changes/20261020_log-timestamp/`。范围=**迁移 + 重新对齐实现**：逐条对照当前配置/代码修正漂移；已落地未承载的向后补录；写了未落地的保留如实标注。」并明确硬约束：只允许新建上述两棵路径，严禁编辑共享索引（specs.md/changes.md/README.md）、严禁编辑/删除/移动旧目录或其它组件目录；严禁执行任何构建命令（验证仅 grep/read）；严禁 git 写；诚实纪律——不伪造 PASS、未落地保留标注。

#### 业务影响面

- **规格资产重切**：四文件 → 聚合根五件套（spec/plan/tasks/review + `.loop-state.json`）+ 本台账；需求按能力域重切 F-1（时间戳带日期含 v2 前提）/F-2（改动落点与配置基线一致），**AC-1~3 原号保留**、新增 AC-4，TP-1~3 原号保留、新增 TP-4，旧任务号 T-1~T-4 沿用。
- **对齐结论（逐条 grep 核实）**：
  - **漂移 0 项（取值面）**：defaults 与 git 跟踪 `sdkconfig` 在时间戳源 choice 与日志后端版本上逐项一致（`SYSTEM_FULL=y`、`LOG_VERSION_2=y`、`CONFIG_LOG_VERSION=2`，旧 `SYSTEM`/`VERSION_1` 显式 `is not set`）——组件确为已落地。
  - **漂移 1 项（文档面）**：旧文引用 `sdkconfig` 行号 2063/2064，现同符号在 2071/2072（`LOG_VERSION` 组在 2017–2020）；处置为判据锚符号不锚行号。
  - **补录 1 项**：偏差 D-1 的"两处必须同值"约束此前只在 design 偏差段、无 AC/UT 承载 → 升格 AC-4 + TP-4 + quickstart §2c/§2d 判据。
  - **未落地保留 1 项**：AC-3 / TP-3 运行级 `YY-MM-DD` 观测仍未跑（原轮即定可选、不阻塞收敛）→ 维持 `SKIPPED(env)`，代码级佐证并列、不伪造 PASS。
- **对固件与运行行为无影响**：本迁移轮不动配置、不动代码；组件既有取值继续生效。
- **未做（按硬约束留档为待办）**：三处共享索引（`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 现仍指旧路径 `specs/log-timestamp/`、状态 done）改指新路径，以及旧 `specs/log-timestamp/` 目录处置——见组件 `tasks/tasks.md` T-8 / 未闭环节 V-2。

#### U-x 假设（迁移时点核实依据）

- **U-1**：以 `xiaozhi-esp32-embedded2/sdkconfig.defaults` 与 `xiaozhi-esp32-embedded2/sdkconfig` 的**现值**为行为事实源（两文件均经 `git ls-files` 确认为 git 跟踪；grep 逐项核对时间戳源五档枚举 + 后端版本三符号）。
- **U-2**：判定生效机制约束成立——`LOG_TIMESTAMP_SOURCE_*` 为 bool choice、`LOG_VERSION` 为 int choice，故 defaults 无法自动取消生成物旧 choice 值（D-1 的根因），因此"sdkconfig 同步翻转"是契约的强制组成部分而非可选清理。
- **U-3**：本组件与 framework / transport / websocket2 / ota / xiaozhi-service / app-manager 等无接口或事件依赖（grep：`main`、`components` 下无 `esp_log_timestamp_str` / `log_format_text` 命中，业务源码零卷入）；`LOG_DEFAULT_LEVEL_DEBUG`/`LOG_DEFAULT_LEVEL=4`、`LOG_COLORS*`、`CONFIG_LOG_TIMESTAMP_SUPPORT`、`CONFIG_BOOTLOADER_LOG_*` 属相邻不同语境项，划入 `data-model.md` §1.3 边界表、不并入本组件判定。
- **U-4**：IDF v6.0.2 `esp_log_timestamp_str()` 在全量档输出 `YY-MM-DD HH:MM:SS.sss`（年份 `(tm_year+1900)%100` 两位）为 IDF 资产事实，据旧 design/review 记载引用，本迁移轮不重建 IDF 源码核验、也不据此判 AC-3 运行 PASS。

#### 完成报告

见同目录 `20261020_log-timestamp_report.md`（迁移轮交付物清单与逐条 AC 复核结论）。
