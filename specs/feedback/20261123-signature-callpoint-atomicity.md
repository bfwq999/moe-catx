---
feedbackId: FB-20261123-signature-callpoint-atomicity
captureStage: IMPLEMENT
triggerSource: T58 改 gate 纯函数签名后 idf.py build 失败（xiaozhi_app.cc 旧调用点 too few arguments）
deviationType: 规范缺口（拆任务粒度）
requirementId: 20261123_bargein-echo-gate
component: specs/specs/xiaozhi-service
relatedSkills: implement
status: 待挑选
---

# 「改签名」与「改调用点」拆成两个任务，中间提交不可构建

## 期望 vs 实际

期望：纯函数/接口签名变更与其**全部调用点适配**应落在同一原子任务（或紧邻串行且构建验证贯通），保证分支任意提交可独立构建（任务卡「每任务一组可独立回滚的提交」隐含此意）。

实际（2026-11-23）：阶段 A 把 `ShouldTriggerBargeIn`/`BargeInBlockedByMicSaturation` 签名变更（T58，文件范围仅 gate.h + 测试）与调用点适配（T60，xiaozhi_app.cc）拆成两个任务；T58~T59 期间分支 HEAD 构建必红（调用点旧签名），T59 验证命令中的 `idf.py build` 实际由同批 T60 才转绿——只能以「T59 提交说明注明构建依赖 T60 适配」折衷，破坏「每提交可构建、可独立回滚」。

## 根因归因

拆任务时按「文件范围」切任务（gate.h / app.cc 分属两任务），未把「签名变更的编译耦合」识别为不可拆的原子意图；implement skill 的任务边界指标（单一可验收意图）没有把「签名变更必须连同调用点同批交付/验证」写成显式判据。

## 回流落点建议（候选，由用户挑选，AI 不擅自改 skill）

- `implement` skill 阶段 A 任务边界指标增判据：**接口/纯函数签名变更任务必须把全部调用点适配纳入同任务（或把构建验证推迟到调用点任务），并在任务卡「依赖」中显式标注编译耦合**；避免「改签名任务独立可绿、调用点任务单独承压」的中间红态。
