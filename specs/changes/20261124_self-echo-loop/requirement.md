# 20261124_self-echo-loop — 回声自打断死循环治理（tts stop 后回声尾被误识别为用户语音）

- 创建时间：2026-11-24
- 状态：SPEC 进行中（需求已拍板 A/B/C/D 四方向，方案预览已获用户「1 =按此执行」）
- 受影响组件：`xiaozhi-service`（主：服务端回声窗 + barge-in 回声相关守卫）+ `board-moe`（校准相关度门槛收紧 + 静默增益恢复时序）
- 受影响子工程：`xiaozhi-esp32-server`（回声窗）+ `xiaozhi-esp32-embedded2`（门控 + board_moe）——移动端零改动
- 需求分支：`xiaozhi-esp32-self-echo-loop`（worktree `/home/leiyf/esp/xiaozhi-esp32-self-echo-loop`，基线 master `0a98f148`）

## 原始需求（用户报障原文，2026-11-24）

> 真机中自己发出"主人小智现在有点忙。。。"这个会自己打断，然后又重复说。

附真机日志一段（moe 板，2026-11-24 20:49:32~55，检出 `xiaozhi-esp32-moe`，与 master `0a98f148` 同源）。

## 用户拍板（2026-11-24）

方案预览四方向全选：**A 回声窗断环 + B barge-in 收紧 + C 校准收紧 + D 增益时序**，回复「1」＝按此执行（推荐值随方案预览交付，具体参数在 SPEC CHK/DEC 轮正式裁定）。

## 取证（真机日志证据链，死循环成因）

1. **误识别环（主诉「又重复说」）**：`tts stop`（41.086）→ 固件立即发 `listen start(auto)`（41.107）→ 静默增益过早恢复 37.5dB（42.196「静默恢复」）→ 回声尾被放大到饱和（43.227 上行原始峰值=32768）→ 服务端 ASR 识别出「是现在有点忙」（44.303）→ 服务端又回同一句「主人，小智现在有点忙」→ 循环。36.513「导致现在有点忙」、50.729「导致现在」同机制。
2. **播报期自打断（主诉「会自己打断」）**：播放期 AEC 板全双工上行，AEC 残留被 vadnet 判起音；饱和拦截线 30000 只拦 ≥30000，本次近批 mic 峰值=25984 < 30000 放行 → abort 自己的播报（47.137）；同轮另有两次被拦（27164 / 32768），回声峰值就在临界线上下波动，拦截不稳定。
3. **加重因素**：① 参考时延校准震荡（1426→1682 相关=0.31→1938 相关=0.54→1682 相关=0.55，采纳门槛 0.30 太低，弱相关也改写 → AEC 对齐被反复扰动）；② `tts stop` 一轮双发（41.086/41.208、47.142/47.289），固件对每次都发 listen start + 快速启停 codec 瞬态又污染校准窗口；③ 静默增益恢复过早（播完 ≈1.1s 即恢复 37.5dB 顶格）。

## 回流口径（方案预览已确认）

| 方向 | 回流落点 | 推荐参数（待 CHK/DEC 正式裁定） |
| --- | --- | --- |
| A 回声窗断环 | 服务端（xiaozhi-service 组件）：tts stop 后回声窗内 VAD 起音不开新话轮/不上报 stt；固件不改 kRelisten 逻辑 | 窗长 1200ms |
| B barge-in 收紧 | 固件（xiaozhi-service）：barge-in 第六道闸——起音批次 mic×参考互相关峰值 ≥ 阈值判回声拦截 | 阈值 0.5 |
| C 校准收紧 | board-moe：`kRefCalAcceptCorr` 0.30→0.50，修订 AC-25「相关度门槛维持既有取值」 | 0.50 |
| D 增益时序 | board-moe：37.5dB 静默恢复推迟到距播报结束 ≥ 窗（与 AEC distrust 窗同量级） | 2000ms |

明确不做（方案预览已声明）：固件 kRelisten 延迟发 listen start（服务端 VAD 会话内常开、延迟发拦不住回声尾判句）；AC-161 AEC 板 tts stop 零排空口径零变更；协议帧格式零变更（服务端内部判定逻辑）。

## 缺陷②（2026-11-24 同轮追加）：打断后的语音没有续传上来

用户补充（附服务端日志 2026-11-24 21:10:00~42）：barge-in 打断播报后，用户打断用的话与打断后继续说的话都没有进入下一话轮提交——服务端 `VAD_HB` 心跳持续打印但 `rms=0.0` 恒定（21:10:08~42 共 34s）。

取证结论：

- `VAD_HB` 心跳只在收到上行帧时打印（`core/providers/vad/silero.py:140-156`，rms 为帧内容 EMA）→ **帧在到、内容全静音**——不是断流，是采集/上行链路吐静音帧。
- 服务端 abort 清理只清下行队列（TTS 队列/音频队列/流控器），上行接收与 `asr_audio` 缓冲不受影响（AC-158/159 已落地，日志 "VAD judge states reset (asr_audio kept)" 印证）——静音不出在服务端。
- 上行帧内容 = AFE 输出（消回声后）。静音三案：① I2S RX 读零（Stop/StartOutput 快速启停干扰共享 I2S 时钟，日志多次 "Pending out channel for in channel running"）；② AEC 参考错位把语音消光；③ `mic_slot_` 自动切换到低能量声道（MIC2）。
- **确凿从证**：同日固件日志 `task_wdt` 抓到 `audio_input` 任务卡在 `moe_codec.cc:442`（`Read()` 内 5s 统计日志同步写 UART）与 `audio_afe` 卡在 AEC 计算超过 5s——采集热路径被 UART 日志拖死（真机 backtrace 已留档）。
- 加重因素：服务端一轮下发两次 `tts stop`，固件对每次都执行 Stop/StartOutput + listen start（日志三次 "Open codec device OK"），codec 启停瞬态进一步扰动 RX 与 AEC。

回流口径：并入本需求为设备侧上行连续性条目（xiaozhi-service AC-166，挂 F-26）+ 板级采集热路径日志纪律（board-moe AC-27）+ tts stop 幂等处置（DEC 待裁定），行为判据「打断后语音可进入下一话轮提交」以真机复测验证（运行级条件项），实现期同时落三案区分诊断埋点（上行批峰值 / AFE 输出峰值 / mic_slot 状态日志）。

### 老工程对照与硬件取证（2026-11-24，用户问「为什么老的 embedded 没有这些问题」）

老 embedded（`xiaozhi-esp32-embedded/`，重构前基线）五点机制差异（证据：`application.cc:1535-1543` 播放期 `EnableVoiceProcessing(false)` 关上行；`application.cc:1521-1533,281-289` tts stop → 等 `PLAYBACK_DRAINED` 才发 listen start + 恢复上行；esp-moecat `AUDIO_INPUT_REFERENCE=true` 硬件参考配置；固定增益 + `AEC_NLP_LEVEL_VERYAGGR`；热路径零日志、send queue 丢旧既有）：

- 问题①②（播报期误 abort / 回声尾误识别死循环）在老工程**机制上不存在**——半双工（播放期关上行）+ 排空后才续听，回声根本不上行；embedded2 为 F-18 全双工 barge-in 引入持续上行 + 立即续听，才暴露回声问题。
- **硬件取证（用户供 DeskBot V1.1 原理图，`board-moe/artifacts/`）**：ES7210 MIC1→CN3 / MIC2→CN4 均为外接麦克风座（带 MICBIAS），MIC3/4 空置；ES8311 DAC 输出 → NS4150B 功放 → CN2 扬声器，**ES8311 输出与 ES7210 之间无回采走线**——moe 板无硬件参考通道，老 esp-moecat `AUDIO_INPUT_REFERENCE=true` 系抄 esp-box 体系但硬件不成立的配置（R/MIC2 为真麦克风座，日志 R 与播放相关是声波物理回声非电回环）。**结论：软件参考回环 + 时延校准是 moe 板唯一选择，「废弃软件校准改硬件参考」路线否决**（DEC-B 关闭）；反证 C（校准门槛收紧）与 D（增益恢复窗）必要性。
- 可借鉴三点：①排空后/回声尾窗后才续听（固件版回声尾静默窗，DEC-A 新增候选）；②AEC NLP VERYAGGR 强抑制与固定增益策略（实现期对比调参参考）；③热路径零日志（已落 AC-27）。

### 缺陷②补充日志（2026-11-24 21:11:56~21:12:10 设备端，用户补充）

- `21:11:56.530 speech start (rms=1281)` → `21:11:58 sentence_start "拼的拼？"`：打断后语音**有一小段传上去**（识别成碎片），后续内容丢失——与「服务端 rms=0.0」现象拼合 ⇒ 上行帧持续在发（帧计数涨至 1150、`[MIC]` 统计 L 峰值全程活跃 6708~20232、`当前用L` 未切道）→ **排除 I2S RX 停摆与 mic_slot 切错**，**主案锁定 AEC 消光/切碎**：mic 原始信号响、AFE（消回声后）输出静音/碎片。
- AEC 消光直接从证：`21:12:05.360 barge-in 拦截（feed 超限丢旧，峰值=32768）`——audio_afe 消费跟不上（同日 wdt 曾抓到其卡 CPU 0 超 5s），feed 丢旧即 mic/参考错位；`21:12:06.730 校准 1512→1314（相关=0.39）`——弱相关改写持续扰动对齐（AC-25 修订/C 方案对口）。
- **句间停顿增益抖动（AC-26 新证据）**：`21:11:59.961 增益恢复 37.5dB` 发生在两句话之间 ~1.2s 的 Write 停顿（`kMicDuckHoldUs` 即判静默）→ 下一句回声以 37.5dB 顶格打进 mic（饱和 32768）→ AEC 输入过载。恢复窗 2000ms > 句间停顿，D 方案恢复窗天然覆盖此场景（判据=距播报结束，而非仅 Write 停顿）。
