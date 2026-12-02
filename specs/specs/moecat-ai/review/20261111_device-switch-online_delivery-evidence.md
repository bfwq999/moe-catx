# 20261111_device-switch-online 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-12）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T17 单测先行 | AC-28 / AC-29 / AC-30 | `__tests__/ai/events-online-edge.test.ts` 3 用例（先红后绿；含「应答挂起时 reachable 不被在线事实置真」探针）+ `static-scan.test.ts` 扩展全域零定时器门禁 |
| T18 实现 | AC-28~AC-30 | `src/moecat/ai/events.ts` `startAiOnlineRecoverCollector`（`comm.subscribe` 只读消费 state 帧、沿判定 `prev!==true&&next===true`）+ `index.ts` `assembleAi()` 幂等订阅（先退订再订）；`AIScreen.tsx`/`comm/**`/`registry.ts` 零改动 |
| T19 IT-10 | AC-28 / AC-29 / AC-30 / F-10 并发口径 | `__tests__/ai/it/MoeCatAiOnlineRecoverIT.test.tsx` 4/4（真实 AIScreen 常驻不重挂、帧经真实通道注入、在线沿+聚焦重取请求数 ≤2 且终值以最后成功应答为准） |

集成点矩阵：IP-10 由 IT-10 承接、缺口 0（测试类已回填 `MoeCatAiOnlineRecoverIT`）；INV-5 定稿口径「只登记 `state` 一处只读消费」经 AC-30 静态扫描 + 分区写入计数 0 断言守护。
