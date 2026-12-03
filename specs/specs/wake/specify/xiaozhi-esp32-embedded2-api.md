# 接口设计：xiaozhi-esp32-embedded2 子工程 · wake 组件（现状 · 实现符号单点真源）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

- 契约来源：本文件即 embedded2 侧唤醒链路接口契约与**全部实现符号**的定义处（`./spec.md` 与 `./integration-test.md` 只引用不定义；字段/枚举取值口径看 `data-model.md`，命令只看 `quickstart.md`）。
- 分层落位：见 `plan.md` §2/§3。本组件**无独立 `main/wake/` 目录**（2026-09-25 收编重构后整体移除，原 `WakeService` 并入应用主类、表现端口并入会话模块——历史路径判据一律以本表现路径为准）。
- 旧符号废止对照（**仅历史，不出现在 spec 正文**）：`main/wake/`、`app::WakeService`、`XiaozhiService` / `main/xiaozhi_service/`、`EmoteId` / `SetEmote(EmoteId)`、`App::PresentExpression`、应用域事件 `kEmoteChanged` / `EmoteChange`、冗余归一事件 `AppEventId::kWakeRequested` / `WakeRequest`、伪表情名 `clock`。现对应符号依次为：无独立目录（收编于 `App`/`XiaozhiApp`）、`app::XiaozhiApp` / `main/xiaozhi/`、`XiaozhiApp::ShowEmote(const char*)`、`App::PushServerEmotion(const char*)`、无（呈现不经总线）、无（已删）、`ReleaseEmote`（释放语义）。

## 1. 对外契约接口

### `framework::WakeDevice`（`components/framework/device/wake.h`，D11）  [覆盖 AC-1, AC-2, AC-3, AC-16, AC-18, AC-27]  [稳定性：契约不变 · 板级无关]
- 继承：`framework::Device`；`Base() override { return kWakeEventBase; }`
- 事件枚举：`enum EventId { kWakeWordDetected = 0 }`（载荷 `framework::WakeWordInfo`）
- 载荷：`struct WakeWordInfo { char word[16]; }`（定长、可平凡拷贝；`\0` 结尾）
- 能力查询：`virtual bool IsAvailable() const { return false; }`（无麦克风/无模型/初始化失败 ⇒ false）
- 开关：`virtual esp_err_t StartDetection()` / `StopDetection()`（基类默认 `return ESP_OK`；能力不可用时须为空操作且不报错）
- 产事件（仅板级实现调用）：`protected esp_err_t EmitWakeWord(const char* word)`——`std::strncpy(info.word, word, sizeof(info.word) - 1)` 后 `Emit(kWakeWordDetected, info)`（截断即 AC-23/UT-18 的护栏）
- 失败语义：本抽象不承载失败路径；初始化失败由板级实现置 `IsAvailable()=false`
- 变更记录：`20261020_wake` 迁移登记（REQ-1 真检测未落地 ⇒ 全仓 `EmitWakeWord` 调用点为 0，见 §4 偏差②附注）

### `framework::Board::GetWake()`（`components/framework/device/board.h:81`）  [覆盖 AC-3, AC-4, AC-16, AC-27]  [稳定性：契约不变]
- 签名：`virtual WakeDevice* GetWake() { return nullptr; }`（**未提供该能力的板即空指针**——第三类板零覆写即降级，AC-27 判据来源）
- 覆写点：`board_qemu/qemu_board.cc:88`（`return &wake_;`，类型 `board_qemu::QemuWakeDevice`）、`board_waveshare_amoled_175c/waveshare_amoled_175c_board.cc:80`（`return &wake_;`，类型 `board_ws175c::WaveshareWakeDevice`）；`components/board_moe/` **无 wake 实现文件、无覆写**
- 变更记录：`20261020_wake` 迁移登记

### 板级降级实现（一期两板同形态）  [覆盖 AC-2, AC-3]
| 板 | 类 | 文件 | tag | 行为 |
| --- | --- | --- | --- | --- |
| QEMU 虚拟板 | `board_qemu::QemuWakeDevice` | `components/board_qemu/qemu_wake.cc` + `include/qemu_devices.h:166-176` | `QemuWake` | `Init()` 打 `本板不具备本地语音唤醒能力，唤醒检测降级（IsAvailable=false）`；`Poll()` 空；`IsAvailable()` 恒 false；`Start/StopDetection()` 返回 `ESP_OK` 且不投事件 |
| Waveshare 1.75C | `board_ws175c::WaveshareWakeDevice` | `components/board_waveshare_amoled_175c/waveshare_wake.cc` + `include/waveshare_devices.h:175-182` | `Ws175cWake` | `Init()` 打 `本板本地语音唤醒能力尚未接入，唤醒检测降级（IsAvailable=false）`；其余同上 |
- 二期接入点（AC-18/UT-20）：在板级组件内闭环（依赖 / 模型 / 采样率 / PSRAM），据实返回 `IsAvailable()` 并在命中时调 `EmitWakeWord()`；**框架与应用层零改动**。

### 等效输入源（板级归一，REQ-4）  [覆盖 AC-5, AC-6, AC-23]
- 控制台命令 → 语义事件：`board_qemu/qemu_board.cc:36-48` `ConsoleCommandToEvent()`——字符串 `"wake"` ⇒ `framework::Board::kVoiceListening`（同表另有 `screen`/`power`/`skip`/`ok`/`prov`）；`:88` 经 `EmitInput()` 投 `(kBoardEventBase, kVoiceListening)`
- REPL 注册：`components/board_qemu/qemu_console_repl.cc:206-270`，`.command = "wake"` → `CmdInput` → 板级 trampoline（REPL 不反向依赖具体业务，属 qemu 组件偏差 D-2 口径）
- 应用事件枚举：`framework::Board::EventId { kVoiceListening, … }`
- 变更记录：`20261020_wake` 迁移登记

### `app::App` 唤醒入口侧（`main/application.{h,cc}`）  [覆盖 AC-5, AC-8, AC-16, AC-23, AC-24]  [稳定性：内部可变]
- `void App::OnEvent(base, id, payload)`（订阅整条总线）：
  - `:220-225` `(kWakeEventBase, kWakeWordDetected)` 分支 → `PayloadAs<framework::WakeWordInfo>` → `EmitWakeRequest(info->word)`
  - `:226-229` `(kBoardEventBase, kVoiceListening)` 分支 → `EmitWakeRequest(kDefaultWakeWord)`
  - `:236-256` 状态变化：`SyncDetection(DetectionEnabledFor(change->to))`（`:247`）→ `app_manager_.OnStateChange(from, to)`（`:251`）→ `SyncDigitalHumanForState(to)`（`:256`）（顺序为契约：管理器先完成前台切换）
- `void App::EmitWakeRequest(const char* word)`（`:312-319`，**收敛入口，两来源调用点唯一**）：空/不可得时落默认词 → `ESP_LOGI(kWakeTag, "wake request: %s", text)` → `xiaozhi_app_.SetPendingWakeWord(text)`。**体内无会话启动调用、无状态写**（AC-5/AC-24 判据；`EmitWakeRequest` 体内 `:316-317` 注释已写明"本类不再直接开会话"，而 `:217-219` 分支注释仍留"同步直调 StartChat"字样为**过期注释**，见 §4 偏差①附注）。
- `void App::SyncDetection(bool enable)`（`:321-333`）：`GetBoard()->GetWake()` 逐级判空，**空设备直接 `return`**（AC-3/AC-27 判据）；返回非 `ESP_OK` ⇒ `ESP_LOGW(kWakeTag, "detection 切换失败 (err=%d)")`；成功 ⇒ `ESP_LOGI(kWakeTag, "detection=%s", on|off)`
- `static bool App::DetectionEnabledFor(framework::MainState state)`（`:335-343`）：`kClock`/`kIdle`/`kSleepMode`/`kScreenOff` ⇒ 真；`kMusicPlaying`（音乐播放二级态，20261111_music-wakeup 新增成员，常量真源 `specs/specs/music-playback/specify/xiaozhi-esp32-embedded2-api.md` §1）⇒ 真（AC-29）；其余（会话/配网/绑定/启动/OTA/关机/故障）⇒ 假（AC-16 状态表真源，同表另见 `data-model.md` §3）
- 常量：`constexpr char kWakeTag[] = "wake"`（`:33`）、`constexpr char kDefaultWakeWord[] = "hi"`（`:35`）；include `device/wake.h`（`:9`，仅为取事件 id 常量）
- 变更记录：`20261020_wake` 迁移登记（入口语义由"同步直调会话启动"改为"登记 + 状态编排启停"，偏差①）；`20261111_music-wakeup` 增轮——`DetectionEnabledFor` 开检测集合新增音乐播放态成员（AC-29，符号真源 music-playback 设计份；唤醒方向判定 `WakeTargetState` 运行态分支天然覆盖新二级态、零修改）

### `app::AppStateMachine` 唤醒方向判定（`main/state/app_state_machine.cc`）  [覆盖 AC-6, AC-12, AC-14, AC-25]
- 匿名命名空间纯函数 `framework::MainState WakeTargetState(framework::MainState cur)`（`:24-40`，**两个唤醒来源共用的唯一实现**）：
  1. `kScreenOff` 或 `kSleepMode` ⇒ `kClock`（AC-14 先恢复可交互）
  2. `PrimaryStateOf(cur) == kRunning` ⇒ 先 `if (!Binding::IsBound()) return kDeviceBindingMode;`（AC-25，绑定前置判据真源在 xiaozhi-service AC-32），否则 `return kAiChatting`
  3. 其余（启动/配网/绑定/OTA 等非运行态）⇒ `return cur`（AC-12 不打断不迁移）
- 事件消费点：`NextState()` 内 `:130-133`（`kWakeEventBase::kWakeWordDetected`）与 `:135-141`（`kBoardEventBase::kVoiceListening`）两支同调 `WakeTargetState(GetMain())`
- 相关分支：`:113-118` `AppEventId::kWakeFailed`（运行态 ⇒ `kClock`，**现无生产者，死路径**，偏差②）；`:119-124` `kXiaozhiIdleTimeout`（`kAiChatting` ⇒ `kClock`，AC-26 回退路径）；`:126-131` `kBindOk`（绑定模式 ⇒ `RunningEntryState()`）
- 入口态：`RunningEntryState()`（`:49-59`）按 `main/include/boot_config.h` 常量 `kBootEntryAiChat = false` ⇒ `kClock`（会话不作开机入口）
- 迁移日志（AC-6 锚点）：`components/framework/state/state_machine.cc:107` `ESP_LOGI("state", "主轴状态变化 %s -> %s（一级 %s -> %s）", …)`，业务态名经 `AppStateMachine::StateName()` ⇒ `app::ToString`（`main/state/app_states.cc:10,15` ⇒ `"AiChatting"` / `"Clock"`）
- 变更记录：`20261020_wake` 迁移登记（旧判据字面 `state: kClock -> kAiChatting` 随框架日志改版失效，偏差⑥）

### `app::AppManager` 启停编排（`main/app/app_manager.cc`，契约归 app-manager 组件）  [覆盖 AC-24]
- `OnStateChange(from, to)` → 进入新应用 `next->Start()` / 回到上一应用 `next->Resume()` / 非应用态 `current_->Pause()`
- 会话应用的生命周期入口即唤醒后的**唯一**启动点：`XiaozhiApp::Start()` / `XiaozhiApp::Resume()`（见下）
- 变更记录：`20261020_wake` 迁移登记（wake 侧只登记交叉口径，启停判据真源 `specs/specs/app-manager/` 与 `specs/specs/xiaozhi-service/` F-7）

### `app::XiaozhiApp` 唤醒响应侧（`main/xiaozhi/`，旧 `XiaozhiService`/`main/xiaozhi_service/` 的现对应）  [覆盖 AC-7, AC-8, AC-9, AC-10, AC-11, AC-13, AC-19, AC-20, AC-23, AC-26]
- `esp_err_t Start()` / `Resume()`（`:613-634`）：`StartChat(pending_wake_word_)` 后 `pending_wake_word_.clear()`（AC-23 透传点、AC-24 唯一启动点）
- `void SetPendingWakeWord(const std::string&)`（`include/xiaozhi_app.h:86`）；成员 `std::string pending_wake_word_`（`:224`）
- `esp_err_t StartChat(const std::string& wake_word)`（`:334-424`）控制流（AC-5/9/13/8/19/20/25 的机制主体）：
  1. 绑定守卫：`if (!Binding::IsBound())` ⇒ `ESP_LOGW` + `PlayPrompt(PromptId::kNeedBinding)` + `return ESP_FAIL`（AC-25 双保险，判据真源 xiaozhi-service AC-33）
  2. `const bool is_wake = !wake_word.empty();`（非唤醒场景不反馈/不上报/不投失败事件，`include/xiaozhi_app.h:71`）
  3. 再唤醒打断：`if (is_wake && running_)` ⇒ `ESP_LOGI(kWakeTag, "abort (reason=wake_word)")` + `AbortSpeaking(AbortReason::kWakeWordDetected)`（AC-13）
  4. 本地即时反馈先行：`if (is_wake) GiveLocalAck();`（AC-8）
  5. C 轴三分支互斥（AC-9/AC-11/AC-20）：`kCloudUp` ⇒ `ReportToCloud(wake_word)` + `CancelRevertTimer()` + `ShowEmote("neutral")`（AC-19①）；`kCloudConnecting` ⇒ `GiveOfflineFeedback(OfflineKind::kConnecting)`、不改状态；`kCloudDown` ⇒ 先 `OpenSession()` 重协商，成功则窗口期反馈 + `pending_listen_=true`，失败（`else if (is_wake)`）则 `GiveOfflineFeedback(OfflineKind::kUnavailable)` + `running_=true` + `ResetIdleTimer()` + `return ESP_OK`（**不再调 `PostWakeFailed()`**，AC-11/AC-15/AC-26 现状口径）
  6. 交棒采集与监听：`SendStartListening(kAutoStop)`、`input_flush_.store(true)`、`codec_->StartInput(nullptr, nullptr)`、`ESP_LOGI(kTag, "start chat (running)")`
- `void StopChat()`（`:426-449`）：`ReleaseEmote()` + `CancelRevertTimer()` + `CloseSession()` + 清队列 + `"stop chat (stopped)"`
- `void OnEvent(...)`（`:463-481`）：`kCloudUp` 且 `running_ && pending_listen_` ⇒ 兑现 `OpenSession()` + `SendStartListening` + `ResetIdleTimer()` + `ShowEmote("neutral")`（AC-19② 第二兑现点）
- 表现端口（AC-8/10/11/19/21 锚点）：
  - `enum class PromptId { kAckIAmHere, kNetworkConnecting, kNetworkUnavailable, kNeedBinding }`（`include/xiaozhi_app.h:38-49`）+ `const char* ToString(PromptId)`（值：`i_am_here` / `network_connecting` / `network_unavailable` / `need_binding` / `unknown`）+ `void PlayPrompt(PromptId)` ⇒ `ESP_LOGI(kWakeTag, "prompt=%s", …)`（`xiaozhi_app.cc:74-76`；提示音本轮仍为日志占位兑现，REQ-21 非目标项）
  - `bool ShowEmote(const char* name)`（`:80-84`）⇒ `ESP_LOGI(kWakeTag, "emote=%s", name)` 后经 `main_app_->emote_view()->ShowEmote(name)`（**字符串表情名，无枚举**；旧 `EmoteId`/`SetEmote` 已删）
  - `void ReleaseEmote()` ⇒ `emote_view()->ReleaseEmote()`（AC-21③ / AC-26）
  - `void GiveLocalAck()`（`:548-551`）⇒ `ESP_LOGI(kWakeTag, "ack")` + `PlayPrompt(kAckIAmHere)`；`void GiveOfflineFeedback(OfflineKind)`（`:553-563`）⇒ 按 `kConnecting`/`kUnavailable` 播对应提示 + `ShowEmote("crying")` + `offline_emote_active_=true` + `StartRevertTimer()`；`void ReportToCloud(const std::string&)`（`:565-568`）⇒ `ESP_LOGI(kWakeTag, "send wake word detected: %s", …)` + `xiaozhi_.SendWakeWordDetected(word)`（**唤醒词上报的唯一业务调用点**，AC-7）
  - `void PostWakeFailed()`（`:570-574`）⇒ 投 `(kAppEventBase, AppEventId::kWakeFailed)`——**全仓无调用者**（仅声明 + 一处历史注释，AC-26/UT-13 死路径证据）
- 定时器（AC-10/AC-26）：`constexpr uint64_t kRevertDelayUs = 30ULL*1000*1000`（`:48`）；`StartRevertTimer()`（`:576-592`，`esp_timer` name `"wake_revert"`，`esp_timer_start_once`）；`CancelRevertTimer()`（`:594-599`，同时清 `offline_emote_active_`）；`RevertTimerCallback()`（`:601-609`，仅当仍在持有态才 `ReleaseEmote()`，注释口径"30 秒后释放画面，钟面由钟表应用自行恢复"）；`IdleTimerCb()`/`ResetIdleTimer()`（`:483-501`）：时长取 `main_app_->GetVoiceTimeoutMs()`（缺失回落 30000ms，消费 ota 组件下发字段，真源 `specs/specs/ota/` F-6/AC-16）⇒ `StopChat()` + 投 `kXiaozhiIdleTimeout`
- `MainState State() const` ⇒ `app::kAiChatting`（注册进 `AppManager` 的键）

### `app::EmoteView` 画面共用单一视图门面（`main/emote/`，REQ-21/22）  [覆盖 AC-21, AC-22]
- `bool ShowEmote(const char* name)`（`emote_view.cc:33-51`）：短临界内判 `drawing_`（帧绘制中 ⇒ `ESP_LOGW(kTag, "show %s 被拒：时钟帧绘制中，放弃该帧")` 并返回 false）否则置 `emote_active_` → **锁外** `app_->PushServerEmotion(name)` → `ESP_LOGI(kTag, "emote=%s (转发数字人)", name)`；tag `constexpr char kTag[] = "emote"`（`:19`）
- `void ReleaseEmote()`（`:53-65`）：`PushServerEmotion("neutral")` + `ESP_LOGI(kTag, "emote released (小猫回归 neutral)")`
- `bool BeginDraw()`（`:66-…`）：`emote_active_` 为真**或** `app_->HumanTakeover()` 为真 ⇒ 返回 false（AC-22④ 的全局抑制分支）；`EndDraw()` 清绘制标志
- 呈现不经总线：本目录**无** `EventBus::Subscribe` / `Post` 符号（AC-22③ 判据）
- 仍保留绘制原语转发 `Clear/Height/DrawTextCentered/DrawTextCenteredAt/Refresh`（钟表绘制所需——故旧 tasks 中"EmoteView 无 `DrawTextCentered` 残留"的判据与实际相悖，校正见 `review/review.md` 与台账）
- 转发目标 `app::App::PushServerEmotion(const char* name)`（`main/include/application.h:116-138`）：`server_emotion_resolve` → 进入数字人（`"on"`）→ `dh_takeover_on_activate` → 3s `emote_return` 定时器或取消 → `digital_human_.PlayByName(cmd)`；接管查询 `app::App::HumanTakeover()`（`:162`）——**呈现载体与全程接管判据真源在 `specs/specs/digital-human/` F-4 / AC-5 / AC-40**，本组件只登记 wake 侧调用与日志序列。

### 采集与音频（REQ-5"开关不得影响采集链路稳定性"的实现事实源）
- `framework::CodecDevice`（`components/framework/device/codec.h`）：`using AudioFrameCallback`（`:13`）、`InputSampleRate()`（`:40`）、`StartInput(cb)`（`:41`）、`StopInput()`（`:46`）、`StartOutput(...)`（`:50`）；会话侧在 `StartChat` 起采集、`StopChat` 停采集（虚拟板宿主侧采集常驻，历史 design D16）
- 变更记录：`20261020_wake` 迁移登记（旧 `design.md` §1 的采集接口章节按现签名对齐）

## 2. 跨接口流程（现状调用链）

### 2.1 唤醒进入会话（AC-5/6/23/24 主链）
```
(kWakeEventBase, kWakeWordDetected) 或 (kBoardEventBase, kVoiceListening)   ← 板级产事实/等效输入
   ├─ app::App::OnEvent ──► EmitWakeRequest(word) ──► 日志 "wake request: <词>" + XiaozhiApp::SetPendingWakeWord(<词>)
   └─ framework::StateMachine::PostEvent ──► AppStateMachine::NextState ──► WakeTargetState(cur)
                                              └─ 迁移成立 ⇒ 广播 kMainStateChanged（日志 "state: 主轴状态变化 Clock -> AiChatting（一级 Running -> Running）"）
                                                    └─ App::OnEvent(state) ─► SyncDetection(DetectionEnabledFor(to))   [关检测]
                                                                         ─► AppManager::OnStateChange ─► XiaozhiApp::Start()/Resume()
                                                                                                            └─ StartChat(pending_wake_word_)   ← 唯一启动点
```
- **顺序约束（契约级）**：唤醒入口只登记，**会话启动只发生在状态迁移之后的生命周期入口**——两处都启动即为双重触发（历史缺陷，偏差①的成因）。
- `App::OnEvent` 内 `AppManager::OnStateChange → SyncDigitalHumanForState` 的先后为既有契约（数字人须拿到正确的 current 前台应用）；`SyncDetection` 与编排的先后**按目标态检测位动态化**（20261112 修复轮 D-CHA-02）：进**关**检测态先 `SyncDetection(false)` 后编排（关唤醒采集先于会话启动，StartChat 随后自开编解码输入）；进**开**检测态先编排后 `SyncDetection(true)`（会话 Pause=StopChat 会 StopInput 关编解码输入，检测须在编排后重新打开——否则音乐态/睡眠态自会话进入时唤醒采集被压掉，真机真检测路径表现为播放中喊唤醒词无响应）。

### 2.2 唤醒响应分支（AC-8/9/11/19/20/26）
```
StartChat(wake_word)
  绑定未过 ─► 提示 need_binding + ESP_FAIL（不开会话、不上报）
  is_wake = (wake_word 非空)
  re-wake ─► "abort (reason=wake_word)" + AbortSpeaking
  is_wake ─► GiveLocalAck()                                   [本地反馈先行]
  C 轴：
    kCloudUp        ─► ReportToCloud(word) + CancelRevertTimer() + ShowEmote("neutral")
    kCloudConnecting ─► GiveOfflineFeedback(kConnecting)      [窗口期语义，不改状态]
    kCloudDown      ─► OpenSession() 重协商
                          成功 ─► GiveOfflineFeedback(kConnecting) + pending_listen_=true
                          失败 ─► GiveOfflineFeedback(kUnavailable) + running_=true + ResetIdleTimer() + return
  其余 ─► SendStartListening(kAutoStop) + codec_->StartInput(nullptr,nullptr) + "start chat (running)"
```
- 互斥断言：`GiveLocalAck` 与 `GiveOfflineFeedback` 分处不同条件；`ReportToCloud` 仅在就绪分支（AC-9）。
- `ShowEmote("neutral")` 的两个兑现点（就绪分支 + `kCloudUp` 兑现挂起监听）即 AC-19①②。

### 2.3 表情呈现与回退（AC-10/21/22/26）
```
GiveOfflineFeedback ─► ShowEmote("<name>") ─► EmoteView::ShowEmote ─► [锁外] App::PushServerEmotion ─► 数字人
30s（kRevertDelayUs）到点 ─► RevertTimerCallback ─► EmoteView::ReleaseEmote ─► PushServerEmotion("neutral") + "emote released …"
静默超时（GetVoiceTimeoutMs，缺省 30s）到点 ─► IdleTimerCb ─► StopChat()（内部 ReleaseEmote）+ 投 kXiaozhiIdleTimeout ─► 状态回 kClock
表情持有 / 数字人接管期间 ─► EmoteView::BeginDraw() == false（待机应用不抢画面）
```

## 3. 内部模块边界与现状说明（非对外契约）

- 唤醒语义**无独立模块目录**：入口与检测开关在应用主类，方向判定在状态机，响应与表现在会话模块，画面仲裁在共用视图门面——改动分布四处，回归须四处置位同时核对（quickstart §3~§5）。
- `XiaozhiApp::SendWakeWordDetected(word)`（`xiaozhi_app.cc:523-525`）为对外透传包装，**当前无调用者**；AC-7 的"业务调用点唯一"判据只计 `ReportToCloud` 内的 `xiaozhi_.SendWakeWordDetected`（协议层实现除外）。
- 头文件现状观察（不改码，仅登记）：`main/xiaozhi/include/xiaozhi_app.h` 中 `ToString(PromptId)` 声明重复两处（`:49` 与 `:52`）；无行为影响，随后续改动顺带清理。
- 可测性：本链路无 host 纯逻辑单测（见 plan.md §4 说明项）。

## 4. 偏差与对齐记录（20261020_wake 迁移轮，代码为事实源）

- **偏差①（关键，正向对齐）· 唤醒入口不再直接拉起会话**：旧 `AC-5` 把"收敛入口内同步直调 `StartChat`"写成判据（2026-09-25 D-wake-direct 轮口径）。现码 `App::EmitWakeRequest`（`application.cc:312-319`）只做日志 + `SetPendingWakeWord`，会话启动由 `WakeTargetState` 迁移 + `AppManager` 生命周期入口 `XiaozhiApp::Start()/Resume()` ⇒ `StartChat(pending_wake_word_)` 承担——**与 `specs/specs/xiaozhi-service/` F-7 / D15 / AC-19（"wake 模块无直接启动调用"）完全一致**。spec AC-5 判据改写为结果口径，新增 AC-23（唤醒词透传）与 AC-24（零直接装配）承载现状；AC 原号不改、不重开。
  - 静态核实（20261020_wake 迁移轮复跑）：`grep -n "StartChat" main/application.cc` 命中 2 处**均为注释**（`:32` kWakeTag 说明、`:219` 分支说明），**代码调用 0 处**；`grep -rn "kWakeRequested" main/ components/` 空、`WakeRequest` 去掉 `EmitWakeRequest` 后空。
  - 附注（**代码注释漂移，留待改码轮处理，本轮不动代码**）：`main/application.cc:217-219` 注释仍写"走同一收敛入口 EmitWakeRequest 同步直调 StartChat"、`:32` 注释仍把 `kWakeTag` 与 "StartChat / AC-5 / AC-16 判据" 绑定、`main/include/application.h:196-197` 声明处注释亦仍写"同步收敛直调 StartChat(word)"——均与实现不符（实现见 `:312-319`）。已列 tasks 未闭环节 V4。
- **偏差②· 离线不即时回退，失败事件出口无生产者**：旧 AC-11/AC-15/AC-20② 判据含"投 `kAppEventBase::kWakeFailed` ⇒ 状态回 `kClock`"。现码 `kCloudDown` 且重协商失败分支改为 `GiveOfflineFeedback(kUnavailable)` + `running_=true` + `ResetIdleTimer()` + `return ESP_OK`，注释明示"不再立即回退待机态（`PostWakeFailed`），否则会话界面仅闪现即被时钟皮肤覆盖"；`XiaozhiApp::PostWakeFailed()` 全仓**零调用者**（仅 `xiaozhi_app.h:119` 声明 + `xiaozhi_app.cc:381` 历史注释），状态机 `kWakeFailed` 分支（`app_state_machine.cc:113-118`）为不可达死路径。REQ-15 语义（可再次唤醒 + 必须有表现）经 30s 静默超时 / 用户退出路径继续成立——spec AC-11/AC-15/AC-20 判据按现状改写，新增 AC-26 承载回退路径与死路径事实。`include/xiaozhi_app.h:112` 的 `OfflineKind::kUnavailable` 注释仍写"提示并投 kWakeFailed 回待机"（**注释漂移**，同 V4）。是否恢复该出口属人工裁定，见 `checklist.md` DEC-3。
- **偏差③· 表情与提示符号换代**：旧 AC-19/AC-21/AC-22 锚点 `app::SetEmote(EmoteId::kNeutral)` / `EmoteView` 订阅事件 / `[emote] draw <name>` 文字绘制判据 / 伪表情名 `clock` 全部失效——现码 `ShowEmote(const char*)`（字符串表情名）+ `EmoteView` 转发 `App::PushServerEmotion` + 日志 `[wake] emote=<name>` / `[emote] emote=<name> (转发数字人)`；`EmoteId`、`SetEmote` 全仓 0 命中；"回退"语义由 `[wake] emote=clock` 改为 `ReleaseEmote` ⇒ `[emote] emote released (小猫回归 neutral)`。`PromptId` 增 `kNeedBinding`。spec 判据按现锚点改写，符号真源本文件 §1。
- **偏差④· 换板判据范围收窄**：旧 AC-4 判据"`main/` 全域扫描 `board_qemu|waveshare|BOARD_` 无输出"已不整体成立——控制台命令扩展装配面引入 `XIAOZHI_BOARD_QEMU_REPL` 与 `qemu_console_repl.h`（`main/application.cc:20-21,119-121`、`main/xiaozhi/*`、`main/digital_human/*`，属 qemu / board-moe 组件口径），与唤醒语义无关。AC-4 判据改为：**唤醒链路的状态判定与呈现实现零板型符号**（现码 `main/state/app_state_machine.cc`、`main/emote/emote_view.cc` 扫描 0 命中）+ 其余命中处逐处归属审查；并新增 AC-27（第三类板无 wake 设备 ⇒ `GetWake()` 空 ⇒ 应用层零分支即降级）作为 REQ-6/REQ-18 的换板零改动现状证据。
- **偏差⑤· 呈现层运行锚点不可观测**：旧 AC-21/V6 判据依赖呈现引擎进入日志（`EXPRESSION ENTER E%02u`）与"帧已送显被抑制"字面（`qemu.display: frame pushed`）。现码前者 0 命中（呈现层已随 digital-human V20 换代与 V20.5 显示通路下沉改造），后者在 `components/board_qemu/qemu_display.cc:325` **已被注释停用**。AC-21 运行判据改为可观测的转发日志序列，接管抑制以 `BeginDraw` 分支为静态判据；运行级维持"待用户侧/条件项"，**不伪造 PASS**。历史 VERIFY 记录（AC-21/AC-22 静态 PASS、V6 待用户侧）原样留档于 `review/review.md` 与台账。
- **偏差⑥· 状态迁移日志字面漂移**：旧 AC-6 判据字面 `state: kClock -> kAiChatting`；现格式 `state: 主轴状态变化 <前态> -> <后态>（一级 <一级前> -> <一级后>）`（tag `state`），业务态名为 `Clock` / `AiChatting`（不带 `k` 前缀）。锚点按现格式改写，判据语义（唤醒经状态机进入会话态）不变。
- **偏差⑦· 事件枚举序号**：`AppEventId` 现序 `kBindOk=0, kCloudUp, kCloudDown, kCloudConnecting, kWakeFailed(=4), kXiaozhiIdleTimeout, kBindStateSynced`（`main/include/app_events.h:32-38`）——`kWakeFailed` 序号由旧记载的 3 变 4；冗余归一事件 `kWakeRequested` 与 `kEmoteChanged` 已删（全仓 0 命中）。凡按序号写判据处一律改用名与语义。
- **偏差⑧· 能力查询无消费者**：`IsAvailable()` 契约在位（REQ-3 的"可查询结论"），但应用层不查询它——检测开关为**状态级**判定（`DetectionEnabledFor`），能力不可用靠"开关为空操作 + 设备取用为空早退"兑现。REQ-3 的降级语义成立、可查询结论属"有契约无消费"，如实登记（AC-3/AC-27 判据不依赖该查询）。二期真检测落地时须一并裁定是否引入消费点。
- **补录（20261020_wake）**：唤醒词透传（AC-23）、wake 侧零直接装配（AC-24）、绑定前置的 wake 侧可观测结果（AC-25，判据真源 xiaozhi-service）、离线停留与超时回退路径 + 失败出口死路径（AC-26）、第三类板零分支降级（AC-27）——五项均为"已落码但旧清单未在册"，原 AC-1~AC-22 编号与绑定关系全部保留。

## 5. 20261025_wake-model 增轮：本地唤醒模型出厂预置（REQ-23 / AC-28 符号真源）

- **加载链路（现码）**：`components/board_moe/moe_wake.cc:31-38` `Init()` → `EspWakeWord::Initialize(kModelPath)`（`components/wake_word/src/wake_net.cc:32-40`）：
  1. `esp_srmodel_init("/assets/wake_word")`——ESP 平台上按**分区标签** mmap（`model_path.c:510-536`），`"/assets/wake_word"` 非合法分区名恒失败（设计如此，非缺陷）；
  2. 回退：`fopen("/assets/wake_word")` 整读 → `srmodel_load(buffer)`（`model_path.c:118-175`，按 esp-sr `pack_model.py` 打包格式解析：model_num / model_name[32] / file_num / files[32]+start+len）。
  两者皆败 ⇒ `wake model not found` 告警 + `IsAvailable()=false` 降级（`moe_wake.cc:33`、`moe_devices.h:200` `kModelPath = "/assets/wake_word"`）。
- **出厂形态**：`main/assets/wake_word` = **单文件打包 srmodel 二进制**（esp-sr 官方 `model/movemodel.py -d1 <sdkconfig> -d2 <esp-sr组件> -d3 <输出>` 按 sdkconfig 启用模型打包，产出 `<输出>/srmodels/srmodels.bin`；本批 sdkconfig_moe 仅启用 `CONFIG_SR_WN_WN9L_NIHAOXIAOZHI_TTS3` → 打包含 `wn9l_nihaoxiaozhi_tts3` 一个模型，实测 292,609 B）。烤入 assets 沿用 asset-build 既有管线（工程根 CMakeLists `assets_img` target），零新增构建机制。
- **AC-28① 验证脚本判据**：host 端以 Python 按 `srmodel_load` 同构格式解析 `main/assets/wake_word`——首 4 字节 model_num==1；model_name 含 `wn9l_nihaoxiaozhi_tts3`；file 表含 `wn9_data`/`wn9_index`/`_MODEL_INFO_`；`_MODEL_INFO_` 内容首行含 `wakenet9l`。脚本一次性执行留痕于 `.loop-state.json`，不入仓。
- **AC-28② 验证判据**：`idf.py -B build_moe build` 退出码 0；构建日志 `assets partition @ 0x800000 (0x800000 bytes)`（分区扩容联动，见 board-moe REQ-17/AC-21；终值经构建实测三轮修正——app 分区 64KiB 对齐 + littlefs 4KiB block 元数据开销）且 `mkstorageimg` 生成 `build_moe/assets.bin` 无超限报错。
- **AC-28③ 运行锚点（用户侧）**：启动日志 `MODEL_LOADER: Successfully load srmodels`（回退路径成功）或 `esp_srmodel_init` 成功锚点；无 `wake model not found`；`MoeWake` 不再打印「本地语音唤醒模型不可用」。
- 偏差登记（无）：本增轮零代码改动——只落资源文件 + moe 分区扩容（跨组件 board-moe REQ-17）+ 文档同步。

## 6. 20261118_wakenet-switch 符号真源（唤醒词热更新装载 + MultiNet 移除）

- **framework 接口换代（`components/framework/device/wake.h`）**：删 `SetWakeCommand(const char*)` 虚接口（20261116_role-prompt 口径废止）；增 `virtual esp_err_t SetWakeWordModel(const char* model_name) { (void)model_name; return ESP_ERR_NOT_SUPPORTED; }`——缺省不支持（第三类板/无下载能力板自动降级，同 StartDetection 降级口径）；`EmitWakeWord`/`WakeWordInfo` 零改动。
- **wake_word 组件**：删 `multi_net.h`/`multi_net.cc`（CMakeLists 同步）；`EspWakeWord`（`wake_net.h/.cc`）增（**实现期取证补记：esp-sr 2.4.7 `esp_srmodel_deinit` 在 ESP_PLATFORM 下走 mmap_deinit、对 sdcard 列表（model_data=NULL）无条件解引用会崩——`PadSdcardListForDeinit` 按 mmap_deinit 期望形状补影子 model_data，使 deinit 干净释放并复位 `static_srmodels` 单例，qemu UT AC_31 重装载全链实证**）：
  - `bool SetModel(const char* model_root, const char* model_name)`——`std::lock_guard(mutex_)` 内销毁旧句柄（`wakenet_iface_->destroy(wakenet_data_)`）→ `esp_srmodel_deinit(wakenet_model_)`（owns 时）→ `esp_srmodel_init(model_root)` 重扫 → `esp_srmodel_filter(list, ESP_WN_PREFIX, model_name)` 精确匹配 → `esp_wn_handle_from_name` → `create(name, DET_MODE_95)`；失败 ⇒ 重扫取首个 WN 前缀模型（默认词）重装载并返回 false；成功记 `current_model_name_`（test-only getter `CurrentModelName()`）。
  - `IsAvailable()`/`Feed`/`Start`/`Stop`/`SampleRate` 语义零变更（chunksize/采样率动态取，跨模型自适应）。
- **sha256 选型偏差（实现期取证）**：IDF v6.0.2 vendored mbedtls 为 4.x（tf-psa-crypto 重构），legacy `mbedtls/sha256.h` 公共头已移除、三板 include 链不稳（首次构建实证 fatal error）——改用零依赖纯 C `main/ota/wake_sha256.{h,cc}`（FIPS 180-4；NIST/RFC 6234 标准向量由 host UT `test_AC_32_sha256_nist_vectors` 锁死）；属基础设施选型偏差，复杂度表登记，归因 I-4.4.1 技术事实发现非规范漏洞、不登记 feedback。
- **应用侧管理器（`main/ota/wake_model_update.{h,cc}`）**：`WakeModelUpdate`——`Init()`（自持 worker 任务：静态栈 12KB **片内**（写 littlefs 红线）、返回值检查、task registry 登记）；`ApplyWakeWord(const std::string& model, const std::string& text)`（入队，OTA/WS 两通道汇入）；`SetModelBase(const std::string& url)`（OTA 写入下载根）；worker 流程：`WakeModelNameValid`（纯函数：≤64 字符、`[a-z0-9_]`，防穿越）→ 本地 `/assets/wake_word/<model>` 在位（`_MODEL_INFO_` 存在）⇒ 免下载 → 否则 GET `<base>/<model>/manifest.json` → `ParseWakeModelManifest`（纯函数，固定 schema `{model, files:[{name,size,sha256}]}`，零依赖手写解析）→ 逐文件 GET 流式写 `<model>/<file>.part` → sha256（mbedtls）+size 对账 → `rename()` 落盘 → 板级 `SetWakeWordModel(model)`；任一步失败 ⇒ 删 `.part` 半成品、日志降级、不崩。
- **板级（三板同构）**：`qemu_wake.cc`/`moe_wake.cc`/`waveshare_wake.cc` 删 `EspMultiNet multinet_` 成员、`multinet_.Feed` 喂点、`OnCommandDetected→EmitWakeWord("bot_name")`、`SetWakeCommand` override、`kMultiNetModelPath` 常量、mn6 PSRAM 余量门；增 `SetWakeWordModel(const char* name)` override（`detector_.SetModel(kModelPath, name) ? ESP_OK : ESP_ERR_NOT_FOUND`）。
- **下发缝（应用层）**：`main/ota/ota_service.cc` 删 `bot_name`/`bot_name_pinyin` 解析与 `ApplyWakeCommand` 链，改解析 `wake_word`/`wake_word_text`/`wake_model_url` 三键（恒携带）→ `wake_model_update_->SetModelBase(url)` + `ApplyWakeWord(...)`；`main/xiaozhi/xiaozhi_app.cc` WS 订阅 `"bot_name"` → `"wake_word"`，handler 调 `ApplyWakeWord`（仅入队，接收任务不写盘）；删 `main/xiaozhi/include/bot_name_gate.h`。
- **assets**：`main/assets/wake_word/` 仅保留 `wn9l_nihaoxiaozhi_tts3/`（`mn6_cn/`、`fst/` 移除，释放 ≈3.6MB）；`main/assets/README.md` 同步。
- **日志锚点表真源**：`唤醒词模型切换: <name>`（切换成功）、`唤醒词模型下载完成: <name> (<n> 文件)`、`唤醒词模型下载失败, 保持当前词`、`唤醒词模型校验失败, 清理半成品`、`唤醒词模型不可用, 回退默认词`、`唤醒词模型名非法: <name>`；既有 `Wake word(<name>), freq: ...` 锚点沿用。
- **测试落点**：host `test/wake_model_gate/`（ctest：名称门控/manifest 解析/半成品路径纯函数 + AC-33 静态 grep 组）；qemu UT `components/board_qemu/test/test_wake.cc` 改写（删 `AC_21_*` MultiNet 用例 → 增默认装载锚点、默认词重装载、缺失模型 `ESP_ERR_NOT_FOUND` 降级、非法名拒绝）。

## 20261128_speaking-half-duplex-wake 播报态检测开关落点（已裁定冻结）
- `App::DetectionEnabledFor(framework::MainState state)` 开集合增「`kAiChatting` 中的 TTS 播报二级态」——`main/application.cc` 需在状态迁移的二级态变更处理中同步调用 `SyncDetection(true)`；其余会话子态（聆听/思考/绑定/配网/OTA/睡眠）仍关（AC-16 零改动）。
- `App::EmitWakeRequest` 播报期命中语义回退为与待机唤醒一致：`abort(wake_word_detected)` + 本地反馈 `GiveLocalAck` + `listen.detect` 上报 + 经状态机重走 `StartChat`（20261125 的「不重走/不反馈」barge-in 语义作废）。
- 可观测锚点：播报态迁移日志 `[wake] detection=on`、命中日志 `[wake] detected`。

## 20261203_wakeword-match-source 符号真源（唤醒上报文本持久化与映射）

- **NVS 键**：`wake_word_text`（String；framework `Storage::nvs()` 承载；空串不写、缺失/为空 ⇒ 未持久化态）。
- **写入口**：`app::WakeModelUpdate::RunOnce` 装载成功出口（`SwitchTo` 成功后）写 NVS＝服务端下发 `text`（OTA `wake_word_text` / WS `wake_word` 帧 `text` 同源）；失败回退分支不写。
- **读出口与解析**：`app::ResolveWakeReportText(persisted)`（header-only 纯逻辑，与 `WakeWordDisplayText` 同文件 `main/xiaozhi/include/wake_word_display.h`）——`persisted` 非空取之；否则回退默认词文本 `DefaultWakeWordText()`（"你好小智"，与服务端清单默认词一致）；esp-sr/等效输入源原始词值仅经 `WakeWordDisplayText` 做日志展示、不参与上报判定；`App::EmitWakeRequest` 上报与暂存统一取本函数产物（等效输入源按键/控制台 wake 同口径）。
- **测试落点**：host `test/xiaozhi/test_wake_word_report.cc`（ctest：持久化优先 / 映射兜底 / 默认词一致性 / 空串不持久化）；三板构建回归。
