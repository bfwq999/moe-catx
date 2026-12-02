---
feedbackId: FB-20261112-moecat-switch-race-it-timing
captureStage: UAT
triggerSource: 用户验收缺陷报告「切换设备后，首页设备状态未切换」
deviationType: 规范漏洞
requirementId: 20261111_device-switch-online
component: specs/specs/moecat-app（机制层 comm）+ specs/specs/moecat-home（AC-44）
relatedSkills: specify, implement
status: 待挑选
---

# 集成测试注入时序与真实链路不一致，归属竞态假绿交付

## 期望 vs 实际

期望（既有冻结契约）：`20261111_device-switch-online` AC-44——切换到新默认设备后、其快照帧到达前，首页呈未知态（不显示旧设备的在线/电量/心情）；快照到达后按该帧回填。机制层 spec F-10——「当前默认设备 id 变化时清空 `device` 分区中来自旧设备的事实字段为未知态」。

实际：① `comm.ts` 的清空逻辑只挂在「下一帧 state 到达且 currentId 变化」上，无「currentId 变化即清空」的独立触发点；② 服务端 `set-default` 成功后立即经 WS 推快照帧，而客户端要等 HTTP 响应回来再 `GET /device/list` → `applyServerList` 才更新 `currentId`——快照帧到达时归属判定 `deviceId !== currentId` 成立，整帧丢弃；之后无任何复位/回放机制，首页保持旧设备状态直至新设备下一次上报（可能永不来）。既有 IT（`MoeCatDeviceSliceOwnershipIT` / `comm-device-ownership.test.ts`）装配时**先**落 devices 镜像**再**注帧，与真实到达时序（帧先到、镜像后更新）相反，竞态场景未被覆盖，测试全绿交付。

## 根因归因

两层叠加：

1. **AI 未遵守已有规范**（修本次即可）：AC-44 的「快照到达前呈未知态」在册，实现缺独立清空触发点，属实现偏离。
2. **规范漏洞（可沉淀判据）**：`specify` / `implement` 的集成测试设计口径缺「注帧/写分区时序须模拟真实到达时序（异步竞态两侧的事件先后顺序按真实链路排布）」判据——IT 允许把天然并发的两路（WS 推送 vs HTTP 响应→镜像更新）人为串行化为"安全顺序"，掩盖归属判定竞态，假绿通过出口卡点。补一条「IT 事件编排须按真实链路时序（帧先于镜像更新到达的场景必须覆盖）」即可在测试设计期拦下同类问题。

## 回流落点建议（候选，由用户挑选，AI 不擅自改 skill）

- `implement` skill 阶段 B / `specify` skill（integration-test 设计口径）：增判据——涉及「判定依赖两路异步输入先后」的集成点，IT 编排必须包含真实时序（快者先到）场景，禁止只编排安全顺序。
- `code-review` skill P0/P2 判据：审核「归属/竞态判定」类改动时，核对 IT 是否覆盖竞态时序场景。

## 修复走向（不属于回补，按 I-8.1 纯 Bug 修复豁免 spec 更新）

契约（AC-41~AC-44 / AC-55~AC-56）无需变更；修复落机制层 `comm.ts`：① 订阅 devices 分区、currentId 变化即复位事实字段（补 AC-44 独立触发点）；② 被归属判定丢弃的 state 帧按 deviceId 暂存最近一帧、currentId 变化后匹配回放（补竞态，保 AC-41「快照到达后回填」语义成立）。
