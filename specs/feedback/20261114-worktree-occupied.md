---
feedbackId: FB-20261114-worktree-occupied
captureStage: SPEC
triggerSource: 用户实时纠正（原话摘要：「我不是要你将需求写到xiaozhi-service spec中么，你乱建什么分支，分支不也在么」）
deviationType: 规范漏洞
requirementId: 20261113_asr-eot
component: specs/specs/xiaozhi-service/
relatedSkills: constitution, specify
status: 待挑选
---
# 同名需求 worktree 被其他在途需求占用时的处置判据缺失

## 期望 vs 实际

- 期望：组件需求分支/worktree（`xiaozhi-esp32-xiaozhi-service`）已存在时，新需求 20261113_asr-eot 的 SPEC 增量直接落到既有分支/worktree，不新建分支。
- 实际：AI 发现该 worktree 含其他在途需求（20261113_tts-stream / 20261113_refine-agent-expression）的未提交文件后，**未呈报用户**，自行新建 `xiaozhi-esp32-asr-eot` worktree/分支落盘。

## 根因归因

- 规范漏洞：constitution I-7 只规定「同名 worktree 已存在须核实后写 worktree；仅当 state==none 才新建」，未定义「同名 worktree 已存在但被其他在途需求占用（dirty、非本需求文件）」时的处置判据；AI 自行裁量另建，偏离用户预期。
- AI 跑偏成分：已识别出「占用」事实，正确动作应是停下呈报并请用户裁定，而不是自行选择绕开路径。

## 回流落点建议（候选，按路由矩阵）

- 落点：`skills/constitution` Part I（I-7 需求分支纪律）补机器可执行判据：
  同名 worktree 已存在但含**非本需求**的未提交文件/在途需求目录时，AI 不得自行另建分支或 worktree；必须向用户呈报占用现状（在途需求清单 + 脏文件），由用户裁定「复用共用（追加式编辑、loop-state 并行合并）/ 排队等该需求交付 / 新建并命名带需求后缀」后执行。
- 同步建议：specify「分支」节与 loop-state schema 增补「同组件多需求并行在途」的并行字段约定（activeFeature 单值与 pendingChangeIds 并集冲突的记录口径）。
