# 20261122_music-afe-bargein — 音乐播放态打断升级：AFE 通路（唤醒词 + 直呼打断）

## 1. 需求来源（用户原话与裁定留痕）

> 放歌时无法打断（服务端日志：music_playback start → 聊天音乐泵启动）
> 使用唤醒词也不行
> （AI 给出 A=音乐 duck 缓解 / B=音乐态走 AFE 管线治本两方案）→ 用户裁定：**B**（2026-11-22）

## 2. 现状与根因（取证）

- 现状设计（20261111_music-wakeup F-2）：音乐态唯一打断出口 = **moe_wake 独立 WakeNet 命中唤醒词**；
- 真机取证（20261122）：音乐态检测门控/武装/时序全部正确（`DetectionEnabledFor` 含 `kMusicPlaying`，每次迁入开检测态 `SyncDetection(true)` 重武装），**问题在声学层**——moe_wake 走裸麦直喂 WakeNet（无 AEC），大音量音乐把麦克风打削波（`MIC 峰值=32768`），WakeNet 认不出唤醒词。这正是当时 U-3 登记的升级条件（"播放音量 duck 档与能量门控 / AFE 登记"）。

## 3. 方案（用户拍板 B，一次解决"唤醒打断失效"与"直呼打断"两个诉求）

音乐播放态自持一条 **AFE 打断监听通路**（`MusicPlaybackApp` 拥有，会话静默 C-3 不动）：

1. **采集**：独立采集任务（PSRAM 栈，读 codec 立体声 `[mic, ref]`，codec 输入引用计数与 xiaozhi 共享——F-18 既有机制）；参考通道 = 扬声器音乐输出（硬件回环），AEC 可消音乐回声。
2. **AFE 引擎**（复用 `app::AfeAudioEngine`，独立实例）：`AEC + vadnet VAD + wakenet` 三件套：
   - `wakenet_init=true`，wn9l 模型从 esp-sr 全局单例按名取用（boot 期已由板级 EspWakeWord 物化，`get_static_srmodels()` 零 IO 解析——20261122_vadnet-bargein §6 修订口径）；
   - vadnet VAD 起音（vadnet 内建 192ms 去抖）→ **直呼打断**（不喊唤醒词也能停歌）；
   - wakenet 命中 → **唤醒词打断**（大音量下仍可靠，AEC 后信号干净）。
3. **打断动作**（两来源同收敛）：本地投 `AppEventId::kMusicBargeIn`（app 域新事件）+ 经 WS 发 `{"type":"abort"}`（服务端 `abortHandle` 无条件停泵 `REASON_INTERRUPTED`，已核对）。状态机：`kMusicPlaying → 绑定判定 → kAiChatting`；AppManager 编排 `Pause(music)`（拆泵）+ `Start(xiaozhi)`（`StartChat("")` 空词 = listen auto，非唤醒入口，既有合法路径）。用户说话的尾音由服务端 ASR 接续，体感 = "说话打断音乐直接对话"。
4. **引擎装配的片内栈载体共享化**：`xiaozhi_app.cc` 的 `AfeInitCtx/AfeInitTaskEntry` 提炼为 `main/audio/afe_engine_boot.{h,cc}`（`AfeEngineBootSync`：xTaskCreate 直建片内栈短命任务同步装配，失败/超时降级），音乐应用复用——**红线不变**：PSRAM 栈任务调用链禁读 flash（vadnet/wakenet create 含 littlefs fopen）。
5. **moe_wake 独立检测不动**（wake AC-16 门控零增量）：音乐态双路并存（安静音乐下独立检测先命中亦收敛同一状态机；大音量下由 AFE wakenet 兜底）。v2 再评估合并。

## 4. 影响面

| SPEC / 组件 | 变更 |
| --- | --- |
| `specs/specs/music-playback/` | F-2 打断触发器从「唤醒词」扩为「唤醒词 ∪ VAD 人声起音」（经 AFE 通路）；打断时设备主动发 abort 停泵 |
| `main/audio/afe_audio_engine` | + wakenet 可选装载（wakenet_init/wakenet_model_name）+ `wake_cb_`（WAKENET_DETECTED 边沿） |
| `main/audio/afe_engine_boot`（新） | 片内栈同步装配载体（xiaozhi_app.cc 提炼共享） |
| `main/include/app_events.h` / `app_state_machine.cc` | + `kMusicBargeIn`：仅音乐态受理迁移（绑定判定对齐 WakeTargetState 运行态分支），其余态幂等空操作 |
| `main/music_playback/` | + 打断监听通路（采集任务 / 引擎生命周期随 Activate/Teardown 成对） |
| 服务端 | **零改动**（abort 停泵联动既有，20261111 已交付） |
| wake 门控 | **修改（实施期发现）**：音乐态移出独立检测集合（AC-16 状态表修订）——音乐态唤醒源从 moe_wake 独立检测切为 AFE wakenet。原因：I2S RX 不支持多消费者，独立检测与音乐打断通路并发读 codec 输入会互相取半速碎帧，必须单宿主；且裸麦路径大音量下本就致聋（本需求根因）。监听通路装配失败时音乐态无语音打断（日志明示），按键/触摸出口不受影响 |

## 5. 风险与验收

- 内存：wakenet 运行时（约 +16KiB 片内 / +300KiB PSRAM 量级）叠加 vadnet，音乐态水位以引擎「装配后内存」日志观测；OOM 由 Feed 有界化（丢旧）兜底。
- 误打断：音乐回声残留漏过 AEC → vadnet 误起音 → 误停歌；回归项（音量梯度测试）。
- 验收：① 大音量放歌喊「你好小智」→ 停歌进会话；② 大音量放歌直接说一句人话 → 停歌进会话；③ 安静/中音量下既有唤醒路径不受影响；④ 未绑定态 kMusicBargeIn → 绑定模式提示；⑤ QEMU e2e 既有音乐用例零回归。
