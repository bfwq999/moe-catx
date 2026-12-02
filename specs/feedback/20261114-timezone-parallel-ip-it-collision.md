---
feedbackId: FB-20261114-timezone-parallel-ip-it-collision
captureStage: IMPLEMENT
triggerSource: 交付收口合并暴露（I-4.4.1 同步反思）——20261114_device-timezone 与并行需求的 20261113_watch-prototype-align 各自从同一基线派生 clock-theme 组件内 IP-9/IT-15 编号，合并时撞号，被迫交付收口期改号（IP-9→IP-10、IT-15→IT-16，涉及 integration-test.md 矩阵与小节、design/quickstart 引用、测试脚本更名 run_timezone_it15→it16），提交 ed17ded
deviationType: 规范漏洞
requirementId: 20261114_device-timezone
component: specs/specs/clock-theme/
relatedSkills: specify, implement
status: 待挑选
---
# 并行需求 worktree 各自派生组件内 IP/IT 编号，合并必撞号且无前置判据

## 期望 vs 实际

- 期望：两个并行需求分支（worktree 模式下常态）若同触一个聚合根组件，各自 SPEC 出口派生的集成点 IP-n / 集成测试 IT-n 应能无冲突合并——要么派生时预留并行号段，要么合并时由机器改号并有改号清单。
- 实际：本需求（时区）与 watch-prototype-align（表盘对齐）并行开发，双方 SPEC 出口时基线相同，都按「组件内当前最大编号 +1」各取 IP-9/IT-15；交付收口合并时发现撞号，只能在主工作区手工改号（矩阵行、IP 小节标题、IT 引用、design.md/quickstart.md 引用、一键脚本名与内部注释、证据快照），合并提交说明文本仍残留改号前口径（ed17ded 已注记以收尾提交为准）。同类风险在本仓库多 worktree 并行开发模式下必然复现（当前同时存在 device-timezone / moe / moecat-remind / xiaozhi-service 多个需求线）。

## 根因归因

- 规范漏洞：constitution I-1.5 只规定「集成点 IP-n / 集成测试 IT-n 组件内唯一递增」，specify/implement skill 均无「并行需求分支派生组件内编号时如何防撞」的判据（号段预留 / 派生时读变更桥对端 / 收口合并改号规程均未定义）；本仓库多 worktree 并行是常态工作模式，缺口必然复发。

## 回流落点建议（候选，按路由矩阵）

- 落点：`skills/specify/SKILL.md`（IP/IT 编号派生细则）补并行防撞判据——候选方案：① 派生时读 `loop-state.json` 的 `codeLocation` 兄弟 worktree 清单与其 open/frozen 批内已占编号，取「已知占用 + 1」（软防撞，成本最低）；② 收口合并阶段（implement 阶段 C 收口序列）加「组件内 IP/IT 编号唯一性机检 + 冲突时统一改号清单落变更记录」（兜底，必做机检）。
- 同步建议：`skills/implement/SKILL.md` 阶段 C 的收口自检五项追加第 6 项「合并树中受影响组件 integration-test.md 的 IP/IT 编号无重复」。
