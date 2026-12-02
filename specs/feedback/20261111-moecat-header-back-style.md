---
feedbackId: FB-20261111-moecat-header-back-style
captureStage: SPEC
triggerSource: 用户实时纠正「二级页面返回按钮样式及文字样式没按原型来」（2026-11-11）
deviationType: SPEC缺口（设计空白/契约未定义）
requirementId: 20261110_moecat-header（二级页返回按钮/文字视觉规格细化）
component: specs/specs/moecat-app
relatedSkills: specify, constitution
status: 待挑选
---
# 二级页返回按钮/文字视觉规格缺失，实现无对齐基准

## 期望 vs 实际

- 期望：二级页（`title-back` 屏）的返回按钮与"返回"文字视觉严格按原型（统一外壳 `ScreenShell` 头部）对齐——含返回图标形态、颜色、字号、字重、与文字的间距/布局。
- 实际：`specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-ui.md` §1.3.1 仅声明"头部容器取主题令牌键、零色值字面量（AC-12）"，**未细化返回按钮/文字的精确视觉参数**；实现 `src/moecat/nav/ScreenShell.tsx` 以 `‹` 文本符号（`backGlyph`：色 `subText` #C2B6EE、字号 `title` 18、字重 600）+"返回"文字（`backLabel`：色 `subText`、字号 `body` 14、字重默认 400）呈现，与原型不符，且无任何契约可对照校准。

## 根因归因

1. **SPEC 缺口（主因）**：`ui.md` §1.3.1 对框架级共享组件（统一外壳头部）的视觉规格仅给"取令牌键"的约束，**缺"返回按钮/文字须给出图标形态、颜色、字号、字重、间距"的可执行细化要求**；下游实现只能凭令牌默认组合猜测，无从对齐原型。
2. **门禁缺失**：`specify/SKILL.md` 与 `constitution` I-9 均无"前端共享组件视觉规格须给出精确参数（颜色/字号/字重/间距/图标形态），仅声明令牌键不足以交付"的可 grep 判据，导致设计份收尾未被拦下。
3. 非纯执行偏差：规范本身未提供对齐基准，实现无从"遵守已有规范"。

## 回流落点建议（候选，按 §3 路由矩阵）

- **SPEC 缺口 → 设计份**：`specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-ui.md` §1.3.1 补充"二级页返回按钮与文字视觉规格"小节（图标形态、颜色令牌、字号档、字重、间距布局），并追加变更记录（`pending-impl-sync`）。
- **实现回流**：`src/moecat/nav/ScreenShell.tsx` 按新规格调整 `backGlyph`/`backLabel` 样式；若需独立令牌则在 `src/moecat/theme/values.ts` 增补（如 `back` 专有色/字号组）。
- **门禁候选（待用户挑选后落地）**：`specify/SKILL.md` 收尾校验增一条"前端共享组件视觉规格须列明精确视觉参数（颜色/字号/字重/间距/图标形态），不得仅声明令牌键"；或在 `constitution` I-9 加一条同类机判口径。
