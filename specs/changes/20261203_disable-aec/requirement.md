# 20261203_disable-aec 原始需求

## 元信息

- **需求 ID**：20261203_disable-aec
- **创建时间**：2026-12-03
- **状态**：进行中（SPEC 回流 → IMPLEMENT）
- **提出方式**：会话内用户裁定（附带诊断证据）
- **涉及组件**：`xiaozhi-service`（AFE 音频链路，embedded2 子工程承载）
- **需求分支**：`xiaozhi-esp32-xiaozhi-service`（git worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`，基于 master `3f79b4f4`）

## 原始需求（用户陈述 + 诊断上下文）

1. 用户实测真机弱音丢字：说"请关机"，服务端识别为"关"；EOU 诊断落盘 wav（`tmp/asr_base_eou_diag_4324cfc7-adfe-4d4b-adc0-e732a1a5d2de.wav`）逐块能量实测——"请"（0.12~0.36s rms 12~30）与"机"（1.08s/1.32s rms 64/33）被削到贴底噪（p10=8.5、裁剪阈值 30），仅"关"（0.42~0.90s rms 70~636）幸存。FireRed 双识别：原始 wav →"取关"、裁剪后 →"器官"，排除服务端判停/裁剪算法嫌疑（`_trim_silence` 本次仅裁头部 0.12s 纯静音，无误伤）。
2. 新固件上行链路全程过 AFE 的 AEC + NS 非线性处理；moe 板软件参考时延校准在 64/80ms 间来回跳（相关仅 0.5~0.7）、对齐不准，非线性压制把近端弱音节当残留回声削掉（既有真机实证：mic 峰值 ~19456 而 AFE 输出只剩 1200~3000）。
3. 用户要求查老固件（`xiaozhi-esp32-embedded/`）处理方式——探索结论：老固件（esp-moecat）虽 `aec_init=true` 初始化，但**运行期会话聆听/上行期 `disable_aec`**（仅唤醒词检测激活/speaking 期才 enable），且 `ns_init=false`、`agc_init=false`——上行语音实际为"裸麦克风直通"，弱音节原样进 opus，故不丢声音。
4. 用户裁定：**彻底关掉 AEC**（确认方案 A：引擎层关闭，保留参考回环设施）；追问确认"上行可以不走 AFE（的消回声）"与"vadnet/wake 分工不受影响"后，最终确认含 **NS 一并关闭**（对齐老固件实测行为）的修订方案。

## 用户裁定记录

- 「彻底关掉 AEC」→ 方案 A（引擎层 `aec_init=false`，保留参考回环/互相关诊断设施）
- 「确认」→ 含 NS 一并关闭（`ns_init=false`，对齐老固件）的修订落地清单

## 范围

- 仅改 `xiaozhi-esp32-embedded2/main/audio/afe_audio_engine.cc` 的 AFE 装配参数（AEC/NS 两布尔）；参考通道软件回环、时延校准、`LastEchoCorrPeak` 诊断、wake 裸麦通路、播报期增益降档、喇叭播放路径**零改动**。
- 服务端/移动端/协议零改动。
