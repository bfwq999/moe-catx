---
feedbackId: FB-20261114-remind-spec-section-naming-drift
captureStage: IMPLEMENT
triggerSource: 实现暴露 SPEC 缺口（I-4.4.1 同步反思）——第 6 轮续做核对「SPEC 冻结」提交 d538bbd9 时，发现变更记录宣称与实际落盘/实跑证据不对账：① design.md 的 D-CHA-06 写「新增 §3.4」但正文并无该节；② integration-test.md 缺第 6 轮变更记录，且 D-CHA-06 引用的 TC-CHA-04 与第 4 轮既有记录撞号；③ IT-9/IT-10/IT-11 三条「测试类：PASS」回填行的断言已改写为 DEC-13 口径，但其 PASS 日期/用例数仍是上一轮实跑结果，读起来像新断言已实跑通过
deviationType: 规范漏洞
requirementId: 20261102_moecat-remind
component: specs/specs/moecat-remind/
relatedSkills: specify, implement
status: 待挑选
---
# SPEC 冻结提交的「变更记录宣称」与「实际落盘 / 实跑证据」缺对账门禁

## 期望 vs 实际

- 期望：冻结批次提交后，变更记录里每条「新增 §x / 对端 TC-CHA-nn」都能在对应设计份里找到同名章节与同编号记录；批次 `batchId` 在需求份/设计份/测试设计份/台账/loop-state 逐字一致；且 IT 回填行的 PASS 结论只描述与当前断言同一版本的实跑，新断言未实跑时应显式标注「待回填」。
- 实际（补充）：同一批次 `batchId` 在 `spec.md` F-CHA-07 写作 `20261114_remind-voice-fix`（连字符），而 `design.md` D-CHA-06、`integration-test.md` TC-CHA-05、`loop-state.json`、台账与 tasks 均为 `20261114_remind-voice_fix`（下划线），3:1 分裂；本次统一到下划线并在此留痕。
- 实际：d538bbd9 把第 6 轮标为「SPEC 冻结」，但只改了各份的变更日志/断言描述行——`design.md` 无 §3.4 正文、`integration-test.md` 无本轮变更记录、`TC-CHA-04` 与第 4 轮同号，三条 IT 回填结论沿用上一轮实跑数据。下游若按「已冻结」直接派生 tasks，会拿不到 §3.4 的实现口径，并可能把未实跑的 DEC-13 断言当作已通过。

## 根因归因

- 规范漏洞（可归因）：② SPEC 出口 / ③ IMPLEMENT 阶段 A 的门禁只核「确认区已闭环、矩阵缺口 0、loop-state 有 frozen 批」，没有一条「变更记录宣称的章节编号、对端变更 ID、IT 回填结论须与文件现状及实跑证据逐字对账」的自检判据；变更记录与正文分两处独立写作时，漏写正文/沿用旧编号/回填结论超前均不会被拦住。
- 非规范漏洞部分（本次执行偏差，不单列）：AI 写冻结提交时漏落 §3.4 正文，属已有纪律未遵守，修本次即可。

## 回流落点建议（候选，按路由矩阵）

- 落点一（项目无关，② SPEC）：`skills/specify/SKILL.md` 的设计出口自检清单补一条——冻结批次前逐条核对变更记录中的「新增 §x」在本文存在、对端 `<对象>-CHA-nn` 在对端文件存在且编号未与既有记录撞号，不一致即判 `pending-impl-sync`、不得标冻结。
- 落点二（项目无关，③ IMPLEMENT）：`skills/implement/SKILL.md` 阶段 A 入口门禁与阶段 C 六步取证补一条——IT 回填的「PASS（日期/用例数）」必须对应当前断言版本的实跑；断言改写后未实跑的须标「待本轮实跑回填」，实跑通过才更新结论，防「改断言不重跑」的假绿。
