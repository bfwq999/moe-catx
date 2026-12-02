---
feedbackId: FB-20261122-chat-language-vs-ui-i18n
captureStage: SPEC
triggerSource: 用户实时纠正（"说了这个语言跟multilingual没关…multilingual是界面多语言，我这个是控制ai大模型聊天用什么语言生成"；同类第二次，上一轮已纠正过"一个是ai聊天时回答的语言，一个是移动端自己界面的语言，别搞混了"）
deviationType: 知识类/概念误解
requirementId: 20261121_ai-settings-relocate
component: specs/specs/moecat-ai + specs/specs/xiaozhi-service
relatedSkills: specify
status: 待挑选
---

# 区分「AI 聊天输出语言」与「界面多语言 / 界面 i18n」

## 期望 vs 实际

期望：本需求的"语言"专指**控制 AI 大模型聊天用什么语言生成回答**——用户在移动端 AI 页签选择（中文/英文），下发设备 NVS，服务端据设备在 prompt 模板 `{{language}}` 占位符注入，约束 LLM 输出语言。它与任何"界面文字多语言"机制无关。

实际：AI 连续两轮把它与界面多语言混为一谈——上一轮把 `LangScreen`（App 界面 i18n，`setLanguage`）拉进改动范围，本轮取证看到 `multilingual` 聚合根规格里有"language 白名单 + NVS 键 + OTA 下发"字眼，又把它当作主改组件复活。用户两次纠正。

## 根因归因

- 知识欠缺：把"语言"这个词在不同子系统的语义当作同一概念，未先按"谁消费这个语言值"分类。
- 判据缺失：各组件 spec 对"语言"一词的指代没有一处统一的辨析条目，导致按字面关键词检索 `language` 就误判归属。

## 判别口诀（应沉淀为判据）

问"这个语言值是给谁看的"：
- 给**大模型**看（注入 system prompt 约束输出语种，经 `{{language}}`）→ 聊天输出语言，归本需求，涉及 `moecat-ai` + `xiaozhi-service`(prompt) + embedded2(NVS)；**与 `multilingual` 无关**。
- 给**人**看（设备屏/App 的界面文字、提示音语种）→ 界面多语言，归 `multilingual`（设备端）或 `moecat-me`/i18n（App 端）；**与本需求无关**。

## 回流落点建议（候选，按 §3 路由矩阵）

知识类/概念误解 → 建议写进工程 docs 指南：在 `xiaozhi-esp32-server/docs/` 与 `xiaozhi-esp32-mobile/AGENTS.md` 增一条"语言术语辨析"判据（按"给谁看"三问分类），供后续需求归属判定引用。待用户从 feedback 挑选后按 I-4.4 三层路由落地（单工程细节 → 工程 AGENTS/docs，不进 speckit 包）。
