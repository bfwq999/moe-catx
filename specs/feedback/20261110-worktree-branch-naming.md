---
feedbackId: FB-20261110-worktree-branch-naming
captureStage: SPEC
triggerSource: 用户实时纠正（原话：「A落盘，但建"xiaozhi-esp32-xiaozhi-service"这个worktree，别乱加日期」）
deviationType: 规范漏洞
requirementId: 20261110_record-interaction-memory
component: specs/specs/xiaozhi-service
relatedSkills: specify, constitution
status: 待挑选
---

# 需求 worktree 分支名不得自造后缀；同名已合并分支的复用缺判据

## 期望 vs 实际

- 期望：分支名恒按根 `AGENTS.md`「`xiaozhi-esp32-{组件spec名}`」口径，即 `xiaozhi-esp32-xiaozhi-service`；即使该分支已存在（已合并、未挂 worktree），也应复用它建 worktree，不得追加日期/序号后缀。
- 实际：AI 因该分支名被占用，擅自提出 `xiaozhi-esp32-xiaozhi-service-20261110` 并写进「将改动文件清单 / 待拍板清单」，偏离既有命名口径，被用户纠正「别乱加日期」。

## 根因归因

- 规范漏洞（主因）：根 `AGENTS.md`「需求 worktree 分支命名规范」只规定命名口径与 `git worktree add <目录>/<分支名> -b <分支名>` 形式，未覆盖「同名分支已存在且 `loop-state.json` 的 `codeLocation.state=merged`」的情形；constitution I-7 也只枚举 `state=worktree`（复用既有）与 `state=none`（新建），`merged` 情形无判据。AI 为避免 `-b` 失败而自造后缀。
- 按 feedback skill §0 属「规范缺失 / 判据不可执行 / 门禁缺失」：补一条可 machine-check 的判据后，下次同类问题可规避，不是单纯「AI 未遵守已有规范」。
- 非纯设计决策：分支名是流程口径，不是功能中枢位置 / 是否落库一类取舍。

## 回流落点建议（候选，按 §3 路由矩阵）

- 主落点（工程规范缺口）：宿主工程根 `AGENTS.md`「需求 worktree 分支命名规范」补一条——① 分支名恒取组件 spec 名，禁止日期/序号后缀；② 同名分支已存在且已合并时，用 `git worktree add <目录> <分支名>`（不带 `-b`）复用，并在分支内与 `master` 对齐后再落盘；③ `loop-state.json` 的 `codeLocation` 按实际写 `worktree` + 该分支名与路径。
- 若判定需同步 constitution I-7 补「`merged` 情形下新需求如何建 worktree」的项目无关判据，属 speckit 包层，须用户挑选后由 ① 节点处理；AI 不擅自改。
- 三层分流：本工程特有的分支命名与 worktree 目录约定 → 只写根 `AGENTS.md`，不进 skills / 总纲 / `CB-n`（除非用户挑选）。
- 由用户挑选后才落地；本候选不自动消失、不自动回补，AI 不擅自改写任何规范文本。
