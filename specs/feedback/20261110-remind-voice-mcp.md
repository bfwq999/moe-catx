---
feedbackId: FB-20261110-remind-voice-mcp
captureStage: SPEC
triggerSource: 用户实时纠正（原话：「提供 mcp 接口，支持通过小智语音添加提醒」）
deviationType: 功能漏洞（功能入口遗漏）
requirementId: 20261102_moecat-remind
component: specs/specs/moecat-remind
relatedSkills: specify, constitution
status: 待挑选
---

# 提醒能力需暴露 MCP 工具，支持「小智」语音经对话添加提醒

## 期望 vs 实际

- 期望：服务端新增 MCP 工具（如 `self.reminder.add`），使「小智」对话系统能经语音识别 + LLM function call 调用该工具来添加提醒 / 闹钟；与既有 `self.alarm.*` MCP 工具同族。
- 实际：AI 在 ② SPEC 第 1 轮只规划了移动端 UI 入口（闹钟/自定义提醒的增删改启停）与六条 HTTP 端点，**完全遗漏了语音/对话入口**——即没有 MCP 工具让小智语音添加提醒。这是功能入口漏洞。

## 根因归因

- 概念缺口（主因）：本工程「小智」对话经 MCP 工具操控设备/服务端能力是既有范式（见 `core/api/alarm_handler.py` 的 `self.alarm.*` 工具名常量与 `core/providers/tools/device_mcp/`），但 `specify` 与子工程 `AGENTS.md` 均无「凡是用户可经对话触发的业务能力须暴露 MCP 工具」的判据；AI 只从原型（纯移动端界面）推导功能，漏掉对话入口。
- 同类 ≥2 次风险：与 `20261110-remind-single-table`、`20261110-remind-dual-write` 同属「提醒能力设计遗漏既有系统范式」一类缺口。
- 非纯功能取舍：语音添加是独立入口，不改变 UI 语义，属新增能力点。

## 回流落点建议（候选，按 §3 路由矩阵）

- 主落点（工程规范缺口）：宿主工程根 `AGENTS.md` 或 `docs/` 能力建模小节增一条——「凡用户可经『小智』对话触发的业务能力，除移动端 UI 外，须暴露对应 MCP 工具（工具名 `self.<domain>.*` 风格），由对话 LLM function call 调用；MCP 工具与 HTTP 端点共用同一 handler 落库逻辑」。
- 三层分流：该判据只在本工程成立（涉及小智 MCP 工具范式）→ 只写工程 `AGENTS.md` / `docs/`，**不进 speckit 包、不进总纲、不写 `CB-n`**。
- 由用户挑选后才落地；本候选不自动消失、不自动回补，AI 不擅自改写任何规范文本。

## 本轮（20261102_moecat-remind）即时处理

- 用户已显式要求，AI 在 ② SPEC 即时修订：新增 `spec.md` F-6「小智语音添加提醒」+ AC-32~AC-34；`xiaozhi-esp32-server-api.md` 新增 C-7 MCP 工具 `self.reminder.add`（复用 RemindHandler 落库逻辑、参数校验与隔离同 UI 保存）；`integration-test.md` 新增 IP-8 / IT-8（MCP 工具 → 落库 / 下发 / 隔离）；`loop-state.json` 的 ipCount +1、acCount +3。本期仅做 `add`（用户原话「添加」），`query`/`delete` 等工具标注为可扩展、不本期。
