---
feedbackId: FB-20261112-02
date: 2026-11-12
deviationType: 规范缺口反思
status: 待挑选
source: 20261111_music-wakeup 修复轮回归验证（I-4.4.1 实现/验收暴露问题同步反思）
---
# FB-20261112-02 集成测试基建（fixture/harness）必须随用例同提交入库

## 期望 vs 实际

- 期望：`*IT` 测试类与其依赖的 fixture/harness 在同一提交入库，任何会话检出即可收集执行。
- 实际：`tests/it/test_music_playback_real_e2e.py` 依赖的 `music_env` fixture（REPL 客户端 + stub LLM + 临时曲库 + 日志偏移助手）由 T-8 代理写在**未提交的本地 conftest 补丁**里，随需求 worktree 清理（`git worktree remove`）丢失；已提交树 14 用例全部 collection ERROR，先前"全绿"证据在提交树上不可复现（验证代理以 `git log --all -S 'def music_env'` 全历史空取证）。

## 根因归因

implement SKILL「写测试」节约束了用例落盘位置与回填，但**未显式要求 fixture/harness 与用例同提交**；代理把"跑绿"当完成、把基建留在工作区，交付闸门（阶段 C 六步取证）只 grep 测试类存在、未实际收集执行一遍已提交树。

## 回流落点建议（按 I-4.4 三层路由）

- 项目无关流程纪律 → `skills/implement/SKILL.md`：阶段 B「写测试」与阶段 C「测试侧取证核验」各增一条——IT 的 fixture/harness 与用例同提交入库；阶段 C 第 2 步取证须在**已提交树**上执行收集（pytest --collect-only / ctest -N）通过，防"工作区绿、提交树红"。
