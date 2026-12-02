# tasks.md — log-timestamp 任务清单（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_log-timestamp/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。**T-1~T-4 沿用旧 `specs/log-timestamp/tasks.md` 原号**（本组件旧任务为编号式，可直接承接，不像大组件需重编），迁移轮任务从 T-5 起。

## 2026-09-27 实现轮（旧四文件时代的已闭环工作）[converged]

> 对应现 spec 的 F-1/F-2 现状；证据细节见 `specs/changes/20261020_log-timestamp/20261020_log-timestamp_report.md` 与 `review/review.md`。

- [x] **T-1 改 `sdkconfig.defaults` 日志段**（REQ-1/REQ-2 → F-1，AC-1）：取消 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y`、改置 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y`；启用 `CONFIG_LOG_VERSION_2=y` 并显式 `# CONFIG_LOG_VERSION_1 is not set`（满足全量档 `depends on LOG_VERSION_2`）。VERIFY PASS（AC-1 grep 命中 + 旧宏零命中）。
- [x] **T-2 `reconfigure` 后对齐 `sdkconfig`**（REQ-3 → F-2，AC-2/AC-4）：实测 IDF v6 对 bool choice 的"用户配置优先"局限使 reconfigure **不自动取消**旧 `SYSTEM`（而 int choice 的 `LOG_VERSION` 已自动翻到 2）；按 D-1 裁定不删除重建 `sdkconfig`（保 `LOG_DEFAULT_LEVEL=DEBUG` 等固化项），改为同步翻转该 choice 两行使两处一致。VERIFY PASS（符号一致；**旧文以行号 2063/2064 作证据，迁移轮实测该二符号已漂移至 2071/2072**——判据后续改锚符号）。
- [x] **T-3 构建验证**（AC-2 构建面）：`idf.py build` 通过（`BUILD_EXIT=0`、`Project build complete`）。VERIFY PASS（2026-09-27 历史证据；2026-10-21 迁移轮按纪律未复跑）。
- [ ] **T-4（可选项，未执行）QEMU 运行确认前缀含 `YY-MM-DD`**（AC-3 / UT-4）：原轮即因宿主 QEMU 环境劣化风险不跑，并记内置 `esp_log_timestamp_str()` 在全量档的输出已由 IDF 源码 + host_test 正则双重保证、不阻塞收敛。**状态：维持未跑（如实登记，见未闭环节 V-1）。**

## 20261020_log-timestamp 结构迁移 + 实现对齐（2026-10-21 执行）[converged]

- [x] **T-5 五件套落位** `[← 20261020_log-timestamp]`：`spec/`（spec.md F-1/F-2 + 不变量/基线/约束 + P-1、unittest.md TP-1~4、checklists.md 迁移占位）+ `plan/`（plan.md、data-model.md 配置项契约、embedded2-api.md 契约面说明、quickstart.md 命令唯一落点、checklist.md 决策区）+ 本 tasks + `review/review.md` + `.loop-state.json`；另建需求台账 `specs/changes/20261020_log-timestamp/`（requirement.md + 完成报告）。
- [x] **T-6 实现对齐核实（grep/read，代码与配置为事实源）** `[← 20261020_log-timestamp]`：逐条 AC 复跑——
  - **无漂移项**：`sdkconfig.defaults` 与 `sdkconfig` 两处 `SYSTEM_FULL=y` / `LOG_VERSION_2=y`、旧 `SYSTEM`/`VERSION_1` 均 `is not set`、`CONFIG_LOG_VERSION=2`；REQ-1/2/3 全部落地 ⇒ AC-1 PASS、AC-2 grep 面 PASS、AC-4 PASS（新增判据亦成立）。
  - **文档面漂移 1 项**：旧文引用的 `sdkconfig` 行号 2063/2064 → 现 2071/2072（符号未变）⇒ 判据改锚符号（DEC-2）。
  - **补录 1 项**：D-1 的"两处同值"约束旧文只在 design 偏差段、无 AC 承载 ⇒ 升格 AC-4 + UT-2 + quickstart §2c 跨文件同值核对（DEC-3）。
  - **未落地保留 1 项**：AC-3 运行级观测（原口径即定可选）⇒ 维持 `SKIPPED(env)` 标注（DEC-1/DEC-4）。
- [x] **T-7 迁移自检** `[← 20261020_log-timestamp]`：REQ-1~3 全量映射 F-1/F-2（映射表见 spec.md 开头）；AC-1~3 原号零变更 + 新增 AC-4；TP-1~3 原号保留 + 新增 UT-2；Kconfig 符号与 grep 判据归 `plan/`、命令归 `quickstart.md`（spec 正文零实现符号）；每条 AC/UT 追加注记「20261020_log-timestamp 迁移对齐补录」；共享索引与旧目录**按硬约束未触碰**（转 T-8/V-2）。
- [ ] **T-8 收口（本次未执行，属硬约束范围外）** `[← 20261020_log-timestamp]`：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 三处索引改指 `specs/specs/log-timestamp/`，并处置旧 `specs/log-timestamp/` 四文件 + `.loop-state.json`。**状态：未做**——本任务明令禁止编辑共享索引、禁止编辑/删除/移动旧目录（见未闭环节 V-2）。

## 未闭环与下轮目标

- **V-1 AC-3 / UT-4 运行级观测（唯一功能缺口，非阻塞）**：空闲 QEMU 实例（端口纪律 5590–5599，5595/5597 用前确认空闲）+ 已产出构建产物时，观测日志时间戳呈 `YY-MM-DD HH:MM:SS.sss`（未校时 `70-01-01` 属预期）。执行命令与判据见 `../specify/quickstart.md` §3；环境不满足继续记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS。
- **V-2 索引与旧目录收口（流程性，非实现）**：见 T-8——由授权收口轮更新三处共享索引到新路径并移除旧 `specs/log-timestamp/`。**在此之前新旧两路径并存，`specs/README.md` 仍指旧路径**（其记录的状态 done 与本次实测结论一致，无冲突）。
- **V-3 配置漂移防线（建议，无 AC 依赖）**：本组件最易复现的错误是"只改 defaults 忘了 sdkconfig"（IDF bool choice 局限，`data-model.md` §2）。后续任何日志时间戳/后端版本改动，必须先跑 `../specify/quickstart.md` §2c 同值核对再提交；可考虑在子工程校验脚本中固化该检查（属工程约定改动，需另开需求，不在本组件范围）。
- **V-4 两位年上限（明确非目标，仅登记）**：完整 `YYYY` 年份需 IDF 无公开 API 的私有改造，本轮与后续均不纳入本组件范围；若未来成为硬需求，应另开组件级需求评估。

## 20261028_specs-rewrite

- [x] 落盘结构重写（承接上轮已完成主体，本轮收口）：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md）；api 份更名 xiaozhi-esp32-embedded2-api.md；specify 与 tasks/review 内全部旧路径引用改写；需求与判据零变更。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。
