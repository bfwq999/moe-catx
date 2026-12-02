# 20261125_afe-wake-bargein 交付证据快照

> 阶段 C 归档留痕（sync 即删 tasks 分节与 loop-state.json，删前落本快照；任务历史查 git log）。

## 交付内容

把 TTS/会话播放期本地打断触发源由 VAD 起音改为 AFE 内置 wakenet 唤醒词命中；VAD 仅留作上行语音活动信号；音乐态删 VAD→打断回调（回归 F-2 原规格）；服务端 AC-102 零改动。

## 任务 → AC → 证据映射

| 任务 | 回链 AC | 证据 |
|---|---|---|
| T63 host 单测先行 | AC-101/AC-168 | `test/codec/test_barge_in_abort.cc::test_barge_in_trigger_by_wake`；`./test/run_all_host_tests.sh codec` → `[ OK ] codec` |
| T64 门控首参改名 | AC-168 | `barge_in_gate.h:26` `ShouldTriggerBargeIn(bool wake_detected, ...)`，`return wake_detected`；host 全绿 |
| T65 会话 AFE 开 wakenet + 唤醒回调 | AC-101/AC-144/AC-167/AC-168/AC-169 | `xiaozhi_app.cc:1798` `enable_wakenet=true`、`:1819` `SetWakeCallback`、`:1830` `OnAfeWakeBargeIn`；VAD 回调无起音置位 |
| T66 静态断言 + 服务端回归 | AC-101/AC-167/AC-168/AC-169 | grep 四项全过；`test_full_duplex_abort_it.py` + `test_interrupt_audio_continuity.py` → 8 passed |
| T67 AC 号锚点补完 | AC-149/AC-167/AC-169 | `grep -rl` 三 AC 命中文件数各 ≥1；host 全绿 |
| music/T1 删音乐态 VAD 回调 | AC-6/AC-7 | `music_playback_app.cc` 无 `SetVadCallback`→`OnBargeInDetected` 直连，仅 `SetWakeCallback`@297 |

## AC 覆盖对账（9 条相关 AC）

AC-101(6) / AC-144(3) / AC-145(4) / AC-146(5) / AC-147(3) / AC-149(1) / AC-167(1) / AC-168(3) / AC-169(1) —— 括号内为 `grep -rl` 命中文件数，全部 ≥1，无 missing。

## 集成点

IP-25 / IT-25 已回填测试载体与实跑结论（见 `xiaozhi-service/specify/integration-test.md`）：host + 静态断言 + 服务端 pytest 三段全绿；真机唤醒打断为 `SKIPPED(env)` 运行级条件项。

## 交付闸门自检

- [x] 单测：host codec OK；服务端 abort 8 passed（零回归）
- [x] AC 全覆盖、IT-25 落地、确认区无残留
- [x] 协议帧零变更、服务端/移动端代码零改动
- [x] 契约冻结批次 `20261125_afe-wake-bargein-01`，7c 二次确认通过

## 遗留疑点（留 ④ 代码审核裁定，非阻断）

1. `OnAfeVadState` 止音回调仍清 `barge_in_pending_`（冻结设计 D-CHA-15 明确规定「VAD 仅消费止音清标志」）。理论上唤醒命中置位后若紧接 VAD 止音可能误清标志；按设计实现未改，建议 ④ 审核结合真机时序裁定是否需在唤醒路径屏蔽止音清标志。
2. `afe_audio_engine.cc:113` 降级日志仍写「音乐态唤醒打断降级」（历史文案，会话态现亦用 wakenet）；属 P3 边角文案、不在本需求任务文件范围，未越范围改，建议后续统一文案需求处理。

## 合并与 codeLocation

- 需求分支 `xiaozhi-esp32-wake-bargein`，worktree `/home/leiyf/esp/xiaozhi-esp32-wake-bargein`
- 交付闸门通过 → 合并回主干 → 清理 worktree → `codeLocation.state=merged`（本快照留痕后四组件 loop-state.json 按 sync 即删口径删除）
