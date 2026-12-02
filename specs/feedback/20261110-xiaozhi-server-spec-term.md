---
feedbackId: FB-20261110-xiaozhi-server-spec-term
captureStage: SPEC
triggerSource: 用户实时纠正（原话：「我说的xiaozhi-server是指spec，不是指服务端server」）
deviationType: 知识类/概念误解
requirementId: 20261110_record-interaction-memory
component: specs/specs/xiaozhi-service
relatedSkills: specify, constitution
status: 待挑选
---

# 「xiaozhi-server」在需求口语中指 spec 载体，不是服务端子工程实现

## 期望 vs 实际

- 期望：用户说「这个写到 xiaozhi-server 去」时，指的是把需求的**规格**写进 xiaozhi-server 对应的 spec 组件 / server 设计份（文档落点）；AI 不应据此改变需求的功能落点（设备端 NVS 记录最后交互时间与最后心情、wake 带最后交互时间、服务端大模型生成差异对白）。
- 实际：AI 按目录名 `xiaozhi-esp32-server` 理解成「把功能整体移到服务端子工程实现」，并据此提出 DDL 迁移、固件零改动、推翻设备端 NVS 等一整套方案（上一轮 A 解读），属于需求范围被无依据改写。

## 根因归因

- 规范漏洞 / 概念缺口（主因）：本项目 spec 体系同时存在四类近似指称——子工程名 `xiaozhi-esp32-server`、组件名 `xiaozhi-service`、设计份名 `xiaozhi-esp32-server-api.md` 与 `xiaozhi-server-api.md`、历史派生组件称呼 `xiaozhi-server`（见 `specs/changes/20261021_sleep-mode/requirement.md:12,63`）；根 `AGENTS.md` 与各子工程 `AGENTS.md` 均无术语对照或判据，AI 无法判定口语 `xiaozhi-server` 的落点，只能按目录名猜。
- 同类 ≥2 次：`specs/changes/20261106_split-device-settings/requirement.md:28,44,54` 已把需求原文「方言并入 xiaozhi-server」判定为「未指明 specs 组件 ID……现有工程名为 `xiaozhi-esp32-server`、组件为 `xiaozhi-service`，目标待 CHK 确认」，当时只落 U-7 / CHK，未沉淀为可复用判据；本次为第二次。按 feedback skill §6 收敛判据，同类问题在第二次出现前判据应已机器可执行。
- 不属「AI 未遵守已有规范」：现有规范根本没有该术语判据，故按 §0「平台/领域概念被用户纠正且值得沉淀为判据」登记，而非仅修本次。
- 本次需求具体落点（哪一份 spec 载体）属需求澄清，另走 `checklist.md` 的 CHK，不写进本候选（三通道不混）。

## 回流落点建议（候选，按 §3 路由矩阵）

- 主落点（工程规范缺口 / 知识类概念误解）：宿主工程根 `AGENTS.md` 增「术语指代判据」小节（或 `docs/` 术语表 + `AGENTS.md` 薄索引），至少写清：① 用户口语 `xiaozhi-server` 默认指哪一份 spec 载体；② 若要指实现，须显式说「服务端子工程 `xiaozhi-esp32-server`」；③ 遇歧义先立 CHK，禁止默认改写功能落点或推导「整体迁移」类方案。
- 三层分流判定：该术语只在本工程成立 → 只写工程 `AGENTS.md` / `docs/`，**不进 speckit 包、不进总纲、不写 `CB-n`**。
- 由用户挑选后才落地；本候选不自动消失、不自动回补，AI 不擅自改写任何规范文本。
