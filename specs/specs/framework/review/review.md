# review/review.md — framework（设备/事件/状态框架）

> 2026-10-28 随结构重写补建（原组件无 review/ 目录；本文件自补建时点起承载代码审核与验证留档，按需求 ID 分节）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md；spec/checklists.md + plan/checklist.md → specify/checklists.md（合并，20261028 本轮落盘）；plan/data-model.md → specify/data-model.md；plan/embedded2-api.md → specify/xiaozhi-esp32-embedded2-api.md（改名）；plan/plan.md → specify/design.md；plan/quickstart.md → specify/quickstart.md；plan/unittest.md → specify/integration-test.md（IP-1~IP-5，TP/UT 1~76 全量映射）；spec/20261021_sleep-mode_report.md → 与 changes 台账不一致 → review/appendix_* 留档；review/review.md 为本次补建（原组件无 review/）。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 378 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：review/review.md 为本次补建；.loop-state.json pendingSteps 登记运行观测缺档 V-61~V-67。
