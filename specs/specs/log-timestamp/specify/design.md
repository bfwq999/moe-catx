# design.md — log-timestamp 公共·主纲（设计现状）

## SPEC 增量日志（需求↔设计回流）

（暂无增量；历史回流轨迹见「变更记录」与 changes 台账。）

## 0. 技术方案总览与设计思想

- **纯构建期配置改动**：时间戳带日期由 ESP-IDF log 组件内置能力承载（v2 后端 + 带日期全量档），零自研、零业务代码；四位年份无公开 API，列为非目标。
- **两处同值约束（核心机制约束）**：IDF v6 对 bool 型 choice 的求解局限（生成物旧值优先于 defaults 的 `is not set`）⇒ `sdkconfig.defaults` 与 git 跟踪的 `sdkconfig` 必须显式同值翻转，且**禁删重建**生成物基线（防丢 `LOG_DEFAULT_LEVEL` 等固化项）。
- **判据纪律**：锚 Kconfig 符号与取值、不锚行号（行号随版本漂移已实证）；grep 结构断言为第一事实源、构建为回归闸、运行观测为可选条件项（`SKIPPED(env)` 不伪造 PASS）。
- **落点红线**：全部落工程级 `sdkconfig.defaults`，不污染板级 `sdkconfig_<board>`。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `design.md` 重排；章节编号沿袭原文，§0 为新增总览位。）

> 本文是工程级日志时间戳组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`data-model.md`（配置项契约：Kconfig 符号、defaults/sdkconfig 双处取值、IDF bool choice 局限）、`quickstart.md`（验证命令唯一落点）、`xiaozhi-esp32-embedded2-api.md`（契约面说明——本组件无 C++ 对外接口，与 design 口径合并、文件保留以齐件套）、`checklists.md`（确认区，当前无待澄清/待决策分节）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-21 迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（工程级配置走 `sdkconfig.defaults`、板级配置走 `sdkconfig_<board>`；`sdkconfig` 为 git 跟踪基线；QEMU 端口纪律 5590–5599）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | ESP-IDF v6.0.2（本组件为纯构建期配置改动，无应用代码） |
| 目标平台 | ESP32-S3（工程级、板无关——落 `sdkconfig.defaults`，所有板共用） |
| 主要依赖 | ESP-IDF 内置 `log` 组件：Kconfig v2 后端与时间戳源 choice（`components/log/Kconfig*`）、渲染路径 `log_format_text.c` → `esp_log_timestamp_str()`；无第三方组件引入 |
| 存储 | N/A（无库表、无 NVS 键；本组件是工程级 Kconfig 配置项契约，数据模型即 `data-model.md`） |
| 测试框架 | 结构断言（grep 静态扫描两配置文件）+ `idf.py reconfigure`/`build` 回归闸 + 虚拟板日志观测（条件项）；无 host 单测（配置面无逻辑单元） |
| 性能目标 | 无（SC=N/A）；约束：v2 后端与全量时间戳档为 IDF 内置能力，无自研渲染 |
| 约束（AGENTS 红线） | ① 工程级/板无关项落 `sdkconfig.defaults`，不污染板级 `sdkconfig_<board>`；② `sdkconfig` 为 git 跟踪基线，改动须经 reconfigure 一致性验证、不随意删除重建（防丢 `LOG_DEFAULT_LEVEL` 等固化项）；③ QEMU 自启只用 5590–5599 端口段 |
| 规模/范围 | `xiaozhi-esp32-embedded2/sdkconfig.defaults` 日志段 + `sdkconfig` 对应 choice 段两组符号；无业务源码、无构建脚本改动 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_log-timestamp/          # 需求台账（旧四文件原文 + 完成报告）
│   └── specs/log-timestamp/                     # 本组件五件套
├── xiaozhi-esp32-embedded2/                     # 固件工程（唯一涉及子工程）
│   ├── sdkconfig.defaults                       # 工程级配置基线（本组件落点，板无关）
│   └── sdkconfig                                # git 跟踪生成物基线（须与 defaults 同值）
└── xiaozhi-esp32-server/                        # 服务端（不涉及本组件）
```

## 3. 宪法符合性门禁（沿用迁移前核对结论）
- 分层：改动纯配置面、不触业务源码与框架——符合 embedded2 AGENTS 工程级/板级配置分层约定。
- 复用第三方（总纲 §6.2）：时间戳格式化直接用 ESP-IDF log 组件内置能力（v2 后端 + 全量档），零自研；四位数年份因无公开 API 明确列为非目标，不违红线。
- 冻结后复检：2026-10-21 迁移对齐轮 grep 核实两处配置文件取值一致、无漂移，未引入新违反。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| `sdkconfig` 手工同步翻转 choice 两行（D-1） | IDF v6 对 **bool 类型 choice** 的处理局限：生成物里已存在的旧 choice 值按"用户配置"优先，defaults 中 `is not set` 无法令 reconfigure 自动取消；而 `LOG_VERSION` 是 int choice 可自动覆盖——仅改 defaults 会让两文件漂移 | 候选①"删 `sdkconfig` 重建"被否：丢失 `LOG_DEFAULT_LEVEL=DEBUG`、FreeRTOS 统计等既有固化项并产生大 diff；候选②"menuconfig 交互改"被否：不可脚本化、不可复核。采显式同步两行并保持 git 可审。属配置机制约束适配，非自研基础设施 |

## 5. 变更记录

- 20261020_log-timestamp 自旧 `design.md`（改动点/技术依据/测试计划/偏差 D-1）拆分迁入：技术上下文/结构/门禁/复杂度归本文件，配置项契约与 bool choice 局限符号归 `data-model.md`，验证命令归 `quickstart.md`，契约面说明归 `xiaozhi-esp32-embedded2-api.md`（20261028_specs-rewrite 起更名，原 `embedded2-api.md`）；并**按当前配置实况对齐**：grep 复核两处取值无漂移（REQ-1/2/3 全落地）、旧文行号引用（2063/2064）漂移至 2071/2072（判据改锚符号）、D-1 对齐约束升格为 AC-4、AC-3 运行级维持 SKIPPED(env) 如实标注。
