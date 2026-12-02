---
feedbackId: FB-20261114-remind-spec-naming-drift
captureStage: IMPLEMENT
triggerSource: 实现暴露 SPEC 缺口（I-4.4.1 同步反思）——第 5 轮实现期发现 design.md §3.2/§3.3 prose 中的工具参数命名（camelCase）与冻结契约表 C-9/C-10（snake_case）不一致，IMPLEMENT 前置核对时人工发现并回流修正（3 处，提交 2ff97fa）
deviationType: 规范漏洞
requirementId: 20261102_moecat-remind
component: specs/specs/moecat-remind/
relatedSkills: specify, implement
status: 待挑选
---
# 设计份 prose 与冻结契约表的参数命名无逐字对账判据

## 期望 vs 实际

- 期望：设计份（design.md 等）prose 中引用的 MCP 工具/接口参数命名，与 `<子工程>-api.md` 冻结契约表逐字一致；不一致的漂移应在 SPEC 出口前被机器/自检拦住。
- 实际：第 5 轮设计回流时 §3.2/§3.3 prose 凭记忆重写了参数名（`intervalMinutes/focusMinutes` 等 REST 键名），与冻结契约 C-9/C-10（`interval_minutes/focus_minutes` 列名风格）漂移，直到 ③ IMPLEMENT 开工前核对契约时才人工发现，靠 I-4.1 回流修正（先文档后码，未造成实现返工，但暴露判据缺失——若 IMPLEMENT 直接按 prose 施工会产生与契约不符的下发参数）。

## 根因归因

- 规范漏洞：specify skill 的设计份写法细则与验证清单，均无「设计份 prose 引用参数/字段名时必须逐字取自契约表、禁凭记忆重写」的判据；设计份内 prose（§3.x）与契约表（C-x）两处独立写作、无对账门禁。
- 同类先例：本轮同批还有 §3.1 Project Structure 文件清单与实际落盘漂移（规划文件名 vs 实现合并后的文件布局），同属「设计份内部多处独立陈述无对账」的一类问题。

## 回流落点建议（候选，按路由矩阵）

- 落点：`skills/specify/SKILL.md` 设计份写法细则/自检清单补一条：设计份 prose 提及工具入参/接口字段名时**逐字复制** `<子工程>-api.md`/`data-model.md` 契约表的命名，禁凭记忆转写（camelCase ↔ snake_case 是高发漂移点）；`skills/implement/SKILL.md` 阶段 A 拆任务交叉校验项同步加「任务引用的参数名与契约表逐字一致」。
- 同步建议：阶段 C 六步取证的「装配同构核验」可顺带核设计份 prose ↔ 契约表命名一致性（一行成本）。
