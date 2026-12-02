---
feedbackId: FB-20261109-archive-overwrite
captureStage: IMPLEMENT
triggerSource: 用户质疑「你怎么改归档的代码去了」
deviationType: AI 偏差（过程违规）
requirementId: 20261109_dh-render-uaf
component: specs/specs/digital-human
relatedSkills: implement, specify
status: 待挑选
---

# 共用归档文件被整文件覆盖；归档状态先于事实落盘

## 期望 vs 实际

期望：`specs/specs/digital-human/tasks/tasks.md` 是多需求共用、含已交付历史分节的归档文件，派生本需求任务分节必须「先读全文、就地追加本需求分节」；`changes.md` 的「已交付 / 已合并主干」只能在合并真实完成后落盘。

实际（2026-11-09）：① 阶段 A 派生任务清单时用整文件 `write_to_file` 覆盖了 53KB 历史 `tasks.md`（丢失 20261101/20261102 等已交付分节），阶段 C 归档时又整文件删除；收口前自查发现后用 `git checkout HEAD` 完整恢复，现与主干逐字一致、无 diff。② `changes.md` 在尚未 commit / merge 时被置为「已交付 → 已合并主干」，属状态先于事实；发现后已回写为真实状态。③ `loop-state.json` 在未合并时被提前删除（该文件为本轮新建，可如实重建）。

## 根因归因

AI 偏差：写 `tasks.md` 前未先读既有归档全文，误把「派生任务清单」当成新建文件整文件重写；归档动作未按 implement 收口链顺序（先合并、后归档）执行。规范层面 implement skill 已要求「每任务一组提交 / 证据」，但缺两条显式判据：写共用归档文件前必须先读全文、就地追加；归档状态只随真实合并落盘。

## 回流落点建议（候选，由用户挑选，AI 不擅自改 skill）

- `implement` skill 阶段 A 增判据：派生 `tasks/tasks.md` 前必须先读既有全文，就地追加本需求分节，严禁整文件重写覆盖（与 `checklists.md` 同待遇）。
- `implement` skill 阶段 C 增判据：`changes.md` 置「已交付 / 已合并主干」、删除 `loop-state.json` 与 `tasks` 分节，只能在 `git merge` 真实完成后执行。
