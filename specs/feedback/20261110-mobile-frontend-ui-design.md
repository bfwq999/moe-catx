---
feedbackId: FB-20261110-mobile-frontend-ui-design
captureStage: SPEC
triggerSource: 用户实时纠正「mobile-api.md，移动端是前端，应该出 ui 设计份」（2026-11-10）
deviationType: 规范漏洞（门禁缺失；同类 ≥3 次）
requirementId: 20261110_sleep-playback-controls（口径核查轮）；关联存量组件 clock-theme / moecat-app / moecat-auth / moecat-home
component: specs/specs/clock-theme, specs/specs/moecat-app, specs/specs/moecat-auth, specs/specs/moecat-home, specs/specs/sleep
relatedSkills: specify, constitution
status: 待挑选
---

# 前端子工程反复产出 `-api.md` 设计份：规范条文已清楚，但缺可 grep 的门禁与存量核对

## 期望 vs 实际

期望：`xiaozhi-esp32-mobile` 是前端（RN/TS）子工程，只出 `<子工程>-ui.md`；前端模块契约（模块导出签名 / 状态分区登记 / 跨组件 helper / 编排顺序 / 错误语义）并入该份的「模块契约附录」，仓库中不存在任何以 mobile 命名的 `-api.md` 设计份。规范依据（**均已存在、并非本次新增**）：

- `constitution/SKILL.md` I-6 目录结构：`<子工程>-api.md # 按子工程·接口设计（仅后端子工程，始终带前缀，多后端各出一份）`；`<子工程>-ui.md # 按子工程·界面设计（前端子工程，始终带前缀；前端模块契约并入本份）`。
- `specify/SKILL.md` §C「按子工程接口设计」：**本份只面向后端子工程**（多后端各出一份）；**前端子工程不另出 `-api.md` 份**——其模块契约作为 `<子工程>-ui.md` 的「模块契约附录」承载。

实际（2026-11-10 主仓 master 与两个 worktree 核查）：

1. 存量违规文件两份：
   - `specs/specs/clock-theme/specify/mobile-api.md`（标题「接口设计：xiaozhi-esp32-mobile 子工程」、无子工程前缀），在 `clock-theme` 主仓与 `xiaozhi-esp32-clock-theme` worktree 均存在；被 `data-model.md`/`design.md`/`spec.md`/`checklists.md`/`xiaozhi-server-api.md`/`tasks.md` 共 6 份文档 21 处引用。
   - `specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-api.md`（2026-11-04 已冻结契约，含 API-1~API-13），被 `moecat-app` 7 份文档及 `moecat-auth`/`moecat-home` 多份文档引用。
2. 同类用户纠偏已达 3 次，均为同一口径：
   - 2026-11-05 `moecat-auth` 第 4 轮：用户「移动端应该只有 ui 设计，不需要 api 设计」→ 删除 `xiaozhi-esp32-mobile-api.md` 整份（`D-CHA-03`，内容不迁移）。
   - 2026-11-07 `moecat-home`：用户裁定「mobile 属前端，只出 UI 设计份」→ 原独立 `-api.md` 等价并入 `xiaozhi-esp32-mobile-ui.md` §8 模块契约附录。
   - 2026-11-10 本次：「mobile-api.md，移动端是前端，应该出 ui 设计份」。
3. 本轮 `20261110_sleep-playback-controls` 落点**正确**：`specs/specs/sleep/specify/` 有 `xiaozhi-esp32-mobile-ui.md`、无 `-api.md`；仅 `tasks/tasks.md:548` 历史任务 T-S2 的输出描述残留对 `moecat-app/xiaozhi-esp32-mobile-api.md` 的引用（历史留档、指向旧冻结契约，非本轮新增）。

## 根因归因

1. **门禁不可执行（主因）**：`constitution` I-9 自检清单与 `specify/SKILL.md` 步骤 5 落盘校验均无「前端子工程不得存在 `-api.md`」的可 grep 机器判据。条文写清楚了，但收尾时没有一条命令能把它变成 PASS/FAIL，AI 每次都靠自觉。
2. **存量未核对**：SPEC 收尾与契约冻结时只核对本轮新增文档，不扫描组件目录既有设计份命名，导致历史违规文件持续留存，并被新写的 `design.md`/`server-api.md`/`checklists.md` 继续引用（引用面越滚越大）。
3. **同类 ≥3 次**：按 `feedback/SKILL.md` §0「AI 未遵守已有规范（规范已清楚）→ 不回流，修本次即可；仅当同类 ≥2 次才升级为门禁候选」，已达升级条件；同时「前端/后端子工程设计份分工」属值得沉淀为判据的领域概念。故本次按 I-4.4/I-4.6 登记候选，**不自动改 skill / 总纲 / CB-n**。

## 回流落点建议（候选，由用户挑选，AI 不擅自回补）

- `specify/SKILL.md` 步骤 5 与 §C/§D 增一条落盘前门禁：本需求涉及前端子工程时，须 `find specs/specs/<组件>/specify -name '*-api.md'` 核对不存在以前端子工程名命名的 `-api.md`；前端模块契约一律写入 `<子工程>-ui.md` 的「模块契约附录」。
- `constitution/SKILL.md` I-9 自检清单增同类可 grep 判据一句（项目无关、跨阶段通用），使 ② SPEC 出口与 ④ 代码审核可直接打分。
- 存量清理（`clock-theme/mobile-api.md`、`moecat-app/xiaozhi-esp32-mobile-api.md` 及其引用面）属**文件级范围扩缩 + 已冻结契约变更**，须用户显式拍板后按 I-4.2 单独回 ② SPEC 处置，不在本候选内自动执行。
- 按三层路由判定：本条「离开本工程仍成立」，属项目无关流程纪律，**只进 speckit 包的 skill / 总纲**，不写各工程 `AGENTS.md` 的 `CB-n`。
