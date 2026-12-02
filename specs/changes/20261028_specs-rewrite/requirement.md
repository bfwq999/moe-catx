# 需求规格：specs 按新规范（20261028_specs-rewrite）全量重写落盘结构

## 0. 需求元信息

- 变更来源：用户指令（定时任务人工执行轮）——「将 specs 下的 specs 按新规范全部重写，如果重写完成后则忽略此任务要求。」
- 类型：修改已有（对 `specs/specs/` 全部 21 个组件的落盘结构做迁移重写；无新组件）
- 关联需求：-（治理性结构变更，规范依据为 `specs/specs/specs.md` 2026-10-28 现行规范与 `.codebuddy/skills/specify/SKILL.md`；上承 2026-10-19 聚合根五件套迁移）
- 影响的聚合根 specs 清单：`specs/specs/` 下全部组件目录（app-manager、clock-theme 除外——二者已于 2026-10-28 早前轮次对齐）；另补建本台账并更新 `specs/specs/specs.md` 组件索引行与 `specs/changes/changes.md` 索引行
- 状态：已交付（2026-10-30 人工执行轮续跑收口：21 组件全部落盘新规范、旧目录删除、索引与台账同步；本轮执行记录见同目录 20261028_specs-rewrite_report.md）
- 分支/变更：仅记录，不建分支（specs 文档变更随主工作区提交，由用户决定提交时机）

## 1. 原始需求

- 将 specs 下的 specs 按新规范全部重写，如果重写完成后则忽略此任务要求。
- （规范锚点）新规范 = 2026-10-28 起的 `specify/` 单目录结构：组件现状统一为 `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / `<子工程>-api.md`，界面件为 `<子工程>-ui.md`）+ `tasks/tasks.md` + `review/review.md` + 仅当前态快照的 `.loop-state.json`；旧 `spec/`+`plan/` 目录在重写校验通过后删除（历史看 git）；unittest.md 改写为 integration-test.md（集成点矩阵 + IP-n/IT-n，旧 TP/UT 编号保留映射）；api/ui 份前缀统一为子工程目录全名。

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| 20261028_specs-rewrite | specs/specs/<21 组件>/ 落盘结构 | 结构重写（内容零变更约束） | 低 | 全部文件受 git 跟踪、可从历史恢复；F-n/AC/REQ/TP/IT 编号与判据语义不变；上轮（预算中断）已迁移的 5 组件按"补齐收口"处置，不重做 |

## 3. 未知项与假设

- U-1 上轮中断遗留的 5 组件中间态（specify/ 部分就绪、旧目录未删）：假设=补齐收口而非推倒重做；验证方式=正文采样比对 + 缺失文件补齐 + 悬空引用清扫后删除旧目录。
- U-2 api/ui 份前缀口径：规范文字为"子工程 ID 三处一致"，app-manager 参照用全名（`xiaozhi-esp32-embedded2-api.md`）、clock-theme 用短名（`embedded2-api.md`）。假设=本轮新迁移一律取子工程目录全名；clock-theme 已收口文件不改名（历史收敛轮产物，差异在此登记）。
- U-3 上轮已迁组件个别测试设计标注"原白盒设计丢失/退役"（log-timestamp/asset-build/db-schema）：假设=如实保留该标注并在 integration-test.md 内以 TP→AC 派生单测/quickstart 判据承载，不伪造恢复；验证方式=review 留档与台账交叉核对。
