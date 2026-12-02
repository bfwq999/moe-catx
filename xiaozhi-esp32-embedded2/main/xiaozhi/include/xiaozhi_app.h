#ifndef APP_XIAOZHI_XIAOZHI_APP_H_
#define APP_XIAOZHI_XIAOZHI_APP_H_

#include <memory>
#include <string>

#include "app_events.h"           // kAppEventBase / AppEventId（全局命名空间，须先于 namespace app）
#include "app_interface.h"        // app::Application
#include "event_bus.h"            // framework::Subscriber（订阅 kCloudUp）
#include "dh_voice_gate.h"        // 下行 talk 边沿门控（20261112_dh-lipsync-active，纯逻辑）
#include "tts_stop_gate.h"        // tts stop 幂等去重（20261124_self-echo-loop AC-166，纯逻辑）
#include "main_state.h"           // framework::MainState
#include "app_net_state.h"        // app::CloudState（C 轴真源，StartChat 三分支判定）
#include "app_device_context.h"   // app::DeviceCtx（取 C 轴 ctx_->net.cloud）
#include "device/codec.h"         // framework::CodecDevice（音频硬件抽象：采集 / 播放取用点，D16 直连）
#include "xiaozhi_protocol.h"     // app::XiaozhiProtocol（会话协议语义层，main/xiaozhi）
#include "device_report_policy.h"  // 设备事实上报节流/去重纯逻辑（moecat-home T22，host 可测）
#include "screen_brightness_feature.h"   // 屏幕亮度主应用功能（20261108 纠正分层：自管 MCP 工具 + 硬件生效）
#include "ambient_light.h"         // ambient_light 设备侧状态（20261106_split-device-settings）
#include "ambient_light_light.h"   // ambient_light 共存仲裁（批 B3：WS2812 下发单点）
#include <array>                  // 消息通道订阅 id 表（REQ-46）
#ifdef XIAOZHI_BOARD_QEMU_REPL
#include "xiaozhi_repl.h"         // app::XiaozhiRepl（小智应用 REPL 扩展，承载 say 命令；仅 qemu 板，specs/board-moe REQ-10）
#endif

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include "freertos/FreeRTOS.h"      // TaskHandle_t（音频采集/播放任务句柄）
#include "freertos/semphr.h"         // xSemaphoreCreateMutex / vSemaphoreDelete（播放互斥，替换 trivial 的 std::mutex）

#include "speech_vad.h"             // V10：说话语音活动检测（design §12.11 事件源前端）
#include "message_channel.h"        // framework::message::MessageChannel / IncomingMessage（REQ-46）
#include "barge_in_gate.h"          // app::ShouldTriggerBargeIn（播放期打断判定纯逻辑，F-18/T-20）
#include "idle_two_stage_gate.h"    // app::IdleStage/IdleFiredAction（静默表情回退两档续订纯逻辑，20261123_idle-emote-return）
#include "offline_prompt_gate.h"    // 离线提示纯逻辑门控（20261130_offline-wake-prompt AC-196~199）：Owner 占用 / 10s 超时常量
#include "opus_dec_lifecycle.h"     // 解码器生命周期并发安全纯逻辑（20261201_opus-dec-lifecycle AC-202）：会话解码同锁守卫
#ifdef XIAOZHI_AEC_CAPABLE
#include "afe_audio_engine.h"       // app::AfeAudioEngine（AFE AEC 回声消除 + VAD，F-18/T-21）
#endif

namespace app {

// ── 下行口型同步（lip-sync）调参汇总（20261025，方案 A）──
// 嘴型不再用固定序列，而由播放通路逐块 PCM 的 RMS 连续驱动 MouthShape 开合度，并经输出
// 延迟补偿与真实声音对齐（详见 data-model.md §6 下行源）。所有可调旋钮如下（多为板相关，
// 真机按 I2S/DAC 缓冲与播报音量微调）：
//   · kMouthLatencyMs（digital_human.h）    —— 输出延迟补偿：嘴在样本离开 DAC 时才开，消除恒定提前量。
//   · voice 行为 attack_ms / release_ms（theme.json）—— 嘴开 / 合的包络平滑时间。
//   · voice 行为 rms_min / rms_max（theme.json）——— RMS→开合度映射区间（静音→闭、满能量→全开）。
//   · kPlaybackVoicePeak（xiaozhi_app.cc）  —— 判"有声"的峰值门限（仅上升沿发 talk:start）。
//   · kDownlinkSilenceStopBlocks（xiaozhi_app.cc）—— 连续静音块去抖，避免词间短静音打断口型。
// 引擎级"时间对齐"由 test_rig_speech.cc::test_voice_alignment 锁定；device/preview 口径一致。

class App;        // 前向声明（取 GetVoiceTimeoutMs / emote_view 等派生取用点，避免循环依赖）
class EmoteView;  // 前向声明（ShowEmote / ReleaseEmote 经 main::App::emote_view() 取用，D-wake-view）

// ── 唤醒表现端口（design §2.3，收编重构 D-wake-absorb 后并入本模块）──
// 一期为**日志实现**（见 xiaozhi_app.cc）：音频解码与资源（播放 / 表情渲染 / 资源打包）
// 属表现层专项，落地后只需替换本端口实现，上层调用与验收判据不变。
// 日志沿用 [wake] 标记，AC-8 / AC-10 / AC-11 判据不变。
enum class PromptId {
    kAckIAmHere,          // 「我在」：本地即时反馈（REQ-9 / AC-8）
    kNetworkConnecting,   // 「正在连接网络」：窗口期提示（REQ-12 / AC-11）
    kNetworkUnavailable,  // 「网络不可用」：失效期提示（REQ-10 / AC-10）
    kNeedBinding,         // 「请先绑定才能使用小智」：绑定前置提示（REQ-30/D20）
};

// 播放提示音（一期：日志 [wake] prompt=<name>）。
void PlayPrompt(PromptId id);

// 名称映射（日志可读性用）。
const char* ToString(PromptId id);

// 名称映射（日志可读性用）。
const char* ToString(PromptId id);

// 小智应用（app-manager REQ-8）：合并原 XiaozhiService，直接承载会话协议装配、运行/停止
// 状态机、下行业务分发与唤醒响应。生命周期由 AppManager 经 Start/Stop/Pause/Resume 驱动：
//   - Start/Resume ⇒ StartChat（含上报唤醒词语义）；
//   - Stop/Pause ⇒ StopChat（后台暂停亦关会话，本期无"保留上下文"语义）；
//   - 内部空闲超时自行 Stop + 投 kXiaozhiIdleTimeout 迁回 kClock（REQ-5）。
class XiaozhiApp : public Application, public framework::Subscriber {
public:
    XiaozhiApp() = default;
    ~XiaozhiApp() override;

    // 装配：注入传输实现 + 注册收数分发；返回 ESP_OK 表示会话服务已就绪。
    // 同时创建空闲超时定时器并订阅应用事件域（kCloudUp / kCloudDown）。
    esp_err_t Init() override;

    // ── 运行/停止状态机（REQ-13 / REQ-16，design §8.1 / §2.6 合并设计）──
    // 开始对话运行态：带唤醒词（word 非空）= 真实唤醒，本地即时反馈 + 上报 + 按 C 轴三分支响应；
    // 无参（word 空）= 开机自动进入会话态，仅开运行态（就绪即开会话 / 未就绪挂起），
    // 不反馈、不上报、不投 kWakeFailed（REQ-8 非唤醒不误报）。
    esp_err_t StartChat(const std::string& wake_word = "");
    // 停止对话运行态：置 stopped；关会话（保留传输层连接、不发 goodbye）+ 关监听 + 关采集。
    void StopChat();
    // 运行态判定（停止态下禁止发送音频 / 发起监听，与协议层 IsAudioChannelOpened 双保险）。
    bool running() const { return running_; }

    // ── 应用生命周期（app-manager）──
    esp_err_t Start() override;   // ⇒ StartChat(pending_wake_word_)
    esp_err_t Stop() override;    // ⇒ StopChat()
    esp_err_t Pause() override;   // ⇒ StopChat()
    esp_err_t Resume() override;  // ⇒ StartChat(pending_wake_word_)
    framework::MainState State() const override;

    // 暂存唤醒词：由 app::App 在收到唤醒事件时设置，Start/Resume 时随会话上报（REQ-8）。
    void SetPendingWakeWord(const std::string& word) { pending_wake_word_ = word; }

    // framework::Subscriber：消费应用事件域（kCloudUp 兑现挂起监听 + 预取 MCP；
    // kCloudDown 作废挂起监听）。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

    // 用户说话文本（say 命令，REQ-9）：未运行态自动进入运行态（开会话挂起或就绪）；
    // 会话通道未就绪（协商中 / 离线）返回 false，由调用方给出明确失败提示。文本按 UTF-8 原样上行。
    bool SendUserText(const std::string& text);

    // ── V21：语音活动事件出口（20261020_listen-on-uplink 起按来源拆分，不再合流）──
    // 呈现层须能分辨"谁在说话"，故两源各走独立出口：
    //   ① 上行（用户说话）：采集帧 RMS 经 speech_vad 包络 + 滞回判定 ⇒ 上行出口 ⇒ 数字人聆听；
    //   ② 下行（服务端播报）：播放任务按实际写入播放通路的 PCM 峰值判定 ⇒ 下行出口 ⇒ 数字人口型。
    //   播报消息（tts start/stop）不参与呈现驱动，只做播放通路门控与上行抑制。
    // 跃变时回调（true=开始 / false=结束），会话结束与停止态补发一次 false 防悬挂。
    // 选型说明：经进程内 listener 直连（而非 esp_event 总线）——热路径每帧判定、仅跃变
    // 回调，避免总线载荷拷贝与额外延迟。
    using SpeechListener = std::function<void(bool speaking)>;
    void SetUplinkSpeechListener(SpeechListener cb) { uplink_speech_listener_ = std::move(cb); }
    void SetDownlinkSpeechListener(SpeechListener cb) { downlink_speech_listener_ = std::move(cb); }

    // V21（口型同步）：下行每播放块的音频能量（RMS + 块时长）回调节点。由 app::App 装配到
    // 数字人 OnDownlinkAudio，经输出延迟补偿后驱动 voice 行为的连续开合。
    using AudioEnergyListener = std::function<void(float rms, uint32_t dt_ms)>;
    void SetDownlinkAudioListener(AudioEnergyListener cb) { downlink_audio_listener_ = std::move(cb); }

    // 公有 MCP 消息发送封装（sleep T-12 / embedded2-api §1.6）：供其它应用经本会话的 MCP
    // 通路上行（如睡眠状态上报 notifications/sleep-state-changed）。会话未建时由协议层丢弃，
    // 调用方不感知（与上行音频同纪律）。
    void SendMcpMessage(const std::string& payload);

    // F-17（emoji-ambient-link）：表情呈现落点的灯色联动出口，经共存仲裁器下发。
    // 由 app::App::PushServerEmotion 直接调用（XiaozhiApp 不继承 app::App，非覆写）。
    void OnEmotionColorPushed(const char* emotion_name);

private:
    // 离线反馈种类（区分窗口期与失效期，REQ-12 / AC-11）。
    enum class OfflineKind {
        kConnecting,   // C1 连接中（窗口期）：提示但不迁移状态
        kUnavailable,  // C0 不可用（失效期）：提示并投 kWakeFailed 回待机
    };

    // ── 唤醒响应（合并设计，原 WakeService 业务判定上提，design §2.6）──
    void GiveLocalAck();                              // 本地即时反馈（REQ-9 / AC-8）
    void GiveOfflineFeedback(OfflineKind kind);        // 离线兜底（REQ-10 / REQ-11 / REQ-12）
    // 20261130_offline-wake-prompt（AC-196~199）：离线失效分支的本地 Opus 播报。
    // 只由 GiveOfflineFeedback(kUnavailable) 触发；播报结束装载 10s 回钟表定时器。
    void StartOfflineHint();                            // 启动本地播报（一次性任务 + 独立解码器）
    void CancelOfflineHint();                           // 停播 + 取消回钟表定时器（退出/TTS 抢占）
    static void OfflineHintTaskCb(void* arg);           // 播报任务入口（PSRAM 充裕栈）
    void OfflineHintTask();                             // 播报任务体（逐帧解码 → DeliverPcm）
    static void OfflineReturnTimerCb(void* arg);        // 10s 到点 → StopChat + 投 kXiaozhiIdleTimeout
    void ArmOfflineReturn();                            // 播报结束后装载回钟表定时器（含失败降级）
    void ReportToCloud(const std::string& word);        // 云端上报（REQ-8）
    void PostWakeFailed();                              // 投 kWakeFailed 回待机（REQ-15）
    void StartRevertTimer();                            // 暂态表情回退开始（REQ-10）
    void CancelRevertTimer();                           // 暂态表情回退取消
    static void RevertTimerCallback(void* arg);

    // ── 表情呈现（REQ-21 修订，D-wake-view：应用内部动作，直接经共用视图渲染）──
    // 表情上屏：保留 [wake] emote=<name> 日志判据，随后经共用视图门面绘制并持有画面；
    // 无板 / 无屏 / 被时钟帧占用时降级（返回 false），不阻断会话逻辑。
    bool ShowEmote(const char* name);
    // 释放画面（原伪表情 "clock" 废除，回退语义 = 释放视图，REQ-22）：交还钟表应用恢复钟面。
    void ReleaseEmote();

    // 空闲定时器回调（REQ-15 / REQ-22 + 20261123_idle-emote-return）：单定时器两档分流——
    // 表情档到点 → 回倾听基线 LISTENING（不退出会话）并续订退出档；退出档到点 → 既有
    // StopChat + 投 kXiaozhiIdleTimeout（原语义零变更）。
    static void IdleTimerCb(void* arg);
    // 复位空闲计时（每次活跃对话活动调用；同时把表情回退状态清零回表情档，AC-154）。
    void ResetIdleTimer();
    // MCP 工具声明占位载荷（REQ-19，本地注册表缺位，本期返回空列表）。
    // 注：改造后只返回 **payload**（业务载荷），type / session_id 由消息通道封装（REQ-45）。
    std::string GetMcpToolsPayload() const;

    // ── 设备事实上报（moecat-home · embedded2-api §1.1~§1.5，任务 T22）──
    // 装配：xiaozhi_app 只做「事件 → 判定（纯逻辑单点）→ 发送」；节流/去重逻辑在
    // device_report_policy（host 单测），本类不承载判定算法。
    // PMU 事件（kPmuEventBase：kBatt / kChargerIn / kChargerOut）→ device_state 判定。
    void OnPmuEvent(int32_t id, const void* payload);
    // 板级互动语义事件（kBoardEventBase 互动扩展位）→ device_event（120ms 同类去重）。
    void OnBoardInteractEvent(int32_t id);
    // 云端就绪既有判定（复用 StartChat 上报分支口径）：C 轴 kCloudUp = 链路可上行。
    bool CloudReady() const;
    // 毫秒时刻（esp_timer 单调时钟，ms）：节流 / 去重时间基准。
    static uint64_t NowMs();

    // ── 下行业务消息：按 type 订阅（REQ-46，替代原单一 JSON 回调全量分发）──
    // 每个订阅回调先复位空闲计时（等价原 OnIncomingJsonImpl 开头的全量复位，REQ-15）；
    // 字段提取经既有 json_has_kv / emotion_field / xiaozhi_theme_field 按 key 查找 —— 双模 payload
    // （新格式业务对象 / 旧格式整条透传）下取值等价，提取代码无需改动。
    void OnLlmMessage(const framework::message::IncomingMessage& msg);      // llm：emotion
    void OnEmoteMessage(const framework::message::IncomingMessage& msg);    // emote：主动切表情
    void OnXiaozhiThemeMessage(const framework::message::IncomingMessage& msg);  // xiaozhi 通道：数字人主题包下发
    void OnTtsMessage(const framework::message::IncomingMessage& msg);      // tts：播放开关
    void OnSttMessage(const framework::message::IncomingMessage& msg);      // stt
    void OnMcpMessage(const framework::message::IncomingMessage& msg);      // mcp
    void OnListenMessage(const framework::message::IncomingMessage& msg);   // listen：下行（服务端结束会话/切 idle）
    void OnWakeWordMessage(const framework::message::IncomingMessage& msg);  // wake_word：唤醒词热更新帧（20261118_wakenet-switch AC-135）
    void RegisterMcpTools();   // 注册本地 MCP 工具（self.ping 等示例；具体业务工具由各模块后续注册）
    void RestoreNumericSettings();  // 开机整组恢复数值设置（20261106_split-device-settings：亮度/氛围灯；音量随 EnsureCodec）

    // ── 氛围灯硬件下发共存仲裁（20261106_split-device-settings 批 B3，DEC-5/DEC-6）──
    // 仲裁单点在 ambient_light_ctrl_（两维度模型：亮灭由 chat 激活态决定，氛围灯只定亮度幅值）；
    // 全部下发路径经 light_mutex_ 串行化（单写入者，IP-2 断言⑤的生产对应）。
    // 写入成功后返回四态结果（供回执标注：applied/not-lit/no-lamp/failed，均不判写入失败）。
    ambient_light::LightOutcome PushAmbientAfterWrite(const ambient_light::Rgb& v);
    // 主轴状态切换（kMainStateChanged）：亮灭维度口径（切出灭灯 / 进会话补发表情色）；板级就绪后补启动下发（幂等）。
    void OnMainStateChanged(framework::MainState to);
    // 启动恢复（C-2 启动恢复链）：板级就绪后恢复数值与亮度幅值（不亮灯）；未就绪则等下一次状态事件。
    void EnsureAmbientBootPush();
    // 注册 / 注销上述订阅（Init / 析构调用）。
    void SubscribeDownlinkMessages();
    void UnsubscribeDownlinkMessages();

    // ── 会话出口转发（唤醒链路复用既有能力，不新增协议 / 不改服务端）──
    bool IsSessionReady() const;
    bool OpenSession();
    void CloseSession();                              // 关会话（保留传输层连接，不发 goodbye）
    void SendWakeWordDetected(const std::string& word);
    void AbortSpeaking(AbortReason reason);
    // 音频上行转发（REQ-17）：仅运行态可发。reset_idle=true 时才复位空闲计时（用户说话视为活跃）；
    // 仅当本帧被语音活动判定判为"说话"才应传 true——判定与呈现 VAD 同口径（speech_vad RMS 包络
    // 滞回，design §3.12 D-CHA-04；20261124 真机缺陷修复轮废弃 QEMU 标定的单帧峰值>500 阈值，
    // moe 真机底噪曾致 has_voice 恒真、空闲计时每帧复位、10s/30s 两档永不触发，REQ-22 口径升级）。
    bool SendAudio(std::unique_ptr<AudioStreamPacket> packet, bool reset_idle = true);
    // SendMcpMessage 已提为公有（sleep T-12：睡眠状态上报出口），声明见上方 public 段。

    // ── 音频编解码与任务（D19/REQ-28/REQ-29）──
    // 懒加载音频链路（修复顺序缺陷）：Init 经 framework::App::Init 步③调用时板级尚未就绪，
    // GetBoard() 为 nullptr，故 codec / OPUS 不在 Init 取用，改在此处按需补取并打开。
    // EnsureCodec() 仅补取 codec（轻量，任意任务栈可安全调用）；EnsureAudioReady() 额外打开
    // OPUS 重库（esp_opus_enc/dec_open 栈开销大），必须在音频采集/播放任务的充裕栈内调用，
    // 切勿在小栈的事件/网络回调任务中调用，否则撑爆栈破坏 TCB 致调度器 panic（LoadProhibited）。
    void EnsureCodec();
    void EnsureAudioReady();
    bool OpenAudioCodec();                                       // 打开 OPUS 编解码器（Init）
    void CloseAudioCodec();                                      // 关闭并停任务（析构）
    void ReopenDecoder(int sample_rate, int frame_duration_ms);  // 按协商参数重建解码器
    void EnqueueDownlinkPacket(std::unique_ptr<AudioStreamPacket> packet);  // 下行回调（轻量）：原始包入队
    void DecodePacketToPlayback(std::unique_ptr<AudioStreamPacket> packet);  // 解码 + 入播放队列（仅音频任务栈内调用）
    static void AudioInputTaskCb(void* arg);                     // 采集任务入口
    static void AudioOutputTaskCb(void* arg);                    // 播放任务入口
    static void OpusCodecTaskCb(void* arg);                      // 上行编码任务入口
    void AudioInputTask();                                        // 采集任务体（只采集 + 入队）
    void AudioOutputTask();                                       // 播放任务体
    // 真在播音频状态翻转（20261128/AC-170~173）：统一维护 playing_ 并在边沿开关板级 wake
    // 检测（播报期开、其余关），避免多处 playing_.store 漏掉 wake 联动。
    void SetPlaying(bool playing);
    void OpusCodecTask();                                         // 上行编码任务体（prio 2，不绑核）
    void EnqueueUplinkFrame(const std::vector<int16_t>& pcm);     // 成帧 PCM 入队（轻量，采集任务上下文）
    // 上行帧后处理（F-18/T-23）：增益限幅 → 软件VAD → Opus 编码 → 上行发送。
    // 在 opus_codec 任务上下文执行；AFE 路径与单声道降级路径共用，保证行为一致。
    void ProcessUplinkFrame(const std::vector<int16_t>& pcm);
#ifdef XIAOZHI_AEC_CAPABLE
    // AFE 初始化（采集任务上下文，首次进入采集循环时调用）：按 codec 自报的通道数与
    // 参考通道能力建 AFE 实例；失败则降级为单声道路径（不阻断主链路，AC-103）。
    void InitAfeEngine();
#endif

    XiaozhiProtocol xiaozhi_;
    App* main_app_ = nullptr;            // 只借用，不持有（实际指向 app::App）
    app::DeviceCtx* ctx_ = nullptr;     // C 轴真源（StartChat 三分支判定，design §2.6）
#ifdef XIAOZHI_BOARD_QEMU_REPL
    std::unique_ptr<XiaozhiRepl> repl_; // 小智应用 REPL 扩展（承载 say 命令，board 用 qemu 时挂载）
#endif
    framework::CodecDevice* codec_ = nullptr;  // 板级音频编解码（采集 / 播放取用点，D16 直连）

    // ── 音频编解码与采集/播放任务（D19/REQ-28/REQ-29：打通上下行，补全 D16④）──
    void* opus_encoder_ = nullptr;     // OPUS 编码句柄（esp_audio_codec，void* 风格）
    // OPUS 解码句柄收敛进同锁守卫（20261201_opus-dec-lifecycle）：close-重建（ReopenDecoder/
    // OpenAudioCodec，AudioInput/AudioOutput 两任务都可能触发）与 decode（AudioOutputTask）经
    // 同一把静态互斥串行，杜绝"检查时非空、调用前被他人 close 置空"的 handle(0) TOCTOU。
    app::opus_dec_lifecycle::SessionDecoderGuard session_decoder_guard_;
    int encoder_frame_size_ = 0;       // 编码输入 PCM 字节数（= 960×2）
    int encoder_outbuf_size_ = 0;      // 编码输出缓冲字节数
    int decoder_sample_rate_ = 16000;
    int decoder_frame_ms_ = 60;
    int decoder_frame_size_ = 960;     // 解码输出 PCM 样本数（每通道）
    bool audio_tasks_running_ = false;
    TaskHandle_t input_task_ = nullptr;
    TaskHandle_t output_task_ = nullptr;
    TaskHandle_t opus_task_ = nullptr;
    std::atomic<bool> input_task_exited_{true};
    std::atomic<bool> output_task_exited_{true};
    std::atomic<bool> opus_task_exited_{true};
    // 待编码 PCM 队列：采集任务只入队，SILK/Opus 编码由独立低优先级任务消费，避免
    // 重计算霸占采集任务所属 core 0 饿死 IDLE0 / 抢占播放（对齐老工程 opus_codec 模式）。
    static constexpr size_t kUplinkPcmQueueMax = 8;  // 8 帧 ≈ 480ms 积压上限
    std::deque<std::vector<int16_t>> uplink_pcm_queue_;
    SemaphoreHandle_t uplink_pcm_mutex_ = nullptr;
    SemaphoreHandle_t playback_mutex_ = nullptr;  // FreeRTOS 互斥（非递归，等价于 std::mutex）；显式初始化，
                                                 // 规避 ESP 下 std::mutex 默认构造 trivial、依赖内存残留判定句柄导致 QEMU/UT 崩溃
    std::deque<std::vector<int16_t>> playback_queue_;                  // 已解码 PCM，待播放
    std::deque<std::unique_ptr<AudioStreamPacket>> decode_queue_;      // 原始 OPUS 包，待音频任务解码
    uint32_t audio_frame_ts_ = 0;      // 上行帧时间戳（60ms/帧递增）
    // 进入会话时排空宿主 REC 积压标志：QEMU 侧宿主采集常驻（不随会话启停），会话开始前
    // 的录音会堆在 REC ring 里，上行这些"过去的音频"会让服务端先听到一段历史噪声。
    // 由 StartChat 置位、AudioInputTask 消费（跨任务，故用 atomic）。
    std::atomic<bool> input_flush_{false};
    // 上行诊断计数（F-18/T-23 随上行帧后处理抽出为独立方法，故提升为成员）：
    // 上行帧数（每 50 帧打一次诊断）与近 50 帧原始 PCM 峰值（确认麦克风信号是否真到上行链路）。
    uint32_t uplink_frames_ = 0;
    int batch_peak_ = 0;
#ifdef XIAOZHI_AEC_CAPABLE
    // 上行帧长（60ms）与 AFE 输出帧队列上限（5 帧 ≈ 300ms 缓冲）。
    static constexpr int kUplinkFrameMs = 60;
    static constexpr size_t kAfeFrameQueueMax = 5;
    // ── AFE 声学前端（20261128 回退后：仅思考期喂数，播报期停喂）──
    // 采集 → AFE 消回声 → 60ms 单声道帧入队 → 采集任务取帧编码上行（仅思考期）；
    // 播报期上行抑制（AC-170）、唤醒改走板级裸麦 wake（AC-172）。
    std::unique_ptr<app::AfeAudioEngine> afe_engine_;   // AFE 实例（AEC + VAD）
    std::deque<std::vector<int16_t>> afe_frame_queue_;  // 待编码的 AFE 输出帧（60ms 单声道）
    SemaphoreHandle_t afe_mutex_ = nullptr;             // afe_frame_queue_ 互斥（显式初始化）
    // 近批 mic 通道削波统计（资产保留，20261122_echo-clipping）：与 batch_peak_ 同批。
    int batch_clipped_ = 0;
    int batch_mic_samples_ = 0;
#endif
    // 服务端正在播报标志（tts start/stop 切换）：QEMU 无 AEC，播报期间虚拟麦克风会拾到扬声器
    // 回声并削波到 32768，上行回声会导致服务端自打断/误识别。故播报期间暂停上行（跨任务，用 atomic）。
    std::atomic<bool> speaking_{false};
    // 真在播音频标志（仅当 AudioOutputTask 实际向下行通路写出 PCM 时置位，随静默去抖清零）：
    // 与 speaking_（tts start 即置位、含 LLM 思考期静音窗口）不同，playing_ 不含"正在思考但没出声"
    // 的窗口，使半双工板在 LLM 思考期（静音、无回声）也能上行，从而支持"大模型未返回前用户再输入"
    // 打断在途 LLM（20261114 新需求）。上行门控据此经 ShouldSuppressUplink 决策。
    std::atomic<bool> playing_{false};
    // 下行 talk 边沿门控（design §12.11 / §15）：把有声块、静音块、队列空三类输入统一成带
    // 去抖的 start/stop 事件。队列瞬空是实时节流下发常态，不可一空即停嘴——voice 行为被
    // 反复停用会让 rig 跳过开合映射、嘴完全不动（20261112_dh-lipsync-active）。仅本任务读写。
    DhVoiceGate voice_gate_{};
    bool output_started_ = false;      // 下行输出通路是否已开启（去重：避免每 60ms 重复 esp_codec_dev_open）
    // 20261124_self-echo-loop（AC-166 / DEC-4）：tts stop 幂等去重——服务端一轮双发 stop
    // 时第二次起跳过 StopOutput/kRelisten（消 codec 启停瞬态）；abort 路径不动本状态，
    // abort 后首个 stop 仍完整执行恢复动作。
    app::TtsStopDedup tts_stop_dedup_{};
    std::atomic<int> dropped_decode_packets_{0};  // 待解码队列积压超限而丢弃的 OPUS 包数累计（诊断：解码/网络失衡）
    std::atomic<int> dropped_blocks_{0};  // 下行因播放 ring 满而**真正丢弃**的块数累计（积压超限才丢弃；诊断：宿主未消费）
    std::atomic<int> stall_blocks_{0};     // 下行音频"待播积压未写出"的周期告警计数（区分于真正丢弃：此时音频仍在队列、ring 恢复即续播）
    long long total_playout_samples_ = 0;  // 下行累计写出样本（诊断：验证"音频确已交付输出通路"，UT-22）

    // ── 诊断埋点：轮流式交互的分段时间锚（esp_timer 微秒；0=未记录，tts stop 时复位）──
    // 定位"聊天反应慢"：本地说完→收到TTS首帧 / start chat→首帧上行 / 下行首包→实际写出
    int64_t diag_voice_stop_us_ = 0;         // 本地软件 VAD 判定"说完"时刻（端到端响应延迟起点）
    int64_t diag_uplink_start_us_ = 0;       // start chat 时刻（上行链路起点）
    bool diag_uplink_first_logged_ = false;  // "start chat→首帧上行发出"已打印（每轮一次）
    int64_t diag_first_downlink_us_ = 0;     // 本轮首个下行音频包入队时刻
    bool diag_first_write_logged_ = false;   // "下行首包入队→实际写出"已打印（每轮一次）

    bool running_ = false;             // 运行态（REQ-13）
    bool pending_listen_ = false;      // 会话未就绪时挂起的「开始监听」请求（避免竞态，REQ-13）
    bool volume_restored_ = false;     // 缓存音量是否已应用到 codec（避免每次 EnsureCodec 重复 SetVolume）
    // 开机在片内栈读回的持久化音量，供 EnsureCodec() 纯内存应用；缺省回落默认音量。
    // 音频任务是 PSRAM 栈，其调用链上不得读 NVS（关 cache 断言），故 NVS 读前置到 RestoreNumericSettings()。
    int32_t restored_volume_ = framework::CodecDevice::kDefaultVolume;

    // ── 设备数值设置（20261106_split-device-settings 批 1：三数值各自独立状态与专属键）──
    std::unique_ptr<screen_brightness::Feature> brightness_feature_;  // 屏幕亮度主应用功能（自管工具+硬件，20261108 纠正分层）
    ambient_light::AmbientLightSetting ambient_light_setting_;     // 氛围灯设备侧状态（唯一）
    bool numeric_settings_restored_ = false;  // 亮度/氛围灯开机恢复一次（存储 Init 后调用）

    // ── 氛围灯硬件下发（批 B3）：仲裁单点 + 下发缝 + 串行化互斥 ──
    // 仲裁/缝在 Init 创建（板级未就绪时 sink 惰性取 lamp 恒 nullptr ⇒ kNoLamp 降级不阻断）。
    std::unique_ptr<ambient_light::AmbientLightSink> lamp_sink_;             // 下发缝（借用 LampDevice）
    std::unique_ptr<ambient_light::AmbientLightController> ambient_light_ctrl_;  // 共存仲裁单点
    SemaphoreHandle_t light_mutex_ = nullptr;  // 下发串行化互斥（单写入者，IP-2⑤ 生产对应）
    bool ambient_boot_pushed_ = false;         // 启动恢复补发一次标记（板级就绪后幂等触发）
    esp_timer_handle_t idle_timer_ = nullptr;  // 空闲计时（REQ-15；20261123_idle-emote-return 起为两档续订单定时器）
    app::IdleStage idle_stage_ = app::IdleStage::kEmote;  // 当前装载档位（表情档 / 退出档，到点分流依据）
    bool idle_emote_fired_ = false;  // 表情档是否已触发（触发后置位续订退出档；活跃活动复位清零，AC-154/152）
    esp_timer_handle_t revert_timer_ = nullptr;  // 暂态表情回退定时器（REQ-10，合并迁入）
    bool offline_emote_active_ = false;  // 当前是否处于离线暂态表情（回退判定）

    // ── 20261130_offline-wake-prompt：离线本地播报（AC-196~199）──
    // 独立解码器/一次性任务：不与会话解码器 / AudioOutputTask 共用，规避并发 UAF。
    // 解码句柄收敛在 OfflineHintTask 任务栈内（20261201_opus-dec-lifecycle）：不再以可跨任务
    // 写的成员共享——旧任务收尾 close + 新任务 open 的竞态即 handle(0) 根因之一（AC-202②）。
    TaskHandle_t offline_hint_task_ = nullptr;           // 一次性播报任务句柄（PSRAM 充裕栈；仅 Launch 出参，退出不清写）
    // assets ogg 资产缓冲（AC-201，20261201_offline-prompt-asset-ogg）：StartOfflineHint 在
    // 事件任务片内栈整段预读（≤8KB），经等待门控（AC-202①）保证此刻无旧任务并发读写后
    // 交 OfflineHintTask 内存解码。仅被"预读 → 播报 → 退出 → 再预读"的顺序访问，无锁。
    std::vector<uint8_t> offline_prompt_data_;
    std::atomic<bool> offline_hint_exited_{true};        // 播报任务退出确认（复用 DeleteWithCaps 纪律）
    std::atomic<bool> offline_hint_cancel_{false};       // 取消标志（退出/TTS 抢占 → 任务提前收尾）
    esp_timer_handle_t offline_return_timer_ = nullptr;  // 播报结束起算的 10s 回钟表定时器
    std::atomic<offline_prompt_gate::Owner> codec_owner_{offline_prompt_gate::Owner::kNone};  // codec 输出占用（本地播报 ↔ 服务端 TTS 互斥）
    std::string pending_wake_word_;      // app::App 暂存的唤醒词（Start/Resume 时随会话上报）
    // 会话未就绪时挂起的唤醒词上报（2026-11-27 复盘）：唤醒瞬间若云端仍是 kCloudDown /
    // kCloudConnecting，无法立即发 listen.detect，服务端就不知道"这是唤醒"，会把唤醒词
    // 尾音当用户话语送 ASR（实测识别成「钓上五小时」等乱码直送大模型）。故先暂存，
    // 在 kCloudUp 兑现监听之前补发 detect（服务端据此清 asr_audio 缓冲）。
    std::string pending_wake_report_;

    // ── 设备事实上报（moecat-home T22）──
    DeviceReportPolicy state_policy_;          // device_state 节流判定（纯逻辑单点）
    InteractionDedup interact_dedup_;          // device_event 120ms 同类去重（纯逻辑单点）

    // ── 交互记忆（20261110_record-interaction-memory / F-12 / DEC-1）──
    // 大模型成功返回后才写本次时刻：会话内 one-shot 标志——唤醒受理复位为 false，
    // 首条 llm/emote（成功见证）评估一次后置 true；未达服务端（无下行）则整轮不写（AC-61）。
    bool interact_success_seen_ = true;   // 初值 true＝无会话上下文，避免开机下行误写
    std::string interact_mood_;           // 本机 last_mood 缓存（仅用于「值变化才写」判定）

    // ── V10/V21：语音活动检测（design §12.11）──
    SpeechVad speech_vad_;                   // 上行帧 RMS 包络 + 滞回（speech_vad.c 纯逻辑）
    std::atomic<bool> uplink_paused_{false}; // 上行暂停：仅服务端请求结束会话（下行 listen stop 告别）期间置位，随本轮播报结束/会话收尾清除（20261108_multi-turn-chat DEC-3 收窄）
    std::atomic<bool> server_end_pending_{false}; // 下行 listen stop（告别）到达且正在播报时，延到 tts stop 再结束会话切 idle
    SpeechListener uplink_speech_listener_;    // 上行：用户在说话（app::App 装配到数字人聆听）
    SpeechListener downlink_speech_listener_;  // 下行：播出有声（app::App 装配到数字人口型）
    AudioEnergyListener downlink_audio_listener_;  // 下行：每块音频能量（app::App 装配到数字人 OnDownlinkAudio）

    // ── 消息通道订阅 id 表（REQ-46 / transport REQ-9）──
    // 下标顺序：llm / emote / xiaozhi / tts / stt / mcp / listen / wake_word（与
    // SubscribeDownlinkMessages 一致）；析构统一退订（回调在锁外执行，订阅者须先于退订存活）。
    std::array<int, 8> msg_sub_ids_{};
};

}  // namespace app

#endif  // APP_XIAOZHI_XIAOZHI_APP_H_
