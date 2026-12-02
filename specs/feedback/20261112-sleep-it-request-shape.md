---
feedbackId: FB-20261112-sleep-it-request-shape
captureStage: IMPLEMENT
triggerSource: 20261112_sleep-switch-effective 实现取证——sleep 起播链路名实错配缺陷在 IT/E2E 全绿下漏网
deviationType: 规范漏洞
requirementId: 20261112_sleep-switch-effective
component: specs/specs/sleep（IP-12/IP-13）
relatedSkills: specify, implement
status: 待挑选
---

# IT/E2E 请求形状未对齐真实客户端调用点，端到端假绿交付

## 期望 vs 实际

期望（既有冻结契约）：`server-api.md` §1.7 / `data-model.md` §7.4——`POST /xiaozhi/app/sleep/play` 请求体为 `{playing}`（无 `noise` 字段）。集成测试应按**真实客户端调用点实际构造的请求**驱动服务端。

实际：`tests/it/test_sleep_real_three_end.py`（IT-12）与 `tests/test_sleep_playback_controls_it.py`（IT-13）的起播调用全部写成 `{"playing": true, "noise": "rain"}`——这是真实移动端（`state.ts` `requestSleepPlay` 只发 `{playing}`）**从不发送**的请求形状。真实链路下服务端场景恒回落 `"rain"` 而主题包跟随最近选择 → 名实错配 → 设备端退纯时钟；测试因自带 noise 恒与 pack 侧一致而全绿，缺陷漏网交付。同类根因：主题四档（star/moon/minimal/breath）的语义请求在 IT 中被写成真实场景 id，掩盖了「移动端发模拟档 id、服务端必拒」的真实断链。

## 根因归因

规范漏洞（可沉淀判据）：`specify`（integration-test 设计口径）与 `implement`（阶段 B 写测试节）均未约束「IT/E2E 的请求构造必须取自真实客户端调用点」。测试作者按**端点能力**（handler 支持 body.noise）而非**调用方形状**拼装请求，天然把「端点支持的可选参数」当成「真实链路必经路径」，恰好绕开回落分支与映射分支。

## 回流落点建议（候选，由用户挑选，AI 不擅自改 skill）

- `implement` skill 阶段 B「写测试」节 + `specify` skill integration-test 设计口径：增判据——**IT/E2E 编排的请求载荷必须取自真实客户端调用点的实际构造**（实现侧 grep 前端/调用方代码取证），端点支持但调用方不发的可选参数不得写入测试请求；确需覆盖「显式参数」分支时须并行保留真实形状用例，且回落/映射分支至少各一条。
- `code-review` skill P1 判据：审核集成测试时核对请求形状与真实调用方一致，形状漂移计 `partial`（假绿）。
