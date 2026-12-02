# 20261125_wake-bargein-bypass-gates 交付证据快照

## 交付内容

真机缺陷修复：播放期唤醒命中不再被 VAD 时代的声学门（AEC 静默窗 / feed 超限 / 回声相关 / 饱和守卫）常驻拦截——打断判定调用点恒传放行值、饱和守卫调用块与拦截路径移除；唤醒命中只要在播放期且本轮未触发即打断播报。

## 根因

实现未对齐 `20261125_afe-wake-bargein` 已冻结口径（DEC-1 / AC-145~147「三道门对唤醒路径不适用、不喂入唤醒判定」）：调用点仍喂入四道门，播放期 mic×参考互相关常驻 ≥0.5（第六道闸阈值）、静默窗/feed 超限条件常在 → 唤醒命中永远判 false → 播报停不下来。

## 任务 → AC → 证据

| 任务 | AC | 证据 |
|---|---|---|
| T71 调用点绕开声学门 | AC-145/146/147/149 | `xiaozhi_app.cc` 调用点 `in_aec_distrust_window=false`、`afe_feed_overflow_recent=false`、`echo_corr_peak=0.0f`（`LastEchoCorrPeak` 喂入 0 处）；静默窗计算删除（`kAecConvergenceSilenceMs` 在 cc 中 0 处）；饱和守卫调用块与 AC-145/146 拦截路径移除；动作块直接执行 |
| T72 完工核验 | AC-149 | host 全量 26 模块：25 通过、clock 失败（master 既有基线，非本需求引入）；既有用例**零改动零回归**（门控纯函数/常量/host 用例资产化保留：`barge_in_gate.h` 中 `kAecConvergenceSilenceMs`/`kEchoCorrBlockThreshold`/`BargeInBlockedByMicSaturation` 共 4 处在位）；AC-168 既有断言复跑仍过（应用层 VAD 符号 0 处）；唤醒链路完整（`OnAfeWakeBargeIn`/`barge_in_pending_` 9 处） |

## 保留的资产（升级条件启用时恢复喂入）

- 门控纯函数 `ShouldTriggerBargeIn` 六参签名与全部分支、`BargeInBlockedByMicSaturation`、`kEchoCorrBlockThreshold`、`kAecConvergenceSilenceMs` 常量——零改动；
- host 单测 `test/codec/test_barge_in_abort.cc` 既有用例零改动、全绿；
- feed 超限监测计算保留（AC-148），仅不再作为打断门。

## 已知风险与升级条件

- 播报内容恰含唤醒词时 wakenet 会在回声中检出并自打断一次（`already_triggered` 每轮至多一次兜底，无死循环）；真机复现即按 AC-145 升级条件另立需求恢复门控喂入。

## 闸门自检

- [x] 静态断言集四项全过
- [x] host 全量零回归（clock 为 master 既有基线失败）
- [x] 纯函数/常量/用例资产化保留（AC-145~147 验证手段口径）
- [x] 服务端/移动端/协议零改动
- [x] 7c（用户确认修法）
