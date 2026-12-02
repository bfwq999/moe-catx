# 原始需求：clock-theme 四轮需求收口（任务分解 → 实现 → CONVERGE）

- 需求 ID：`20261028_clock-theme-converge`（收口轮）
- 提出日期：2026-10-28
- 提出者：用户
- 涵盖轮次（均为 clock-theme 组件在 `specs/specs/clock-theme/tasks/tasks.md` 中已分解但**未实现/未回填测试**的需求轮）：
  - `20261027_clock-theme-day-independent` 主题与天数、时刻无关（用户纠正回流）
  - `20261027_clock-theme-single-story` 取消纯文本降级、改用内置默认主题
  - `20261027_clock-theme-daily-package` 每日零点拉取今日主题
  - `20261028_clock-theme-package-datamodel` 主题包数据契约落地（服务端）
  - `20261027_rebuild-clock-theme` 遗留的测试欠账（UT-29~34 / UT-40~48、IT-7~IT-10）

## 用户原话

> 按 spec 规范开始进入任务分解->实现->CONVERGE。要求所有单元测试通过，中途不要用户确认一直到完成。

## 需求要点（由原话与组件现状推导，逐条可验）

1. 按 spec 规范走完整闭环：② 任务分解 → ③ 实现 → ④ CONVERGE，不跳节点。
2. **所有单元测试必须通过**（不允许通过删测试、放宽断言、伪造日志达成）。
3. 全程不打断用户确认，直至完成。
4. CONVERGE 需按每个受影响聚合根组件的五件套核 AC 全覆盖与集成点全覆盖，
   并把无法自动判定的项如实登记为缺口 / 豁免（转人工验收），不得静默通过。

## 验收口径

- 组件五件套（`spec.md` / `specify/*` / `tasks/tasks.md` / 代码 / 测试）自洽；
- `specs/specs/clock-theme/tasks/tasks.md` 中全部任务状态如实回填；
- 各子工程单元测试真实执行且通过（embedded2 host ctest、scripts unittest、
  server unittest、mobile jest）；
- 实现偏差与遗留逐条登记（DEV-7~DEV-9、T-27）。
