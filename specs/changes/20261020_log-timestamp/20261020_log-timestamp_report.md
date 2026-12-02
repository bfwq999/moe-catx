# 日志时间戳带日期完成报告（合并总工单 20261020_log-timestamp）

> 本文件聚合 2 个需求/增轮的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/log-timestamp/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260927_log-timestamp

#### [specify→implement→converge] 2026-09-27 单轮（VERIFY：AC-1/AC-2 PASS，AC-3 运行级未跑）

- **规格**：同源判定为跨 feature 全新能力，新建薄 spec `log-timestamp`；REQ-1（时间戳含日期 `YY-MM-DD HH:MM:SS.sss`）/ REQ-2（启用 `LOG_VERSION_2`，全量档依赖前提）/ REQ-3（只改工程级 `sdkconfig.defaults`）；非目标明确列四位年、日志彩色/级别/缓冲切换、未校时 `70-01-01` 语义不变。
- **实现**：`xiaozhi-esp32-embedded2/sdkconfig.defaults` 日志段取消 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y`、改置 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y`；启用 `CONFIG_LOG_VERSION_2=y` 并显式 `# CONFIG_LOG_VERSION_1 is not set`（另显式压制 `# CONFIG_LOG_TIMESTAMP_SOURCE_RTOS is not set`）。零业务代码改动。
- **偏差（D-1）**：`idf.py reconfigure` 后生成物 `sdkconfig` 的时间戳源**未自动翻转**——ESP-IDF v6 对 **bool 类型 choice** 把生成物中已存在的旧值视为"用户配置"、优先于 defaults 的 `is not set`；对照 `LOG_VERSION` 为 **int choice** 已被自动翻到 2。因 `sdkconfig` 是 git 跟踪基线，裁定不删除重建（避免丢 `LOG_DEFAULT_LEVEL=DEBUG` 等固化项、产生大 diff），改为在 `sdkconfig` 同步翻转该 choice 两行（取消 `SYSTEM`、启用 `SYSTEM_FULL`），两文件日志段声明完全一致，`reconfigure` 无冲突。
- **验证**：AC-1 PASS（defaults 两新宏命中、两旧宏零命中）；AC-2 PASS（`sdkconfig` 与 defaults 一致——旧文记行号 2063/2064；`idf.py build` `BUILD_EXIT=0`、`Project build complete`）；AC-3 **未跑运行级**（宿主 QEMU 环境偶发劣化风险），改以代码级佐证：IDF `log_timestamp_common.c:108-117` 在全量档输出 `YY-MM-DD HH:MM:SS.sss` + IDF `log_test.cpp:29` 正则双重保证，按原口径标注可选、不阻塞收敛。
- **收口**：状态置 done（旧 `.loop-state.json`：`current_step: converge`、`status: done`、`next: done`）。T-1~T-3 完成，T-4（可选运行级）留未勾。

## 20261020_log-timestamp 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20 建单 / grep-read 核验执行完成 2026-10-21（VERIFY：迁移自检 PASS；构建与运行本轮按纪律未执行）

- **交付（新建两棵路径，未触碰其它任何文件）**：
  - 聚合根五件套 `specs/specs/log-timestamp/`——`spec/spec.md`（REQ→F 映射表、F-1/F-2 条目 + AC 就近挂载、组件不变量、P-1 流程、跨功能基线、工程约束、验收原则、验证状态汇总）、`plan/unittest.md`（TP-1~4，含边界/性能/安全 N/A 与运行级条件项）、`spec/checklists.md`（迁移轮澄清已闭环占位 + 历史轮无遗留）、`plan/`（`plan.md` 主纲含技术上下文/结构/门禁/复杂度表、`data-model.md` 配置项契约两文件双处取值 + bool choice 局限机制 + 相邻项边界表、`quickstart.md` 命令唯一落点、`embedded2-api.md` 契约面说明（无 C++ 接口，内容刻意从简以保持五件套完整）、`checklist.md` DEC-1~4 已闭环）、`tasks/tasks.md`（2026-09-27 轮 `[converged]` + 迁移轮 `[← 20261020_log-timestamp]` + 未闭环 V-1~V-4）、`review/review.md`（逐轮 VERIFY 归档）、`.loop-state.json`（status + alignment_findings + last_verify）。
  - 需求台账 `specs/changes/20261020_log-timestamp/`——`requirement.md`（合并总工单：旧背景/范围/REQ-1~3/design 依据/D-1/AC-1~3/测试计划/任务原文逐节留档 + U-1~U-4 + 业务影响面）与本完成报告。
- **对齐修正（配置为事实源，逐项 grep/read 实测）**：
  - **无值漂移（0 项）**：`sdkconfig.defaults`（`CONFIG_LOG_VERSION_2=y`、`# CONFIG_LOG_VERSION_1 is not set`、`CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y`、`# ..._SYSTEM is not set`、`# ..._RTOS is not set`）与 git 跟踪 `sdkconfig`（`CONFIG_LOG_VERSION_2=y`、`# CONFIG_LOG_VERSION_1 is not set`、`CONFIG_LOG_VERSION=2`；时间戳 choice 段 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y`，NONE/RTOS/SYSTEM/UNIX 四档 `is not set`）逐符号一致 ⇒ REQ-1/2/3 确已落地，AC-1 PASS（复跑）、AC-2 grep 面 PASS（复跑），choice 呈"恰一档生效"合法态。
  - **补录 1 项**：D-1 的"defaults 与 sdkconfig 两处必须同值"约束此前只存在于 design 偏差段、无 AC/UT 承载（后续改 defaults 者极易漏 sdkconfig 一侧）⇒ 升格 **AC-4**（配 **TP-4**），并新增 `quickstart.md` §2c 跨文件五符号逐字同值核对、§2d 落点红线扫描（`main`/`components` 内无 `esp_log_timestamp_str`/`log_format_text` 命中，实测返回空）；同步写入 spec 不变量、`embedded2-api.md` §1 落点契约与回滚纪律。
  - **漂移 1 项（文档面，非实现面）**：旧文以 `sdkconfig` 行号 2063/2064 作 AC-2 证据，现同一符号位于 2071/2072（`LOG_VERSION` 组位于 2017–2020）⇒ 判据一律锚 Kconfig 符号与取值、行号仅辅助定位（记 `plan/checklist.md` DEC-2）。
  - **未落地保留 1 项**：AC-3 / TP-3 运行级 `YY-MM-DD` 观测仍未跑（原口径即定"可选、不阻塞收敛"）⇒ 维持 **SKIPPED(env)** 并在 spec/quickstart 标注环境前提（空闲 QEMU、端口纪律 5590–5599、未校时 `70-01-01` 属预期），代码级佐证并列、**不伪造运行 PASS**。
  - **本轮不复跑构建**（任务硬约束严禁执行构建命令）：AC-2 构建步骤记 2026-09-27 历史证据 `BUILD_EXIT=0`，`quickstart.md` §2e 显式标注"本迁移轮未执行"（DEC-1）。
- **结构纪律**：AC-1~3 / TP-1~3 / T-1~T-4 原号零变更（新号从 AC-4 / TP-4 / T-5 起）；每条 AC/UT 追加注记「20261020_log-timestamp 迁移对齐补录」；实现符号（Kconfig 名 / 文件路径 / grep 命令）全部下沉 `plan/`，`spec.md` 正文零实现符号；命令唯一落点为 `plan/quickstart.md`。
- **组件状态判定**：**done 成立**（DEC-4）——`specs/README.md` 记 done、涉及 embedded2，与实测取值一致；不因 AC-3 运行级条件项未跑而降级，缺口在验证状态汇总表与 `.loop-state.json` 如实登记。
- **遗留（转组件 tasks 未闭环节）**：V-1 AC-3/TP-3 运行级补跑（唯一功能缺口，非阻塞）；**V-2 三处共享索引（`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 现仍指旧路径）改指新路径 + 旧 `specs/log-timestamp/` 目录处置**——本轮按硬约束未执行，新旧两路径暂并存；V-3 配置漂移防线建议；V-4 四位年 `YYYY` 明确列为非目标仅登记。
