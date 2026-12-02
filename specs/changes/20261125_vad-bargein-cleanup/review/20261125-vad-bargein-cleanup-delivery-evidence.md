# 20261125_vad-bargein-cleanup 交付证据快照

## 交付内容

VAD 彻底退出打断链路：删应用层 `SetVadCallback` 订阅与 `OnAfeVadState` 处理函数，VAD 起音/止音都不再触碰 `barge_in_pending_`，消除上轮遗留的「止音误清唤醒标志」竞态。AFE 引擎与其内部 `VadEdgeDebouncer` 保留（引擎内部处理 + F-6 上行语音活动信号，非打断用途）。

## 任务 → AC → 证据

| 任务 | AC | 证据 |
|---|---|---|
| T69 删 VAD 回调/处理函数 + 注释同步 | AC-168 | `xiaozhi_app.cc`/`.h` 应用层无 `SetVadCallback`/`OnAfeVadState`（grep 命中 0）；`barge_in_gate.h`/`test_barge_in_abort.cc` 注释同步 |
| T70 完工核验 + IT-25 断言复跑 | AC-168 / IT-25② | 静态断言四项：应用层 VAD 符号 0 / 引擎 `vad_debouncer_` 3 / 引擎 `SetVadCallback` API 1（保留）/ 唤醒回调 2；host codec 全绿；全量 25 模块通过 |

## 静态断言明细

- 应用层 `xiaozhi-esp32-embedded2/main/xiaozhi/` 中 `SetVadCallback|OnAfeVadState` 命中 = **0**（注释亦已去符号名，可机判）
- 引擎 `main/audio/afe_audio_engine.cc` 中 `vad_debouncer_` 命中 = **3**（保留：SetMinSpeechFrames / Reset / Feed）
- 引擎 `main/audio/include/afe_audio_engine.h` 中 `SetVadCallback` API 定义 = **1**（保留供引擎内部/兼容）
- `xiaozhi_app.cc` 中 `OnAfeWakeBargeIn` 命中 = **2**（注册 + 定义，唤醒打断链路完整）

## 验证结论

- host 全量：26 模块，25 通过、clock 失败（master 既有基线失败，与上轮 `20261125_afe-wake-bargein` 交付记录一致，非本需求引入）
- worktree 环境注：新 worktree 缺 `managed_components/espressif__cjson`（git 不跟踪），首轮全量有 4 模块 configure 失败系此环境缺失；从主工作区复制补齐后重跑，4 模块转为通过——非代码缺陷。
- 服务端/移动端/协议：零改动。

## 交付闸门自检

- [x] AC-168 有代码锚点（4 文件）且静态断言可机判
- [x] IT-25 断言②已更新（TC-CHA-12）
- [x] 确认区无本需求残留分节
- [x] tasks T69/T70 已勾选、留痕本快照
- [x] 7c 已通过（用户「确认」）
