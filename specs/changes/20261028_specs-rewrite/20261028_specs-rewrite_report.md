# 完成报告：specs 按新规范（20261028_specs-rewrite）全量重写落盘结构

> 逐轮追加不覆盖。本报告承载 2026-10-30 人工执行轮（续跑收口）的执行记录；2026-10-28 首轮（预算中断）已迁 11 组件、上轮中断半成品 5 组件的背景见 `requirement.md`。

## 1. 本轮范围与结论

- 结论：**`specs/specs/` 全部 21 个组件已按 2026-10-28 新规范（`specify/` 单目录）落盘，旧 `spec/`+`plan/` 目录全部删除（历史看 git），五项自检全过**。
- 本轮处理 10 个组件：全量迁移 6（xiaozhi-service、transport、board-waveshare-amoled-175c、wifi-provisioning、wake、board-moe）+ 上轮中断半成品收口 4（websocket2、voiceprint、framework、sleep，其中 framework/sleep 的 `specify/` 为本轮落盘、review/loop-state 补建）。
- 上轮已迁 11 组件（ota、mcp、qemu、db-schema、asset-build、log-timestamp、multilingual、font-render、digital-human、clock-theme、app-manager）本轮仅做结构核验与索引行补记，未改动其文件。

## 2. 逐组件旧→新落点（本轮 10 组件）

| 组件 | 迁移方式 | specify/ 份清单 | 特殊处置 |
| --- | --- | --- | --- |
| xiaozhi-service | 全量迁移 | 8 份（spec/checklists/design/data-model/quickstart/integration-test/embedded2-api/server-api，api 份沿用全名） | 2 个 *_report.md 与 changes 台账同名文件不一致 → review/appendix_* 留档 |
| transport | 全量迁移 | 8 份（embedded2-api 改名全名） | artifacts/ 原样保留 |
| board-waveshare-amoled-175c | 全量迁移 | 7 份（embedded2-api 改名全名） | — |
| wifi-provisioning | 全量迁移 | 7 份（embedded2-api 改名全名） | — |
| wake | 全量迁移 | 7 份（api 已全名） | 20261025_wake-model_report.md 不一致 → appendix 留档；既有待裁定 DEC-3 在 checklists 如实保留 |
| board-moe | 全量迁移 | 7 份（embedded2-api 改名全名） | spec/testpoints.md 并入 integration-test.md（含 TP-19）；2 个 report 不一致 → appendix；上轮遗留临时脚本 `_tmp_migrate_20261028.py` 删除；artifacts/ 保留 |
| framework | 本轮落盘 | 7 份（embedded2-api 改名全名） | review/review.md 补建；20261021_sleep-mode_report.md 不一致 → appendix |
| sleep | 本轮落盘 | 9 份（embedded2-api/xiaozhi-server-api/mobile-ui 三份改名全名） | review/review.md 与 .loop-state.json 补建；spec 头部 status 由 draft 校正为 implementing（依据见其 review 快照）；20261021_sleep-mode_report.md 不一致 → appendix（先前已建） |
| voiceprint | 半成品收口 | 7 份（沿用上轮 5 份 + 本轮补 checklists/integration-test） | .loop-state.json 按 §6 模板重写 |
| websocket2 | 半成品收口 | 7 份（沿用上轮 4 份 + 本轮 data-model/api/design 按「原文迁入」补正） | 上轮重写版经抽样比对发现丢失符号级契约（17 项）与原文小节、kConnecting 误标已发布 → 按内容零变更约束恢复原文，详见其 review 补正快照 |

## 3. integration-test.md 改写与 TP/UT 映射要点

- 一句话：全部 9 份（含 voiceprint 补齐、websocket2 沿用上轮 IP/IT 版）按剧本 §3 固定四节改写（分工与边界/集成点矩阵硬门禁/各 IP 小节/本期不做），旧 TP/UT 编号全量保留映射表——framework TP/UT 1~76、xiaozhi-service TP-F/B/S/X 43 点、sleep 78 点、wifi TP-1~26、transport TP-1~22、wake TP-1~22、board-moe TP-1~19（含 testpoints 并入）、board-waveshare TP-1~12、voiceprint TP-1~13+R1~R3；「由 AC 派生单元测试承载」的落点均注明判据命令唯一落点 quickstart。
- 无跨单元集成点的组件无（本轮 10 组件均有集成点，未用空矩阵措辞；log-timestamp 等上轮组件已按各自形态落成）。

## 4. 路径改写与自检

- 路径改写行数（脚本 diff 计数，含复制改写与引用同步）：framework 378、websocket2 319、board-moe 224、sleep 220、xiaozhi-service 207、transport 172、wifi-provisioning 156、wake 152、board-waveshare 135、voiceprint 14；另 tasks/review 追溯指针补写 17 行 + 残余目录级引用手工精修约 25 行 + 各组件追加节。
- 五项自检（逐组件全过）：① specify/ 份齐且旧文件一一有落点；② 首/末小节抽查 + 跨单元断言要点吸收；③ `.loop-state.json` 可解析且 status 与 `specify/spec.md` 头部同值；④ 组件内无指向 `spec/`、`plan/` 的活引用（白名单：剧本 §5 模板自述字样、`.speckit/constitution.md` 章节名「spec/plan 职责边界」引用、sleep tasks 历史 as-built 记录——均为历史/结构语境）；⑤ 未动指派范围外文件（主控仅另按职责更新本台账与 `specs/specs/specs.md` 索引行）。
- 白名单登记（3 处，均非文件路径活引用）：xiaozhi-service `specify/design.md` 与 `specify/xiaozhi-esp32-embedded2-api.md` 中「spec/plan 职责边界」为宪法章节名；sleep `tasks/tasks.md` 2026-10-23 as-built 回写历史记录提及「plan/tasks」。

## 5. 遗留与异常

- wake：DEC-3（`kWakeFailed` 死路径处置）为既有待人工裁定项，迁移如实保留于 `specify/checklists.md` 待裁定节与 `.loop-state.json` pendingSteps，未替人工拍板。
- wifi-provisioning：`CONFIG_BOARD_QEMU_PROVISIONING` 入库取值差异（偏差㉘）与 20261025 增量 REQ-24 人工终审为既有遗留，pendingSteps 登记。
- framework：运行观测缺档（V-61~V-67）为既有遗留，pendingSteps 登记。
- sleep：无旧 `.loop-state.json` 可沿，`status` 按 tasks 勾选与完成报告证据取 implementing 并在 spec 头部同步校正（双留痕）；S-7 未闭环登记 pendingSteps。
- websocket2：上轮重写版内容丢失经补正恢复，上轮重写版可从 git 历史查证；其 quickstart/spec/checklists/integration-test/loop-state 沿用上轮。
- 全部运行级验证在本轮未复跑（纯文档结构迁移，剧本纪律）；各组件历史 SKIPPED(env)/SKIPPED(build-window) 条件项口径不变。

## 6. 本轮台账同步

- `specs/specs/specs.md`：14 个组件索引行补 20261028_specs-rewrite 修订记录。
- `specs/changes/changes.md`：20261028_specs-rewrite 行状态 → 已交付（2026-10-30 续跑收口）。
- `specs/changes/20261028_specs-rewrite/requirement.md`：状态 → 已交付。
