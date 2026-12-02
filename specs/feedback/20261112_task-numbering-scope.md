---
feedbackId: FB-20261112-task-numbering-scope
deviationType: 规范判据不清
source: ③ IMPLEMENT（阶段 A 拆任务编号时发现）
status: 待挑选
date: 2026-11-12
---

# FB-20261112-task-numbering-scope · tasks.md T-n 编号唯一性作用域判据不清

## 期望 vs 实际

- **期望（规范文本）**：implement skill A-产出物「T-n 编号**组件内唯一、跨需求递增**（不同需求不撞号）」+ A-验证清单「补完任务沿用本需求分节的 T-n 编号递增、未复用或重排已有任务 ID」。
- **实际（项目实践）**：`specs/specs/digital-human/tasks/tasks.md` 的历史交付需求分节清除后，新需求复用了已交付需求用过的 T-n 系列——实证两例：T26 系列（20261102_dh-lazy-pixel 与 20261106_dh-expr-pack-ui 各用 T26-1~n）、T29 系列（20261110_dh-resident-load 归档快照 T29-1~6 与 20261111_dh-lipsync-agc 的 T29-1~5）。live tasks.md 内唯一性始终成立（分节清除后编号腾空），归档/review 按需求 ID 分节消歧。

## 根因归因

规范「跨需求递增（不同需求不撞号）」与「交付后清除本需求 tasks 分节（任务历史查 git）」两条纪律组合后，**编号作用域没有判据**：分节清除了，新需求能不能复用腾空的编号？若严格跨需求递增，live 文件会无限增长编号（T-n 越涨越大、检索无意义）；若按 live 文件唯一，归档里就会撞号。当前实践是后者，但规范文本没写明，AI 每次拆任务都要自行猜测（本次按项目实证实践选了 live 唯一）。

## 回流落点建议（按 I-4.4 三层路由）

- **项目无关流程纪律** → `skills/implement/SKILL.md` 阶段 A「任务编号」处补一句作用域判据，例如：「T-n 唯一性作用域 = live tasks.md（已交付分节清除后编号可复用；跨需求不撞号仅在 live 分节共存时约束），归档按需求 ID 分节消歧」；或维持现状但把「跨需求递增」措辞改为「live 文件内唯一」。
- 不涉及本项目跨工程基线（CB-n）或单工程 docs/。

## 备注

- 本次实现未因该模糊造成实际冲突（live 文件无 T29 残留），属判据澄清类信号，优先级低。
- 由用户挑选后按 feedback skill 路由落地；未挑选前不自动改规范。
