# 代码审核与验证留档：log-timestamp（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此；组件现状以 `specify/` 为准。命令判据见 `../specify/quickstart.md`。

## 2026-09-27 实现轮（旧四文件时代，单轮收敛）

- **AI 初审**：
  - AC-1 **PASS**——`xiaozhi-esp32-embedded2/sdkconfig.defaults` 含 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y` 与 `CONFIG_LOG_VERSION_2=y`，且不含 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y` / `CONFIG_LOG_VERSION_1=y`（旧宏以 `is not set` 显式压制）。
  - AC-2 **PASS**——`idf.py reconfigure` 后生成物 `sdkconfig` 与 defaults 一致（当时记为 sdkconfig 第 2063/2064 行）；`idf.py build` `BUILD_EXIT=0`、`Project build complete`。
  - AC-3 **代码级确认，未跑运行级**——IDF v6.0.2 `esp_log_timestamp_str()` 在全量档输出 `YY-MM-DD HH:MM:SS.sss`（`log_timestamp_common.c:108-117` 渲染路径 + IDF `log_test.cpp:29` 正则双重保证）；QEMU 行为验证按原口径标注可选、因宿主环境风险未跑，**不阻塞收敛、不记运行 PASS**。
- **实现偏差（D-1）**：只改 defaults 后 reconfigure 未取消生成物中的旧 `SYSTEM`——ESP-IDF v6 对 **bool 类型 choice** 把已存在的用户配置置于 defaults `is not set` 之上；`LOG_VERSION` 为 int choice 故已自动翻到 2。处置：不删除重建 `sdkconfig`（避免丢 `LOG_DEFAULT_LEVEL=DEBUG` 等固化项与大 diff），在 `sdkconfig` 同步翻转该 choice 两行，最终两文件日志段一致、reconfigure 无冲突、build 通过。
- **范围核对**：未做四位数年份（IDF 无公开 API，非目标）；未动日志彩色/级别/缓冲行为；未校时 `70-01-01` 语义不变。
- **该轮结论**：三 REQ 全落地，状态置 done（旧 `.loop-state.json`：`current_step: converge`、`status: done`、`next: done`）。

## 20261020_log-timestamp 结构迁移 + 实现对齐（2026-10-21 执行）

- **AI 初审（迁移+对齐，只 grep/read，未执行任何构建与运行命令）**：
  - 五件套齐套 + 需求台账两份文件；REQ-1~3 全量映射 F-1/F-2（映射表见 spec.md 开头）；**AC-1~3 原号零变更**，新增 AC-4；TP-1~3 原号保留，新增 UT-2；实现符号（Kconfig 名/路径/命令）全部下沉 `plan/`，spec 正文零符号。
  - **对齐核实（配置为事实源）**：
    - 无值漂移——`sdkconfig.defaults` 日志段（`LOG_VERSION_2=y`、`# LOG_VERSION_1 is not set`、`TIMESTAMP_SOURCE_SYSTEM_FULL=y`、`# ..._SYSTEM is not set`、`# ..._RTOS is not set`）与 `sdkconfig`（`LOG_VERSION_2=y` / `CONFIG_LOG_VERSION=2` / `TIMESTAMP_SOURCE_SYSTEM_FULL=y`，NONE/RTOS/SYSTEM/UNIX 四档 `is not set`）逐项一致 ⇒ AC-1 PASS（复跑）、AC-2 grep 面 PASS（复跑）。
    - **文档面漂移 1 项**：旧文引用 `sdkconfig` 行号 2063/2064，现同一符号位于 2071/2072（`LOG_VERSION` 组在 2017–2020）。生成物行号随 IDF 版本与无关项波动 ⇒ 判据改锚符号（checklist DEC-2），已写入 spec 验收原则与 quickstart 判读要点。
    - **补录 1 项**：D-1 的"defaults 与 sdkconfig 两处必须同值"约束此前只在 design 偏差段、无 AC/UT 承载 ⇒ 升格 **AC-4 + UT-2**，并新增 quickstart §2c 跨文件同值核对（逐字比对五个符号在两文件的行）与 §2d 落点红线扫描（业务源码无日志格式化卷入，实测返回空）⇒ AC-4 PASS（2026-10-21）。
    - **未落地保留 1 项**：AC-3 / UT-4 运行级 `YY-MM-DD` 观测仍未跑（原轮即定可选）⇒ 维持 `SKIPPED(env)` 与代码级佐证并列，不伪造 PASS；构建（UT-3 的 build 步骤）本轮按纪律禁执行，证据为 2026-09-27 历史 `BUILD_EXIT=0`，已在 quickstart §2e 与 tasks T-3 显式标注口径。
  - **旧状态文件一致性核查**：旧四文件（requirements / spec / design / tasks / `.loop-state.json`）状态字段一致为 `done`、无本组件曾出现的自相矛盾；`specs/README.md` 记 done 且涉及 embedded2——与实测取值相符，**状态判定维持 done**（checklist DEC-4），不因未跑运行级而降级（该缺口原口径即定为非阻塞）。
- **遗留（转 tasks 未闭环节）**：V-1 AC-3 运行级补跑（唯一功能缺口，非阻塞）、V-2 索引与旧目录收口（本次按硬约束未触碰共享索引与旧目录，新旧两路径暂并存）、V-3 配置漂移防线建议、V-4 两位年上限登记为非目标。
- **人工终审**：待用户复核本迁移（结构重切 + AC-4 新增 + 行号锚点改符号；需求语义与配置取值无任何变更）。


## 20261028_specs-rewrite 迁移快照

> 自 `spec/spec.md`「验证状态汇总」原文照抄迁移（不校真伪）；现行规范下覆盖状态以 changes 报告与测试代码为准。

| 组 | 状态 |
| --- | --- |
| AC-1（defaults 符号断言） | PASS（2026-09-27；2026-10-21 迁移轮 grep 复跑 PASS，无漂移） |
| AC-2（sdkconfig 一致 + 构建） | PASS（2026-09-27 含 BUILD_EXIT=0）；2026-10-21 grep 复跑符号一致；行号引用漂移已记（判据改锚符号）；构建迁移轮禁复跑、留历史证据 |
| AC-4（逐档互斥一致，新增） | PASS（2026-10-21 迁移轮核验） |
| AC-3（运行级 YY-MM-DD 观测） | SKIPPED(env)——可选不阻塞收敛，原口径即定；代码级佐证在案，不伪造 PASS |
