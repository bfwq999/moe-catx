---
feedbackId: FB-20261114-timezone-increment-ac-impact
captureStage: IMPLEMENT
triggerSource: 实现暴露 SPEC 缺口（I-4.4.1 同步反思）——20261114_device-timezone mobile 实现期发现 AC-2 原文行数口径（「共 6 行」）未随 F-7 增量同步（新增时区入口行后实为 7 行），逐行驱动测试改到该行时才暴露，靠 I-4.1 回流修正（spec.md F-CHA-01，提交 54ac050 前）
deviationType: 规范漏洞
requirementId: 20261114_device-timezone
component: specs/specs/moecat-me/
relatedSkills: specify, implement
status: 待挑选
---
# SPEC 增量需求出口缺「既有 AC 受影响面核对」判据

## 期望 vs 实际

- 期望：跨组件增量需求（如「在既有分组新增一行入口」）设计出口时，除新增 F/AC 外，还应**显式核对所有受该增量影响的既有 AC 条目**（计数/枚举/清单类口径：行数、列数、屏数、键集大小等）并同步改写；SPEC 出口门禁应拦住「新增了行但既有 AC 仍写旧计数」的半增量状态。
- 实际：F-7 增量在 Me「设备与个性化」分组新增时区入口行，spec.md AC-2 原文仍写「两个分组卡共 6 行」且行清单未含时区行——SPEC 出口（含用户拍板、契约冻结、integration-test 缺口 0）全部通过，直到 ③ IMPLEMENT 阶段 B 写逐行驱动测试（AC-2 cases 数组）时才暴露行数矛盾，靠 I-4.1 回流补 F-CHA-01（先文档后实现，未造成代码返工，但属出口判据缺失）。

## 根因归因

- 规范漏洞：specify skill 的设计出口自检清单有「每条 AC 就近挂载」「编号连续」等结构性判据，但缺「增量需求须核对既有 AC 的计数/枚举类口径受影响面」一条；CHK/DEC 澄清聚焦新条目口径，不问「旧条目里有哪些写死了会被本次增量推翻的数字」。
- 同类先例：本组件 20261107_device_manage 增量（AC-2 当时也受影响——设备行改接分发 helper）走的是「AC-2 原文不动 + F-CHA 注记」路径，未暴露计数矛盾；说明该缺口是低频但必现的出口盲区。

## 回流落点建议（候选，按路由矩阵）

- 落点：`skills/specify/SKILL.md` 设计出口卡点自检清单补一条：**增量需求的出口核对项「枚举既有 AC 中被本次增量改变口径的条目（行数/列数/数量/清单枚举），逐条同步改写并记 `<对象>-CHA-<NN>`」**；`skills/implement/SKILL.md` 阶段 A 拆任务的交叉校验项同步加「任务触及的既有 AC 计数口径与 spec.md 现文一致（不一致先回 SPEC）」。
