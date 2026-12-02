# requirement.md — 20261124_dh-unload-stuck 数字人交还标记卡死与等待刷屏修复

## 1. 需求元信息

| 项 | 值 |
| --- | --- |
| 需求 ID | `20261124_dh-unload-stuck` |
| 名称 | 数字人交还标记卡死毒态自愈与 EnsureLoaded 等待限流诊断 |
| 状态 | 已交付（2026-11-24 交付闸门通过：host digital_human 36/36 零回归 + moe 板构建 EXIT=0；真机复验为用户侧运行级条件项） |
| 创建时间 | 2026-11-24 |
| 影响聚合根 | `digital-human`（主，F-12 并发生命周期不变量缺陷修复） |
| 涉及子工程 | `xiaozhi-esp32-embedded2`（固件）；server / mobile 零改动 |
| 分支 | `xiaozhi-esp32-digital-human`（复用：旧分支无领先提交，快进对齐 master 98212f45）；worktree `/home/leiyf/esp/xiaozhi-esp32-digital-human` |
| 适用范围口径 | 纯 Bug 修复 + 诊断埋点（I-8.1 豁免 spec 条目变更）：恢复「交应在百毫秒级完成」的既有预期行为，不改任何对外契约 |

## 2. 原始需求

> moe 真机中：`W (21:04:12.164) dhuman: EnsureLoaded：交还 5s 未完成（继续等待，避免并发装载踩内存）`，随后该 WARN **刷屏**（超时后每 10ms 轮询重复打印）。

用户裁定轨迹（2026-11-24）：

- AI 呈报根因候选与修复方案四要素（WARN 限流 + 超时状态快照 + 毒态自愈 + Unload 竞态兜底），用户显式「**确认**」拍板按方案执行。

## 3. 根因分析

**刷屏直接原因**：`EnsureLoaded` 交还等待分支的 WARN 条件写在 while 循环内，超 5s 后每 10ms 轮询打一条（100 条/秒），且该分支无上限死等（对照 `rebuild_busy_` 分支有 break 降级）。

**交还长时间不完成的根因候选**：

1. **候选 ①（强，本期修复）：接管/交还窗口竞态把 `unloading_` 卡死**。时序：`EnsureLoaded` 通过 `unloading_==false` 检查后，`Unload()` 在窗口内置 `presenting_=false, unloading_=true`；`EnsureLoaded` 因 `loaded_==true` 幂等早退返回 true，随后 `SetPresenting(true)` **重申** `presenting_=true`；渲染任务下一轮循环头 `ShouldRender()==true` → 继续渲染、永不进空闲分支 → `unloading_` 无人清理；此后 `Unload()` 幂等早退不清 `presenting_`，状态永久卡死，下一次接管在等待分支死等。moe 真机表情自动进出（EmoteReturnTimer + 接管）高频触发 on/off 边沿，窗口虽窄但现实可撞。
2. **候选 ②（本期只加诊断，不在本轮修）：渲染任务被板级送显通路永久阻塞**——moe 板 `LockFrame()` 为 `xSemaphoreTakeRecursive(send_mutex_, portMAX_DELAY)`（递归互斥无优先级继承），若其它任务在 `esp_lcd_panel_io_tx_color` 内部挂死持锁，数字人任务永远拿不到锁。诊断快照（eTaskState=Blocked + 栈高水位）可实证；若真机复现再另开需求处理板级锁。

## 4. 修复方案（已获用户显式确认）

| # | 改动 | 文件 |
| --- | --- | --- |
| 1 | WARN 限流：5s 一条（对齐渲染 Loop `last_push_warn_us` 做法），超时打印附 `presenting/render_idle/rebuild_busy` 状态快照 | `main/digital_human/digital_human.cc` |
| 2 | 超时诊断快照：dhuman 渲染任务 eTaskState + 栈高水位（区分候选①②③：Blocked=卡送显互斥/esp_lcd 事务；Ready/Running=饿死或长帧） | 同上 |
| 3 | 毒态自愈：渲染循环头检测「`unloading_` 为真但 `ShouldRender()` 为真」（接管已在交还窗口内重新生效，本次交还作废）→ 仅清 `unloading_`，跳过 ReleaseVolatile 与交还回调 | 同上 |
| 4 | `Unload()` 幂等早退分支同时重申 `presenting_=false`（交还被重复调用时兜底停呈现） | 同上 |

**夹带决定（用户已确认）**：改动 3 跳过交还完成回调（前台恢复）——毒态下接管已重新生效，恢复前台是错误行为，跳过才是正确语义；本次交还的展开缓存清理由下次正常交还补做。

## 5. 范围边界

- **不改**：渲染管线、装载互斥（AC-95/96 机制）、板级送显实现、时钟/前台应用、包格式、服务端与移动端。
- **不做**：候选②的板级锁加固（待真机诊断证据，另立需求）。
