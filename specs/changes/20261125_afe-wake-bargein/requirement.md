# 需求规格：AFE 打断改为「唤醒词才打断」

## 0. 需求元信息

| 项 | 值 |
| --- | --- |
| 需求 ID | `20261125_afe-wake-bargein` |
| 名称 | AFE 打断触发源由 VAD 起音改为唤醒词命中 |
| 类型 | 修改已有（`xiaozhi-service` F-18；`music-playback` F-2；`wake` F-1；`qemu` F-9） |
| 关联需求 | `20261114_full-duplex-voice`、`20261122_vadnet-bargein`、`20261122_music-afe-bargein`、`20261123_bargein-echo-gate`、`20261123_interrupt-audio-continuity` |
| 状态 | 进行中（② SPEC） |
| 涉及子工程 | `xiaozhi-esp32-embedded2`（主改）；`xiaozhi-esp32-server` 零改动；移动端零改动 |
| 分支/变更 | 需求分支 `xiaozhi-esp32-wake-bargein`，worktree `/home/leiyf/esp/xiaozhi-esp32-wake-bargein` |

## 1. 原始需求

用户原话：**「修改afe，将打断能力改成通过唤醒才打断。」**

经方案预览澄清后用户拍板 **方案 A**（原话「A」）：

- 会话 / TTS 播报期：AFE 打开内置 wakenet、注册 `WakeCallback` 置打断标志；VAD 起音不再作为打断触发源（仅保留为上行语音活动信号）。
- 音乐播放态：删除 AFE 的 VAD→打断回调，只保留唤醒词命中打断（回归 `music-playback` F-2 既有规格）。
- 服务端：`AC-102`（播放中收帧过 VAD 即中断 TTS）本期**不动**。
- 范围收敛在 `xiaozhi-esp32-embedded2` 的 AFE 通路与打断门控。

## 2. 业务影响面

| SPEC 组件 | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| `xiaozhi-service` | F-18 / AC-101 / AC-144~149、F-26 / AC-159 | 主改 | 高 | 打断触发源 VAD→唤醒词；门控语义需重定；服务端 AC-102 不动须显式登记 |
| `music-playback` | F-2 / AC-6~10 | 轻量改 | 中 | 删除代码里额外的 VAD barge-in 回调，规格本就是唤醒词打断，补明确口径 |
| `wake` | F-1 / AC-16 | 轻量改 | 中 | 会话期 AFE 内置 wakenet 与板级检测开关的关系须澄清（板级会话态仍关，AFE 内检测独立承载打断） |
| `qemu` | F-9 / AC-13 | 轻量改 | 中 | QEMU 具参考通道时的播放期打断触发源改为唤醒词；运行级条件项 |
| `board-moe` | F-5 / AC-25 | 零改动登记 | 低 | AC-25 为 AEC 参考稳定性修复（抗 VAD 误打断），触发源变更后该修复保留不动 |

## 3. 未知项与假设

- U-1 唤醒词打断后是否给本地反馈（`GiveLocalAck`）；假设：沿用 barge-in 语义「不发本地反馈、不重新上报唤醒词、继续当前会话」，影响新增 AC-167，验证方式：固件日志与上行帧断言。
- U-2 唤醒词命中后 `SendAbortSpeaking` 的 reason；假设：`AbortReason::kNone`（与既有 VAD barge-in 一致，避免走 `kWakeWordDetected` 重入 `StartChat`），影响 AC-167，验证方式：abort 帧断言。
- U-3 VAD 专用误打断防线（AEC 收敛静默窗 AC-145 / feed 超限禁断 AC-146 / 饱和守卫 AC-147）对唤醒词路径是否适用；假设：唤醒词是确定性语义命中、非声学活动误报，不适用这三道 VAD 防线（与既有 `20261123_bargein-echo-gate` CHK-1「唤醒词路径不受影响」口径一致），影响 AC-168，验证方式：host 门控用例 + 设计份决策条目。
- U-4 wakenet 模型未物化（板级 wake 未初始化 / 热切换重扫窗口）导致 AFE 唤醒检测降级时的行为；假设：降级为「无播放期打断能力、播完」，**不回退 VAD 打断**（用户明确要「唤醒才打断」），影响 AC-169，验证方式：日志与静态断言。
- U-5 服务端 AC-102 保留引起的端到端行为差异（服务端侧仍可能 VAD 命中中断 TTS）；用户已明确本期不动，登记为跨端已知偏差，升级条件：用户另立服务端需求。
