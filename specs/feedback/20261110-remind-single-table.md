---
feedbackId: FB-20261110-remind-single-table
captureStage: SPEC
triggerSource: 用户实时纠正（原话：「data-model.md 中三张表合并成一张」）
deviationType: 规范漏洞 / 设计取径偏差（同物核对缺失）
requirementId: 20261102_moecat-remind
component: specs/specs/moecat-remind
relatedSkills: specify, constitution
status: 待挑选
---

# 提醒类配置数据模型应合并为单张表（kind 区分），而非每类一表

## 期望 vs 实际

- 期望：闹钟 / 自定义提醒 / 番茄钟三类配置**合并为一张表**，用 `kind` 列区分；不要拆成 `t_alarms` / `t_reminders` / `t_pomodoro_configs` 三张。
- 实际：AI 在 ② SPEC 第 1 轮把三类拆成「复用既有 `t_alarms` + 新建 `t_reminders` + 新建 `t_pomodoro_configs`」三张表（见 `data-model.md` DM-1/DM-2/DM-3）。用户纠正后即单表口径。

## 根因归因

- 概念缺口（主因）：本工程既有告警类数据本就可统一建模（闹钟与自定义提醒结构高度相似，差异仅字段子集），但 `specify` / `constitution` 与子工程 `AGENTS.md` 均无「同类业务数据优先单表 + 类型列区分」的显性判据；AI 套用「一类一表」直觉而漏问是否合并。
- 同类 ≥2 次风险：`20261110-remind-dual-write`（数据落点）、`20261110-xiaozhi-server-spec-term`（口语落点歧义）均属同物判据缺失；按 feedback skill §0 属规范缺失 / 判据不可执行。
- 非纯功能取舍：单表是更优终态（消除三套近似 schema、统一索引与迁移），不是二选一。

## 回流落点建议（候选，按 §3 路由矩阵）

- 主落点（工程规范缺口）：宿主工程根 `AGENTS.md` 或 `docs/` 数据建模小节增一条——「同源业务实体（结构近似、仅字段子集不同）优先单表 + 类型列（如 `kind`）区分，避免一类一表；既有表并入时写迁移脚本并标记废弃、旧 handler 改写回归」。
- 三层分流：该判据只在本工程成立（涉及 `t_` 表建模约定）→ 只写工程 `AGENTS.md` / `docs/`，**不进 speckit 包、不进总纲、不写 `CB-n`**。
- 由用户挑选后才落地；本候选不自动消失、不自动回补，AI 不擅自改写任何规范文本。

## 本轮（20261102_moecat-remind）即时处理

- 用户已显式裁定单表口径，AI 在 ② SPEC 文档即时修订：`data-model.md` 把 DM-1/DM-2/DM-3 合并为单一 `t_reminders`（kind 区分 alarm/custom/pomodoro，宽表 + 部分唯一索引）；`server-api.md` 六个端点改读写单表、`xiaozhi-esp32-mobile-ui.md` 不改表名、`integration-test.md` IP-4 改「单表 ↔ 迁移 ↔ 快照」；新增 CHK-17 裁定「既有 `t_alarms` 是否经迁移并入并废弃、alarm_handler 是否改写（零回归要求）」。该即时修订属需求澄清落地，不等待 feedback 候选挑选。
