// 小智应用实现（REQ-11 / REQ-12 / REQ-13~22；app-manager REQ-8 合并原 XiaozhiService）。
//
// 与老工程 Application::OnIncomingJson 的对应关系（见 design §8.6）：下行业务（tts / stt /
// llm / mcp）与表情（llm.emotion → ShowEmote）由本应用类收口；应用入口类只做装配与编排。
//
// 合并设计（design §2.6）：唤醒**响应**由 `StartChat(word)` 统一承担——本地反馈 / 上报 / 离线
// 三分支 / 打断 / 暂态表情回退 / kWakeFailed，表现端口（PlayPrompt / ShowEmote）随"开始对话"走。

#include "xiaozhi_app.h"
#include "ai_language.h"  // 聊天输出语言键与校验（20261121_ai-settings-relocate，device.set_language）
#include "audio_backlog.h"   // 下行待解码队列积压上限（kDecodeQueueMaxPackets / 丢最旧判定）
#include "audio_input_flush.h"  // 采集残留排空预算（零依赖纯函数，2026-11-10 首响盲区修复）
#include "uplink_flush_gate.h"  // tts stop 排空 AEC 门控（零依赖纯函数，20261123_interrupt-audio-continuity AC-161）
#include "offline_prompt_asset.h"        // 离线提示音 assets ogg 资产访问（20261201_offline-prompt-asset-ogg AC-201）
#include "opus_dec_lifecycle.h"          // 解码器生命周期并发安全（20261201_opus-dec-lifecycle AC-202）
#include "afe_engine_boot.h"    // AFE 引擎片内栈同步装配载体（20261122_music-afe-bargein 提炼共享）
#include "turn_gate.h"       // 会话内连续多轮聆听轮次决策（20261108_multi-turn-chat，AC-53~56）
#include "device/audio_uplink_gate.h"  // 上行抑制门控（F-18 + 新需求：在途 LLM 打断；playing=真在播音频语义）
#include "emotion_field.h"
#include "xiaozhi_theme_field.h"    // V16：xiaozhi 消息 url/action 提取（REQ-16，design §16.2）
#include "clock_timezone.h"         // 设备时区设置（20261114_device-timezone §1.13：下行动作分流）
#include "dh_theme_state_report.h"  // T38-12：当前主题 WS 上行上报（hello 时机 + 发送出口接线）
#include "json_type_match.h"   // V11 联调修复：type 宽容匹配（服务端 json.dumps 带空格）   // V11：emotion 字段提取（REQ-10 / design §13.1）
#include "mcp_server.h"        // framework::mcp::McpServer（固件侧 MCP Server，本 feature）

#include <algorithm>   // std::copy（采集帧组装）
#include <cmath>       // sqrtf（V10 帧 RMS）
#include <cstring>
#include <memory>
#include <string>
#include <ctime>
#include <vector>

#ifdef XIAOZHI_BOARD_QEMU_REPL
#include "xiaozhi_repl.h"  // app::XiaozhiRepl（小智应用 REPL 扩展，承载 say 命令；仅 qemu 板）
#endif

#include "interaction_memory.h"  // 交互记忆（20261110_record-interaction-memory，F-12）

// 命名空间别名：本文件在 namespace app 内，interaction_memory:: 会被查找为
// app::interaction_memory（实际是 app::xiaozhi::interaction_memory），故显式别名。
namespace interaction_memory = app::xiaozhi::interaction_memory;

#include <esp_log.h>
#include <esp_timer.h>

#include "encoder/impl/esp_opus_enc.h"   // esp_opus_enc_open/process/close（D19/REQ-28）
#include "decoder/impl/esp_opus_dec.h"   // esp_opus_dec_open/decode/close
#include "decoder/esp_audio_dec.h"        // esp_audio_dec_in_raw_t / out_frame_t / info_t
#include "esp_audio_types.h"              // esp_audio_err_t / ESP_AUDIO_ERR_OK（D19/REQ-28）
#include "freertos/FreeRTOS.h"            // TaskHandle_t / vTaskDelay / vTaskDelete
#include "freertos/task.h"                // xTaskCreatePinnedToCore
#include "task_launcher.h"            // 统一任务创建门面（F-9：audio_input/audio_output 经 Launch，kInternalFirst 原值平移）

#include "app_events.h"        // kAppEventBase / AppEventId
#include "application.h"        // app::App（main_app_ 派生取用点：Ctx / GetBoard / GetVoiceTimeoutMs / emote_view）
#include "binding.h"            // app::Binding（绑定前置守卫，REQ-30/D20）
#include "clock_theme_field.h"  // app::clock::ClockThemeActionIsUpdate（clock-theme 更新动作判定）
#include "emote_view.h"         // app::EmoteView（共用视图门面：表情直接渲染并持有，D-wake-view）
#include "storage.h"            // framework::storage::Storage（NVS 持久化音量）
#include "sound_volume.h"       // sound_volume 纯逻辑（键名/校验/启动回落，20261106_split-device-settings）
#include "screen_brightness.h"  // screen_brightness 状态与纯逻辑（20261106_split-device-settings）
#include "ambient_light.h"      // ambient_light 状态与整组写入模板（20261106_split-device-settings）
#include "ambient_light_light.h"  // ambient_light 共存仲裁（批 B3：WS2812 下发单点）
#include "emotion_rgb_map.h"      // F-17：12 预设表情名 → RGB 映射（DEC-2 定稿）
#include "device/lamp.h"        // framework::LampDevice（下发缝适配，批 B3）
#include "device/audio_output.h" // framework::DeliverPcm（下行 PCM 投递到 codec，抽离便于 host 单测）

#include "cJSON.h"             // IDF 组件 cJSON（wake_word 帧载荷解析，同 ota_service REQ-3 口径）
#include "device/board.h"      // framework::Board（kBoardEventBase 互动语义扩展位，moecat-home T22）
#include "wake_model_gate.h"   // app::WakeModelNameValid（模型名门控把关，20261118_wakenet-switch）
#include "wake_model_update.h" // app::WakeModelUpdate（唤醒词热更新编排，wake F-7/AC-32）
#include "device/pmu.h"        // framework::PmuDevice（kBatt / kChargerIn / kChargerOut + BatteryInfo）
#include "event_bases.h"       // kPmuEventBase / kBoardEventBase（设备域事件 base）
#include "state_change.h"      // kStateEventBase / kMainStateChanged / MainStateChange（共存仲裁输入，批 B3）

namespace app {

namespace {
constexpr char kTag[] = "xiaozhi-svc";
// 下行播放采样率：与各板 codec 播放速率一致（board 固定 16kHz，QEMU 虚拟声卡同为 16kHz）。
constexpr int kPlaybackSampleRate = 16000;
// 唤醒响应日志沿用 [wake] 标记（与表现端口一致，确保 AC-8/AC-10/AC-11/AC-13 日志判据不变）。
constexpr char kWakeTag[] = "wake";
constexpr uint64_t kRevertDelayUs = 30ULL * 1000ULL * 1000ULL;  // 暂态表情回退 30s（REQ-10）
// 下行写出诊断打印阈值（≈1 秒@16kHz）：累计写出样本达此值打印一次，验证"音频确已交付输出通路"
// （specs/xiaozhi-service plan/unittest.md UT-F26；"后端返回声音但没播放出来"类回归的可观测信号）。
constexpr long long kPlayoutLogThreshold = 16000;

// vTaskDelay 安全换算（卡死根因修复）：CONFIG_FREERTOS_HZ=100 时 1 tick=10ms，
// pdMS_TO_TICKS 对 <10ms 的值整数除法下取整为 0，而 vTaskDelay(0) 不阻塞立即返回 ⇒
// 音频任务（优先级高于主任务）忙转饿死主任务，启动卡死在 XiaozhiApp::Init()。
// 此处保证至少让出 1 tick。
inline TickType_t DelayTicks(int ms) {
    const TickType_t ticks = pdMS_TO_TICKS(ms);
    return ticks > 0 ? ticks : 1;
}

// 播放互斥的 RAII 守卫：底层用 FreeRTOS 互斥（显式初始化），替代 std::mutex——
// 后者在 ESP 下默认构造是 trivial（不写内存），首次 lock 依赖内存残留值判定 handle，
// QEMU/UT 构建下残留为垃圾 ⇒ 直接把垃圾当 FreeRTOS handle 解引用 → LoadProhibited（2026-10-29 复盘）。
class MutexLock {
public:
    explicit MutexLock(SemaphoreHandle_t h) : h_(h) { if (h_ != nullptr) xSemaphoreTake(h_, portMAX_DELAY); }
    ~MutexLock() { if (h_ != nullptr) xSemaphoreGive(h_); }
private:
    SemaphoreHandle_t h_;
};

// 氛围灯下发缝适配（20261106_split-device-settings 批 B3 / DEC-5）：把「惰性取板级灯具」
// 适配为 ambient_light::AmbientLightSink——板级未就绪（Init 步③内）或无灯板（QEMU / 未覆写板
// GetLamp() 默认 nullptr）⇒ kNoLamp（≠驱动失败，DEC-6 标注区分），驱动返回 false ⇒ kFailed。
// 只报告执行侧事实，不产生 kNotLit（亮灭维度决策只在仲裁单点）。
class LampSink : public ambient_light::AmbientLightSink {
public:
    using Getter = std::function<framework::LampDevice*()>;
    explicit LampSink(Getter getter) : getter_(std::move(getter)) {}
    ambient_light::LightOutcome SetRgb(int32_t r, int32_t g, int32_t b) override {
        framework::LampDevice* lamp = getter_ ? getter_() : nullptr;
        if (lamp == nullptr) return ambient_light::LightOutcome::kNoLamp;   // 无灯板（AC-5②）
        return lamp->SetRgb(r, g, b) ? ambient_light::LightOutcome::kApplied
                                     : ambient_light::LightOutcome::kFailed;
    }

private:
    Getter getter_;
};

}  // namespace

// ── 唤醒表现端口实现（design §2.3，收编重构 D-wake-absorb 后并入本模块，一期日志实现）──

const char* ToString(PromptId id) {
    switch (id) {
        case PromptId::kAckIAmHere:          return "i_am_here";
        case PromptId::kNetworkConnecting:   return "network_connecting";
        case PromptId::kNetworkUnavailable:  return "network_unavailable";
        case PromptId::kNeedBinding:         return "need_binding";
        default:                             return "unknown";
    }
}

void PlayPrompt(PromptId id) {
    ESP_LOGI(kWakeTag, "prompt=%s", ToString(id));
}

// 表情呈现（REQ-21 修订 / REQ-22，D-wake-view）：应用内部动作，直接经共用视图门面渲染，
// 不经事件总线（应用域不再承载呈现指令）。
bool XiaozhiApp::ShowEmote(const char* name) {
    ESP_LOGI(kWakeTag, "emote=%s", name);
    EmoteView* view = (main_app_ != nullptr) ? main_app_->emote_view() : nullptr;
    return (view != nullptr) ? view->ShowEmote(name) : false;
}

void XiaozhiApp::ReleaseEmote() {
    EmoteView* view = (main_app_ != nullptr) ? main_app_->emote_view() : nullptr;
    if (view != nullptr) {
        view->ReleaseEmote();   // 释放后钟面由钟表应用下个 1Hz tick 自行恢复（REQ-22）
    }
}

XiaozhiApp::~XiaozhiApp() {
    UnsubscribeDownlinkMessages();  // 先退订消息通道（回调在锁外执行，须早于本对象析构）
    // 退订设备事实上报订阅（moecat-home T22：PMU 事件域 / 板级语义事件域）+ 状态变化订阅（批 B3）。
    auto& bus = framework::EventBus::Instance();
    bus.Unsubscribe(framework::kPmuEventBase, framework::kAnyEventId, this);
    bus.Unsubscribe(framework::kBoardEventBase, framework::kAnyEventId, this);
    bus.Unsubscribe(framework::kStateEventBase, framework::kMainStateChanged, this);
    CloseAudioCodec();  // 关闭 OPUS 编解码 + 停音频任务（D19/REQ-28）
    if (idle_timer_ != nullptr) {
        esp_timer_stop(idle_timer_);
        esp_timer_delete(idle_timer_);
        idle_timer_ = nullptr;
    }

    if (revert_timer_ != nullptr) {
        esp_timer_stop(revert_timer_);
        esp_timer_delete(revert_timer_);
        revert_timer_ = nullptr;
    }
    if (offline_return_timer_ != nullptr) {
        esp_timer_stop(offline_return_timer_);
        esp_timer_delete(offline_return_timer_);
        offline_return_timer_ = nullptr;
    }
    if (playback_mutex_ != nullptr) {
        vSemaphoreDelete(playback_mutex_);   // 释放播放互斥（音频任务已由 CloseAudioCodec 停止）
        playback_mutex_ = nullptr;
    }
    if (light_mutex_ != nullptr) {
        vSemaphoreDelete(light_mutex_);      // 释放氛围灯下发互斥（批 B3；仲裁先于本析构退订不再被触达）
        light_mutex_ = nullptr;
    }
}

esp_err_t XiaozhiApp::Init() {
    playback_mutex_ = xSemaphoreCreateMutex();   // 显式初始化播放互斥：ESP 的 std::mutex 默认构造是 trivial（不写内存），
                                                // 首次 lock 依赖内存残留值判定句柄；正式构建恰为 0（侥幸），
                                                // QEMU/UT 构建下残留为垃圾 ⇒ 直接把垃圾当 FreeRTOS handle 解引用 →
                                                // LoadProhibited，炸掉启动流程（2026-10-29「从启动到钟表」UT 崩溃复盘）。
    if (playback_mutex_ == nullptr) {
        return ESP_ERR_NO_MEM;
    }
    // 氛围灯下发串行化互斥（批 B3：单写入者，IP-2 断言⑤的生产对应；创建失败即启动失败，
    // 与播放互斥同口径——不静默降级以免双写者交错抢灯）。
    light_mutex_ = xSemaphoreCreateMutex();
    if (light_mutex_ == nullptr) {
        vSemaphoreDelete(playback_mutex_);
        playback_mutex_ = nullptr;
        return ESP_ERR_NO_MEM;
    }
    main_app_ = static_cast<App*>(app_);   // 基类 Application::app_ 已被 SetApp(this) 赋值
    ctx_ = static_cast<app::DeviceCtx*>(&main_app_->Ctx());

    // ── 氛围灯共存仲裁装配（20261106_split-device-settings 批 B3 / DEC-5）──
    // 仲裁单点＝氛围灯状态对象（本类持有）；下发缝惰性取板级灯具（此刻板级未就绪 ⇒ kNoLamp
    // 降级，启动补发延至首个板级就绪的状态事件，见 OnMainStateChanged / EnsureAmbientBootPush）。
    if (ambient_light_ctrl_ == nullptr) {
        lamp_sink_ = std::make_unique<LampSink>([this]() -> framework::LampDevice* {
            return (main_app_ != nullptr && main_app_->GetBoard() != nullptr)
                       ? main_app_->GetBoard()->GetLamp()
                       : nullptr;
        });
        ambient_light_ctrl_ = std::make_unique<ambient_light::AmbientLightController>(lamp_sink_.get());
    }

    // 屏幕亮度主应用功能模块（20261108 纠正分层）：独立功能自管 MCP 工具与硬件生效；
    // 亮度数值与背光真调由该模块负责，本聊天应用只组合它（与聊天主流程解耦，AC-5/5a~5c）。
    brightness_feature_ = std::make_unique<screen_brightness::Feature>(
        [this]() -> framework::DisplayDevice* {
            return (main_app_ != nullptr && main_app_->GetBoard() != nullptr)
                       ? main_app_->GetBoard()->GetDisplay()
                       : nullptr;
        });

    // 注册本地 MCP 工具（固件侧 MCP Server，本 feature）：连接建立即由 OnTransportState
    // 触发 Activate（REQ-10），此处仅登记工具，不涉及传输/板级。
    RestoreNumericSettings();   // 开机恢复数值设置（亮度/氛围灯；音量随 codec 就绪在 EnsureCodec 恢复）
    RegisterMcpTools();

    // 注册小智应用 REPL 扩展（承载 say 命令）：board 用 qemu 时由 StartConsoleRepl 统一挂载。
    // 须在板级 Init（framework::App::Init 步④ 启动 REPL）之前注册，故放在此处（步③内）。
    // 仅选中 qemu 板生效（XIAOZHI_BOARD_QEMU_REPL，specs/board-moe REQ-10）。
#ifdef XIAOZHI_BOARD_QEMU_REPL
    repl_ = std::make_unique<XiaozhiRepl>(main_app_);
    board_qemu::RegisterReplExtension(repl_.get());
#endif
    // 注意：本 Init 由 framework::App::Init() 的步③（SetupEventListeners）调用，此时板级
    // board_ 尚未创建（步④），GetBoard() 恒为 nullptr，故此处不可取 codec / 开 OPUS——
    // 否则 codec_ 恒为 nullptr，整条下行音频链路（解码 / 入队 / 播放）被短路、聊天无声音。
    // codec_ 与 OPUS 编解码器改为懒加载：首次需要（StartChat / 收到下行音频）经
    // EnsureAudioReady() 取用板级已就绪的 codec 并打开（修复初始化顺序缺陷）。

    // 启动会话服务（REQ-47）：**不注入传输** —— 传输实现由 OtaService 装配到框架消息通道
    // （specs/transport REQ-10），本应用与协议层都不再创建 / 持有传输实例。
    if (xiaozhi_.Start() != ESP_OK) {
        ESP_LOGE(kTag, "xiaozhi 会话服务启动失败");
        return ESP_FAIL;
    }

    // 空闲超时定时器（REQ-15 / REQ-22）：每次活跃活动复位，超时投 kXiaozhiIdleTimeout。
    if (idle_timer_ == nullptr) {
        esp_timer_create_args_t args{};
        args.callback = &IdleTimerCb;
        args.arg = this;
        args.name = "xiaozhi_idle";
        if (esp_timer_create(&args, &idle_timer_) != ESP_OK) {
            ESP_LOGE(kTag, "创建空闲超时定时器失败");
        }
    }

    // 下行业务消息分发（REQ-11 / REQ-18 / REQ-46，应用层职责）：改为**按 type 订阅**框架消息
    // 通道 —— llm / emote / xiaozhi / tts / stt / mcp 各由本侧独立解释，不再经单一 JSON 回调
    // 全量分发；协议层不内嵌业务语义（REQ-8 / REQ-9）。
    SubscribeDownlinkMessages();

    // V16（REQ-15.3/REQ-17）：主题包更新翻槽成功后自动热替换——把 ThemeUpdater 的
    // committed 回调绑到 DigitalHuman::ReloadTheme（服务端下发 / REPL update 均生效）。
    if (main_app_ != nullptr && main_app_->digital_human() != nullptr) {
        main_app_->digital_human()->theme_updater().SetOnCommitted([this]() {
            if (main_app_ != nullptr && main_app_->digital_human() != nullptr) {
                main_app_->digital_human()->ReloadTheme();
            }
        });
        // 主题包下载进度上报（20261106_dh-expr-pack-ui · AC-93）：更新器进度出口接协议层
        // SendXiaozhiThemeProgress（节流/终态判定在更新器与 policy，本处只接线）。
        main_app_->digital_human()->theme_updater().SetProgressSink(
            [this](const char* theme_id, int progress, bool failed) {
                // 传输未装配时通道层安全失败（REQ-7 同口径），此处不再判连接态
                xiaozhi_.SendXiaozhiThemeProgress(theme_id, progress, failed);
            });

        // 设备当前主题上报发送出口（20261116_standard-emotion-set T38-12 / AC-107/110）：
        // 数字人模块构造好的上行 JSON 交框架消息通道（既有信封机制，轻量消息不加通道字段）。
        // 仅 WS 会话就绪后发送：开机预装载早于 OTA/握手，此前上报必然撞上"通道未装配传输"，
        // 故会话未就绪时安全跳过（不告警、不缓存），真正上报由会话建立时机③兑现。
        // 判据用协议层 IsAudioChannelOpened()（session_opened_ 在 on_session_opened_ 前已置位），
        // 不用 CloudReady()——kCloudUp 经事件循环异步投递，回调执行时尚未投影到 ctx_。
        // 失败仅告警不断链——返回 false 透传给发送函数，装载/热替换/会话流程零依赖。
        // 出口为 C 函数指针，无法捕获 this：协议对象经 user_data 传入（指向本类成员，生命周期同 app）。
        dh_theme_state_set_sink([](const char* payload_json, void* user_data) -> bool {
            auto* protocol = static_cast<XiaozhiProtocol*>(user_data);
            if (protocol == nullptr || !protocol->IsAudioChannelOpened()) {
                ESP_LOGD(kTag, "xiaozhi_theme_state 上报跳过：WS 会话未就绪（待会话建立后补发）");
                return false;
            }
            const bool ok = framework::message::MessageChannel::Instance().Send(
                "xiaozhi_theme_state", payload_json);
            if (!ok) {
                ESP_LOGW(kTag, "xiaozhi_theme_state 上报失败（通道未装配/发送失败），仅告警不断链");
            }
            return ok;
        }, &xiaozhi_);

        // 设备当前主题上报时机③（T38-12 / AC-107/110）：WS 会话建立（hello 完成）即上报
        // 当前主题——每次协商完成都发（服务端幂等采纳，无需去重）；主题未装载
        // （loaded_theme_id()==nullptr）自然零上报；上报失败仅告警不断链（忽略返回值）。
        // 这是会话就绪后真正兑现上报的时机：时机①/②在会话未就绪时由发送出口门控跳过，
        // 由本回调补发当前主题（含开机预装载）。回调在 WS 接收任务上下文执行
        // （与 SendPong 同上下文先例），只做轻量构造与发送。
        xiaozhi_.OnSessionOpened([this]() {
            if (main_app_ != nullptr && main_app_->digital_human() != nullptr) {
                (void)dh_send_theme_state(main_app_->digital_human()->loaded_theme_id());
            }
        });
    }

    // 注册下行音频回调：仅原始包入队（轻量），解码在音频任务内完成（REQ-29）。
    xiaozhi_.OnIncomingAudio([this](std::unique_ptr<AudioStreamPacket> packet) {        EnqueueDownlinkPacket(std::move(packet));
    });

    // 订阅应用事件域：kCloudUp（会话就绪 → 兑现挂起监听 + MCP 预取）、kCloudDown（回落）。
    framework::EventBus::Instance().Subscribe(kAppEventBase, framework::kAnyEventId, this);

    // ── 设备事实上报订阅（moecat-home · embedded2-api §1.1~§1.4，任务 T22）──
    // ① PMU 事件域（kBatt / kChargerIn / kChargerOut → device_state 判定；订阅写法与
    //    framework/state/state_machine.cc 的通配口径一致）。
    framework::EventBus::Instance().Subscribe(framework::kPmuEventBase, framework::kAnyEventId, this);
    // ② 板级语义事件域（通配；只消费互动扩展位 touch/picked/shaken，其余板级事件不触碰）。
    framework::EventBus::Instance().Subscribe(framework::kBoardEventBase, framework::kAnyEventId, this);
    // ③ 主轴状态变化（批 B3 共存仲裁输入，DEC-5）：会话态让位状态色 / 回空闲态补发氛围色。
    framework::EventBus::Instance().Subscribe(framework::kStateEventBase,
                                              framework::kMainStateChanged, this);



    // 启动音频采集/播放任务（D19/REQ-28）：常驻，由 running_ 与 playback_queue_ 驱动。
    audio_tasks_running_ = true;
    // 栈给足：音频任务需容纳 esp_opus_enc/dec 编解码库的 open 与 process 两种开销——
    // esp_opus_enc_open（启动阶段首次循环）约 16KB 即可，但 esp_opus_enc_process（wake 后
    // StartChat 置 running_ 才首次执行）栈开销大得多：complexity=5 实测 16KB/24KB 均溢出
    // （panic: stack overflow in task audio_input，两次均紧跟 "start chat (running)" 时序）。
    // esp_audio_codec README 明确 encoder 任务栈需约 40K 支持全编码器（opus 为栈大户），
    // 故取 40KB；首次编码成功后打印栈水位（AudioInputTask 内 HWM 日志）验证实际余量。
    // 创建失败必须显式处理（2026-10-14 修复）：数字人 RenderTask 曾因 xTaskCreate 返回值
    // 无人检查、片内堆不足静默失败，导致「接管画面日志照打但画面永不动」。
    // 栈落域（2026-11-07 moe 真机复盘）：原 kInternalFirst 在开机片内充裕时必然选中片内，
    // 40KB + 24KB 两块常驻栈把片内 DRAM 吃到只剩 ~4.5KB、最大连续块 ~1.6KB，导致
    // tcp_receive 需 16KB 连续片内栈时创建失败，OTA / WS 全链路不通。故改 kPsramOnly
    // 释放约 64KB 片内；sleep_audio 的 64KB 栈已在 PSRAM 跑同一套 OPUS 解码，同构可行。
    // PSRAM 栈例外条（2026-11-10「进入睡眠模式触发重启」复盘补充）：判定口径是「整条同步
    // 调用链不读 flash」，不能只看任务循环体。循环开头的 EnsureAudioReady()→EnsureCodec()
    // 曾懒加载读 NVS 音量，触发 assert(esp_task_stack_is_sane_cache_disabled()) 复位；
    // 现已把 NVS 读前置到 RestoreNumericSettings()（片内栈），EnsureCodec() 为纯内存操作。
    // 失败上报仍由门面统一处理（F-9 / design §5.1）。
    // 重计算下沉复盘（AEC FFT → Opus SILK NSQ 两轮 WDT）：采集任务历经两次减负——
    // ① AFE feed（含 AEC FFT）移到 prio 3 的 audio_afe 任务；② Opus 编码移到本文件
    // 独立的 opus_codec 任务（prio 2、不绑核，对齐老 embedded）。至此 audio_input 只剩
    // I2S 读 + 轻量增益/VAD + 入队，优先级 8→5；播放仍不绑核可与采集并行。
    // 注意：三任务均由本门面创建，栈 40KB+24KB+40KB 全落 PSRAM，避免挤占片内连续块。
    uplink_pcm_mutex_ = xSemaphoreCreateMutex();
    if (uplink_pcm_mutex_ == nullptr) {
        ESP_LOGE(kTag, "上行 PCM 队列互斥创建失败");
        return ESP_ERR_NO_MEM;
    }
    input_task_exited_.store(false);
    output_task_exited_.store(false);
    opus_task_exited_.store(false);
    framework::task::TaskSpec audio_in_spec{"audio_input", 8192 * 5, 5, 0,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(audio_in_spec, AudioInputTaskCb, this, &input_task_)) {
        ESP_LOGE(kTag, "audio_input 任务创建失败（PSRAM 栈 40KB）");
        return ESP_ERR_NO_MEM;
    }
    framework::task::TaskSpec audio_out_spec{"audio_output", 8192 * 3, 4, -1,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(audio_out_spec, AudioOutputTaskCb, this, &output_task_)) {
        ESP_LOGE(kTag, "audio_output 任务创建失败（PSRAM 栈 24KB）");
        return ESP_ERR_NO_MEM;
    }
    // Opus 编码任务：SILK NSQ 是比 AEC FFT 更重的计算，绝不能留在 prio 5 的采集任务。
    // prio 2 低于采集/播放，不绑核由调度器避让；40KB PSRAM 栈容纳 enc_process。
    framework::task::TaskSpec opus_spec{"opus_codec", 8192 * 5, 2, -1,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(opus_spec, OpusCodecTaskCb, this, &opus_task_)) {
        ESP_LOGE(kTag, "opus_codec 任务创建失败（PSRAM 栈 40KB）");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

// ── 下行业务消息：按 type 订阅（REQ-46，替代原单一 JSON 回调全量分发）──

void XiaozhiApp::SubscribeDownlinkMessages() {
    // 各应用按需订阅自己的类型（同一通道可被多个应用共享：协议层订阅 hello / ping、
    // 本应用订阅会话与表现相关类型）。
    using framework::message::IncomingMessage;
    auto& channel = framework::message::MessageChannel::Instance();
    msg_sub_ids_[0] = channel.Subscribe("llm", [this](const IncomingMessage& m) { OnLlmMessage(m); });
    msg_sub_ids_[1] = channel.Subscribe("emote", [this](const IncomingMessage& m) { OnEmoteMessage(m); });
    msg_sub_ids_[2] = channel.Subscribe("xiaozhi", [this](const IncomingMessage& m) { OnXiaozhiThemeMessage(m); });
    msg_sub_ids_[3] = channel.Subscribe("tts", [this](const IncomingMessage& m) { OnTtsMessage(m); });
    msg_sub_ids_[4] = channel.Subscribe("stt", [this](const IncomingMessage& m) { OnSttMessage(m); });
    msg_sub_ids_[5] = channel.Subscribe("mcp", [this](const IncomingMessage& m) { OnMcpMessage(m); });
    msg_sub_ids_[6] = channel.Subscribe("listen", [this](const IncomingMessage& m) { OnListenMessage(m); });  // 下行 listen：服务端结束会话/切 idle（老工程 application.cc:978 同构）
    msg_sub_ids_[7] = channel.Subscribe("wake_word", [this](const IncomingMessage& m) { OnWakeWordMessage(m); });  // 唤醒词热更新帧（20261118_wakenet-switch AC-135；未知 type 旧固件无订阅者即忽略）
}

void XiaozhiApp::UnsubscribeDownlinkMessages() {
    auto& channel = framework::message::MessageChannel::Instance();
    for (int id : msg_sub_ids_) {
        channel.Unsubscribe(id);
    }
    msg_sub_ids_.fill(0);
}

void XiaozhiApp::OnWakeWordMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    // 唤醒词热更新帧（20261118_wakenet-switch AC-135，§1.13 冻结口径）：
    // {"type":"wake_word","wake_word":<模型名>,"text":<词文本>}——平铺格式 ⇒ payload 为
    // 整条 JSON（ParseEnvelope 双模，REQ-9）。帧不带 URL：设备侧下载根复用 OTA 已存
    // wake_model_url 存值。模型名经 gate 把关后交 WakeModelUpdate 编排（worker 内完成
    // 本地在位判定 → 缺失下载 sha256 校验 → 板级 SetWakeWordModel 热装载；失败降级默认
    // 词不崩）。**接收任务只入队**——下载/写盘在 worker 任务（片内栈）执行，遵守
    // 「PSRAM/接收栈同步链禁读 flash」红线（AGENTS 2026-11-05 复盘）。
    cJSON* root = cJSON_Parse(msg.payload.c_str());
    if (root == nullptr) {
        ESP_LOGW(kTag, "wake_word 帧载荷非 JSON，忽略");
        return;
    }
    cJSON* model = cJSON_GetObjectItemCaseSensitive(root, "wake_word");
    cJSON* text = cJSON_GetObjectItemCaseSensitive(root, "text");
    const char* model_value = (cJSON_IsString(model) && model->valuestring != nullptr)
                                  ? model->valuestring
                                  : "";
    const char* text_value = (cJSON_IsString(text) && text->valuestring != nullptr)
                                 ? text->valuestring
                                 : "";
    std::string model_str(model_value);
    std::string text_str(text_value);
    cJSON_Delete(root);

    if (!app::WakeModelNameValid(model_str.c_str())) {
        ESP_LOGI(kTag, "唤醒词模型名非法（'%s'），忽略", model_str.c_str());
        return;
    }
    auto& wake_update = app::WakeModelUpdate::GetInstance();
    framework::Board* board = (main_app_ != nullptr) ? main_app_->GetBoard() : nullptr;
    if (board != nullptr) {
        // 受理入口现取注入（AGENTS「板级依赖必须在受理入口现取」纪律，幂等无害）。
        auto* net = board->GetNetwork();
        wake_update.SetNetworkInterface(net != nullptr ? net->GetNetworkInterface() : nullptr);
        wake_update.SetBoard(board);
    }
    wake_update.ApplyWakeWord(model_str, text_str);
    ESP_LOGI(kTag, "唤醒词热更新受理（model=%s）：已交后台装载", model_str.c_str());
}

void XiaozhiApp::OnLlmMessage(const framework::message::IncomingMessage& msg) {
    // 任意下行活跃 → 复位空闲计时（REQ-15）。
    ResetIdleTimer();
    // 交互记忆（F-12/DEC-1）：本轮大模型成功返回（llm 消息到达即成功见证）——会话内
    // 恰好一次写本次时刻（AC-61/AC-62）；未校时（低于可校准门槛）不写、不上报。
    if (!interact_success_seen_) {
        const int64_t now_sec = static_cast<int64_t>(time(nullptr));
        if (interaction_memory::ShouldRecordOnSuccess(now_sec)) {
            interaction_memory::RecordSuccess(now_sec);
        }
        interact_success_seen_ = true;   // 本轮只评估一次，无论是否过门槛
    }
    // 表情（REQ-12 + REQ-10.3）：llm 消息携带的 emotion 字段 ⇒ 服务端英文名上屏，
    // 并经 PushServerEmotion 驱动数字猫切换（V11；映射表未知名忽略，见 design §13.2）。
    char emo[32] = {0};
    if (emotion_field_extract(msg.payload.c_str(), emo, sizeof(emo))) {
        // 原样取服务端下发的情感名（如 "smile"），经共用视图直接上屏（D-wake-view）。
        ShowEmote(emo);
        // V11：驱动数字猫（服务端情绪 → 12 预设，design §13.1 通道一）。
        if (main_app_ != nullptr) {
            main_app_->PushServerEmotion(emo);
        }
        // 交互记忆·心情键（F-12/AC-59/AC-62）：值变化才写、空值不写，仅本机留档不上行
        // （moecat-home INV-6「固件不上报心情」）。
        if (interaction_memory::ShouldWriteMood(emo, interact_mood_.c_str())) {
            interaction_memory::RecordMood(emo);
            interact_mood_ = emo;
        }
    }
}

void XiaozhiApp::OnEmoteMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    // 交互记忆（F-12/DEC-1「跟表情一起」）：emote 下发同为服务端成功见证——与 llm 共享
    // 会话内 one-shot（先到先写、恰好一次，AC-62）。
    if (!interact_success_seen_) {
        const int64_t now_sec = static_cast<int64_t>(time(nullptr));
        if (interaction_memory::ShouldRecordOnSuccess(now_sec)) {
            interaction_memory::RecordSuccess(now_sec);
        }
        interact_success_seen_ = true;
    }
    // 表情主动切换通道（REQ-10.4 / design §13.1 通道二）：服务端 textUtils.send_emote 发送，
    // 与 llm 文本触发通道并存。
    char emo[32] = {0};
    if (emotion_field_extract(msg.payload.c_str(), emo, sizeof(emo))) {
        ESP_LOGI(kTag, "recv emote: %s", emo);
        if (main_app_ != nullptr) {
            main_app_->PushServerEmotion(emo);
        }
        // 交互记忆·心情键（F-12/AC-59/AC-62）：值变化才写、空值不写，仅本机留档不上行。
        if (interaction_memory::ShouldWriteMood(emo, interact_mood_.c_str())) {
            interaction_memory::RecordMood(emo);
            interact_mood_ = emo;
        }
    }
}

void XiaozhiApp::OnXiaozhiThemeMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    // 设备时区设置（20261114_device-timezone §1.13）：无 url 的 xiaozhi 帧，先于 url 门
    // 判定动作名命中（与 update_clock_theme/update_sleep_theme 互不误判，同通道仅动作名区分）；
    // 越界/非法 offset 由 ClockTimezoneApply 内部忽略并维持既有 TZ（AC-33）。
    char tz_action[40] = {0};
    (void)xiaozhi_action_field(msg.payload.c_str(), tz_action, sizeof(tz_action));
    if (app::clock::ClockTimezoneActionIsSet(tz_action)) {
        int tz_offset = 0;
        if (app::clock::ClockTimezoneOffsetFieldExtract(msg.payload.c_str(), &tz_offset)) {
            ESP_LOGI(kTag, "recv set_timezone: %d", tz_offset);
            (void)app::clock::ClockTimezoneApply(tz_offset);
        } else {
            ESP_LOGW(kTag, "recv set_timezone: timezone_offset 缺失/非法，忽略");
        }
        return;
    }
    // 数字人主题包下发更新通道（V16 / REQ-16.1，design §16.2）：设备收到后下载到备份槽、
    // 校验、翻槽，并热替换生效（REQ-15.3 / REQ-17，无需重启）。
    char url[256] = {0};
    char action[32] = {0};
    if (xiaozhi_theme_field_extract(msg.payload.c_str(), url, sizeof(url))) {
        (void)xiaozhi_action_field(msg.payload.c_str(), action, sizeof(action));
        // 时钟主题更新（clock-theme 20261027_rebuild-clock-theme）：动作名显式区分，
        // 空 action 仍归数字人通道（见 clock_theme_field.h 的兼容性纪律）。
        if (app::clock::ClockThemeActionIsUpdate(action)) {
            ESP_LOGI(kTag, "recv clock theme: %s", url);
            if (main_app_ != nullptr) {
                main_app_->UpdateClockTheme(url);
            }
        } else if (std::string(action) == "update_sleep_theme") {
            // 睡眠主题包下发（sleep 20261103_sleep-theme-package / F-1 AC-10）：
            // 地址为容器直链，设备下载-校验-解包-翻槽后热替换生效（无需重启）。
            ESP_LOGI(kTag, "recv sleep theme: %s", url);
            if (main_app_ != nullptr) {
                main_app_->UpdateSleepTheme(url);
            }
        } else if (!xiaozhi_action_is_update(action)) {
            ESP_LOGW(kTag, "recv xiaozhi: 未知 action '%s'，忽略", action);
        } else {
            ESP_LOGI(kTag, "recv xiaozhi: %s", url);
            if (main_app_ != nullptr) {
                main_app_->UpdateDigitalHumanTheme(url);
            }
        }
    } else {
        ESP_LOGW(kTag, "recv xiaozhi: url 缺失/非法，忽略");
    }
}

void XiaozhiApp::SetPlaying(bool playing) {
    const bool was = playing_.load();
    playing_.store(playing);
    if (was == playing) return;
    // 播报期开板级裸麦 wake、非播报期关（20261128/AC-172），并经 App public 钩子启停。
    if (main_app_ != nullptr) {
        main_app_->SetPlaybackWakeDetection(playing);
    }
}

void XiaozhiApp::OnTtsMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    EnsureCodec();  // 仅补取 codec（轻量）；StartOutput/StopOutput 依赖 codec_ 已就绪
    // 本回调只负责 codec 播放门控 + 上行回声抑制（与历史行为一致）：
    //   QEMU 无 AEC，播报期间虚拟麦克风会拾到扬声器回声（削波 32768），上行回声会让服务端
    //   自打断/误识别。故整段 start/stop 时置 speaking_ 让 AudioInputTask 暂停上行、并排空残留。
    //   播放通路实际由 AudioOutputTask 每次写 PCM 前自行 StartOutput 驱动。
    //
    // 嘴部说话动画**不在本回调驱动**（design §12.11，改为"拦截输出音频"方案）：TTS 状态消息
    // 既有 start/stop 又有 sentence_* 分句事件（json_has_kv 为精确匹配），且事件到达与渲染
    // tick 间隔可能超过仲裁器 200ms 过期窗——按消息驱动嘴不可靠。现改在 AudioOutputTask 拦截
    // 解码后 PCM、按能量直接驱动（见 AudioOutputTask 内"嘴部驱动"段），只满足"有声音时嘴动"。
    // TTS 播放门控：服务端可能下发 `start`（整段开始）或 `sentence_start`（分句开始），
    // 两者都视为"开始播放" → 开启输出通路 + 暂停上行（QEMU 无 AEC，避免扬声器回声自打断）；
    // 仅 `stop` 视为"结束播放"，`sentence_end` 不当作 stop（避免分句间误停导致门控/口型抖动）。
    const bool is_play_start = json_has_kv(msg.payload.c_str(), "state", "start")
                            || json_has_kv(msg.payload.c_str(), "state", "sentence_start");
    const bool is_play_stop = json_has_kv(msg.payload.c_str(), "state", "stop");
    if (is_play_start && codec_ != nullptr) {
        // 20261130_offline-wake-prompt AC-199：服务端 TTS 到达 → 抢占本地离线播报
        // （停播 + 取消 10s 回钟表定时器），保证同一时刻 codec 输出只归一路。
        if (offline_prompt_gate::CanPreempt(
                codec_owner_.load(), offline_prompt_gate::Owner::kServerTts)) {
            ESP_LOGI(kWakeTag, "服务端 TTS 抢占本地离线提示");
            CancelOfflineHint();
            codec_owner_.store(offline_prompt_gate::Owner::kServerTts);
        }
        // AC-166（20261124_self-echo-loop）：新一轮播放开始 → 重置 stop 去重状态。
        tts_stop_dedup_.OnPlayStart();
        // output_started_ 守护：避免 start / sentence_start 多次到达时重复 re-open I2S 造成卡顿。
        if (!output_started_) {
            codec_->StartOutput(nullptr, nullptr);
            output_started_ = true;
        }
        speaking_.store(true);
        SetPlaying(false);  // 复位：真在播音频待 AudioOutputTask 实际写出 PCM 时置位（思考期静音→放行上行）
        // 诊断埋点：本地说完→收到服务端 TTS 首帧控制消息（debug 级；实际出声耗时见下行首包写出打点）
        if (diag_voice_stop_us_ != 0) {
            ESP_LOGD(kTag, "[耗时诊断] 本地说完→收到TTS首帧: %lld ms",
                     static_cast<long long>((esp_timer_get_time() - diag_voice_stop_us_) / 1000));
        }
        ESP_LOGI(kTag, "tts start → 暂停上行（20261128 回退：播报期半双工，唤醒走板级裸麦）");
    } else if (is_play_stop && codec_ != nullptr) {
        // AC-166（20261124_self-echo-loop，DEC-4）：tts stop 幂等——服务端一轮可能双发
        // stop（abort 往返 + 句尾各一），重复 stop 不重复执行 StopOutput / kRelisten
        // 发 listen start（消 codec 启停瞬态；真机实证一轮两次 "Open codec device OK"）。
        // barge-in abort 路径不动去重状态（AbortSpeaking 只停播），abort 后服务端首个
        // tts stop 到达仍完整执行恢复动作（恢复上行 + kRelisten），不吞新话轮续听。
        if (!tts_stop_dedup_.ShouldProcessStop()) {
            ESP_LOGD(kTag, "tts stop → 幂等跳过（本轮 stop 已处理，服务端重复下发）");
            return;
        }
        codec_->StopOutput();
        output_started_ = false;
        speaking_.store(false);
        // 服务端 TTS 播完释放 codec 占用（AC-199 互斥状态归位）。
        offline_prompt_gate::Owner cur = offline_prompt_gate::Owner::kServerTts;
        codec_owner_.compare_exchange_strong(cur, offline_prompt_gate::Owner::kNone);
        SetPlaying(false);  // 真在播音频结束
        uplink_paused_.store(false);  // 恢复上行：告别期间暂停的采集，随本轮播报结束解除
        // 20261123_interrupt-audio-continuity（AC-161）：排空以 AEC 能力门控——
        // AEC 板上行流全程连续、无抑制期回声积累，排空只会吞掉用户实时帧（零排空）；
        // 非 AEC 板维持既有排空（防抑制期回声残留上行）。
        if (app::ShouldFlushUplinkOnTtsStop(
#ifdef XIAOZHI_AEC_CAPABLE
                true
#else
                false
#endif
            )) {
            input_flush_.store(true);  // 排空 REC 中残留的播报回声，避免上行"过去"的噪声
        }
        // 20261108_multi-turn-chat（AC-53/AC-55，DEC-2）：每轮播报结束就地决策——
        // 每轮重发 listen start(auto) + 复位语音活动判定（会话内无需再次唤醒，含文字直通
        // 首轮，CHK-2）；服务端请求结束会话（告别语播完）走既有收尾（REQ-16~19）；
        // 会话未运行不动作。
        switch (DecideAfterTtsStop(running_, server_end_pending_.load())) {
            case TurnAction::kRelisten:
                speech_vad_reset(&speech_vad_);
                xiaozhi_.SendStartListening(ListeningMode::kAutoStop);
                break;
            case TurnAction::kEndSession:
                server_end_pending_.store(false);
                StopChat();
                // 服务端请求结束会话：StopChat 只停会话（并停掉空闲定时器，超时兜底不再触发），
                // 主轴状态机需显式信号才迁回钟表——复用 kXiaozhiIdleTimeout 作为会话退出信号
                // （空闲超时 / 服务端结束共用口径，状态机 kAiChatting→kClock 迁移零改动）。
                framework::EventBus::Instance().Post(
                    kAppEventBase, static_cast<int32_t>(AppEventId::kXiaozhiIdleTimeout), nullptr, 0);
                break;
            case TurnAction::kIgnore:
                break;
        }
        // 汇总本次播报的下行诊断：区分三种情况——
        //   · dropped_blocks_>0：积压超限真丢弃（ring 长期不排空，多为宿主未消费）；
        //   · stall_blocks_>0 且 dropped=0：音频曾在队列待播未写出（瞬态抖动已恢复，未丢）；
        //   · 两者皆 0：链路正常。
        if (dropped_blocks_.load() > 0) {
            ESP_LOGW(kTag, "tts stop → 本次播报累计丢弃下行音频 %d 块（持续 >0 多为 QEMU 音频后端未消费播放 ring）",
                     dropped_blocks_.load());
        } else if (stall_blocks_.load() > 0) {
            ESP_LOGI(kTag, "tts stop → 本次播报期间下行音频曾积压待播 %d 次（瞬态抖动已恢复，未丢块）",
                     stall_blocks_.load());
        }
        dropped_blocks_.store(0);
        stall_blocks_.store(0);
        // 诊断埋点：本轮播报结束，复位分段耗时锚点，为下一轮对话重新计时
        diag_voice_stop_us_ = 0;
        diag_first_downlink_us_ = 0;
        diag_first_write_logged_ = false;
        ESP_LOGI(kTag, "tts stop → 恢复上行");
        tts_stop_dedup_.MarkStopHandled();  // AC-166：本轮 stop 已完整处理，后续重复 stop 跳过
    }
}

void XiaozhiApp::OnListenMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    // 服务端下行 listen stop（告别词命中 / 结束会话，见 server core/utils/end_session.py）：
    // 设备据此停止上行并切回 idle（不关闭持久连接，与老工程 application.cc:978 同构）。
    if (json_has_kv(msg.payload.c_str(), "state", "stop")) {
        // 会话未运行：无上行可停、无会话可结束——幂等忽略（服务端双发 / 迟到的
        // listen stop 常态存在，AC-166）。20261129 真机复盘：此前无条件
        // uplink_paused_.store(true)，而 StopChat 在 !running_ 时早退、不复位该标志，
        // 标志跨会话残留毒化下一轮唤醒（新会话 audio_input 在上行抑制门永久短路，
        // 表现为 wake 后零上行、服务端收不到任何音频帧）。
        if (!running_) {
            ESP_LOGD(kTag, "listen stop 忽略：会话未运行（幂等）");
            return;
        }
        ESP_LOGI(kTag, "recv 下行 listen stop → 服务端请求结束会话/切 idle");
        uplink_paused_.store(true);  // 立即停止上行，避免继续喂音频
        if (!speaking_.load()) {
            // 未在播报：直接结束会话、切回 idle 等待下次唤醒。
            // 同 tts stop 的 kEndSession 分支：StopChat 会停掉空闲定时器（超时兜底不再触发），
            // 须显式投 kXiaozhiIdleTimeout（会话退出信号，超时/服务端结束共用口径）驱动状态机迁回钟表。
            StopChat();
            framework::EventBus::Instance().Post(
                kAppEventBase, static_cast<int32_t>(AppEventId::kXiaozhiIdleTimeout), nullptr, 0);
        } else {
            // 正在播告别语：延到 tts stop 分支再结束，确保告别语播完（REQ-16~REQ-19）
            server_end_pending_.store(true);
        }
    }
}

void XiaozhiApp::OnSttMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    ESP_LOGI(kTag, "recv stt: %s", msg.payload.c_str());
}

void XiaozhiApp::OnMcpMessage(const framework::message::IncomingMessage& msg) {
    ResetIdleTimer();
    // 转发给框架层 MCP Server：其 OnMessage 内置 active_ 检查（连接建立即激活后才处理，
    // 满足 REQ-10 连接建立即就绪、不等待 hello）。
    framework::mcp::McpServer::GetInstance().OnMessage(msg.payload);
}

void XiaozhiApp::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    // 示例工具：回显（验证 注册→list→call 链路；具体业务工具由各自模块后续注册）。
    mcp.AddTool(
        "self.ping", "回显输入文本，用于链路探测",
        framework::mcp::PropertyList({framework::mcp::Property("text", framework::mcp::kPropertyTypeString)}),
        [](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            return p["text"].value<std::string>();
        });

    // 「调节声音」MCP 工具：设置设备扬声器音量（0-100，越界自动夹紧），写入 NVS 重启保留，
    // 返回设置后的实际音量。经 device_mcp 由云端 LLM 调用。
    mcp.AddTool(
        "device.set_volume",
        "设置设备扬声器音量（0-100，超出自动夹紧），重启后保留；返回设置后的实际音量",
        framework::mcp::PropertyList(
            {framework::mcp::Property("volume", framework::mcp::kPropertyTypeInteger,
                                     framework::CodecDevice::kDefaultVolume, 0, 100)}),
        [this](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            EnsureCodec();
            if (codec_ == nullptr) {
                return std::string("codec 未就绪");
            }
            const int v = p["volume"].value<int>();
            codec_->SetVolume(v);
            // 持久化到 NVS，重启保留（键名收口 sound_volume::kVolumeKey 单一真相）。
            framework::storage::Storage::nvs().SetInt<int32_t>(sound_volume::kVolumeKey, codec_->volume());
            return codec_->volume();
        });

    // 「设置聊天输出语言」MCP 工具（20261121_ai-settings-relocate，embedded2-api §1.25）：
    // 校验 zh/en 后写 NVS language 键并回执确认值；服务端在移动端设置语言时经本工具
    // 下发（device_mcp 通道）。语言值只存设备端 NVS（服务端零存储），当前会话由服务端
    // 在设置成功后同步连接上下文即时生效，此后经 hello 协商帧上报（ai_language provider）。
    mcp.AddTool(
        "device.set_language",
        "设置设备聊天输出语言（zh/en），写入本地存储重启后保留；返回设置后的确认值",
        framework::mcp::PropertyList(
            {framework::mcp::Property("language", framework::mcp::kPropertyTypeString)}),
        [](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            const std::string language = p["language"].value<std::string>();
            // 接口层拒绝：非清单两值不写键（与纯逻辑校验同口径，AC-12 设备端段）
            if (!ai_language::IsValidLanguage(language)) {
                return std::string("unsupported language");
            }
            framework::storage::Storage::nvs().SetStr(ai_language::kLanguageKey, language.c_str());
            return language;  // 确认值 = 实际写入值（服务端回填移动端选中态）
        });

    // 「查询声音」MCP 工具：读取设备扬声器当前音量真值（20261106_split-device-settings）。
    // 设备侧状态唯一存于 codec_；未恢复时由 EnsureCodec 先行恢复（键缺失/非法回落默认 60）。
    mcp.AddTool(
        "device.get_volume",
        "获取设备扬声器当前音量（0-100）",
        framework::mcp::PropertyList(),
        [this](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            EnsureCodec();
            if (codec_ == nullptr) {
                return std::string("codec 未就绪");
            }
            return codec_->volume();
        });

    // ── 屏幕亮度（20261108 纠正分层）：亮度作为独立 main-app 功能模块自管工具注册与硬件生效，
    //     见 main/screen_brightness/screen_brightness_feature.cc（AC-5 / AC-5a~5c 按板分别生效）。
    brightness_feature_->RegisterMcpTools();

    // ── 氛围灯（20261106_split-device-settings；20261122 两维度改写）：三键整组写入，
    // 任一分量越界/非法整组拒绝。氛围灯只定亮度维度：写入仅更新亮度幅值，不参与亮灭
    // （亮灭由 chat 激活态决定）。
    mcp.AddTool(
        "device.set_ambient_light",
        "设置设备氛围灯颜色（r/g/b 各 0-255 整数，三者均必填）；任一分量越界或缺失将整组拒绝，重启后保留；返回设置后的完整三元组",
        framework::mcp::PropertyList(
            {framework::mcp::Property("r", framework::mcp::kPropertyTypeInteger),
             framework::mcp::Property("g", framework::mcp::kPropertyTypeInteger),
             framework::mcp::Property("b", framework::mcp::kPropertyTypeInteger)}),
        [this](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            const int32_t r = p["r"].value<int>();
            const int32_t g = p["g"].value<int>();
            const int32_t b = p["b"].value<int>();
            if (!ambient_light::IsValidComponent(r) || !ambient_light::IsValidComponent(g) ||
                !ambient_light::IsValidComponent(b)) {
                return std::string("非法氛围灯分量（各须为 0-255 整数），整组拒绝，原值不变");
            }
            // 整组写三键（生产同款模板）：任一键写失败 ⇒ 补偿回滚、整组不落盘（AC-3①）。
            if (!ambient_light::WriteRgbGroup(framework::storage::Storage::nvs(),
                                              ambient_light::Rgb{r, g, b})) {
                return std::string("氛围灯持久化失败，整组不落盘，原值不变");
            }
            ambient_light_setting_.Apply(r, g, b);
            const ambient_light::Rgb v = ambient_light_setting_.value();
            // 批 B3（AC-5 / DEC-5/DEC-6；20261122 两维度改写）：写入成功后经仲裁单点按
            // 两维度模型处理——灯未点亮时零下发（not-lit），会话中表情活跃时重发缩放表情色；
            // 下发失败 / 无灯板均**不判写入失败**（数值与持久化成功为准），
            // 回执以显式标注区分：applied / not-lit / no-lamp / failed。
            const ambient_light::LightOutcome light = PushAmbientAfterWrite(v);
            return std::to_string(v.r) + "," + std::to_string(v.g) + "," + std::to_string(v.b) +
                   " (light=" + ambient_light::ToString(light) + ")";
        });
    mcp.AddTool(
        "device.get_ambient_light",
        "获取设备氛围灯当前真值（r,g,b 各 0-255）；从未写入时返回默认 0,0,0 并标注 default",
        framework::mcp::PropertyList(),
        [this](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            RestoreNumericSettings();
            const ambient_light::Rgb v = ambient_light_setting_.value();
            return std::to_string(v.r) + "," + std::to_string(v.g) + "," + std::to_string(v.b) +
                   (ambient_light_setting_.is_default() ? " (default)" : "");
        });

    // 表情 / 数字人主题包下发（服务端 core/api/emoji_handler.py 的 MCP_EMOJI_TOOL
    // 与 /xiaozhi/xiaozhi/update 共用设备端入口）。user_only：不进 tools/list，
    // 服务端以 skip_has_tool=True 直调（与 self.clock.update_and_reload 同款口径）。
    // 受理前由 App::UpdateDigitalHumanTheme 现取板级网络接口，避免开机钟表态
    // 因 ThemeUpdater 未注入接口而报 "create http"（2026-11-07 moe 真机复盘）。
    mcp.AddUserOnlyTool(
        "self.assets.update_and_reload",
        "下载并热重载数字人主题/表情包：从给定 URL 拉取主题容器，整包校验后写入备份槽、"
        "翻转活动槽并热替换呈现，无需重启。地址为空或已有更新在跑返回错误文本。",
        framework::mcp::PropertyList({
            framework::mcp::Property("url", framework::mcp::kPropertyTypeString),
        }),
        [this](const framework::mcp::PropertyList& p) -> framework::mcp::ReturnValue {
            const std::string url = p["url"].value<std::string>();
            if (url.empty()) {
                return std::string("地址为空，拒绝更新");
            }
            if (main_app_ == nullptr || !main_app_->UpdateDigitalHumanTheme(url.c_str())) {
                return std::string("主题更新未受理（数字人未就绪或已在更新中）");
            }
            return std::string("ok");
        });
}

esp_err_t XiaozhiApp::StartChat(const std::string& wake_word) {
    // 板级就绪后补取 codec（轻量；OPUS 重库改在音频任务栈内打开，见 AudioInput/OutputTask）。
    EnsureCodec();
    // 绑定前置守卫（REQ-30/D20，双保险）：未绑定不允许启动小智——不开会话通道、不上报唤醒词，
    // 仅提示（覆盖 say 等非唤醒入口；唤醒入口已由状态机 WakeTargetState 拦截）。
    if (!Binding::IsBound()) {
        ESP_LOGW(kTag, "设备未绑定，禁止启动小智会话");
        PlayPrompt(PromptId::kNeedBinding);
        return ESP_FAIL;
    }
    const bool is_wake = !wake_word.empty();
    // 交互记忆（F-12/CHK-2）：唤醒受理即一次交互——复位「成功返回已写」one-shot 标志，
    // 本轮首条 llm/emote（成功见证）到达后才写本次时刻（AC-60 读旧上报 → AC-61 成功才写）。
    if (is_wake) {
        interact_success_seen_ = false;
    }
    // V10：每次进入会话复位语音活动检测（重新累计包络，不把上段会话的静音/说话态带进来）。
    speech_vad_reset(&speech_vad_);

    // 会话进行中再次唤醒：先打断（发中止 + 清残留）后重新进入会话（REQ-13 / AC-13）。
    if (is_wake && running_) {
        ESP_LOGI(kWakeTag, "abort (reason=wake_word)");
        AbortSpeaking(AbortReason::kWakeWordDetected);
    }
    // 本地即时反馈必须**先于**云端动作（REQ-9 / AC-8）。
    if (is_wake) {
        GiveLocalAck();
    }

    // 按 C 轴三分支（互斥，REQ-16）：本地反馈与离线兜底至多其一；上报仅就绪分支。
    const CloudState cloud = (ctx_ != nullptr) ? ctx_->net.cloud : CloudState::kCloudDown;
    if (cloud == CloudState::kCloudUp) {
        if (is_wake) {
            ReportToCloud(wake_word);   // REQ-8：上报唤醒词（仅云端就绪分支）
        }
        CancelRevertTimer();            // 进入真实会话：取消任何残留离线暂态表情
        // 会话态基线表情（REQ-19 / AC-19①，实现为倾听平静态）：进入真实会话即呈现倾听基线。
        // AC-110 直连直播：直传主题表情名 LISTENING（原 neutral 经已退役的硬编码映射落 LISTENING，行为等价）。
        ShowEmote("LISTENING");
    } else if (cloud == CloudState::kCloudConnecting) {
        if (is_wake) {
            GiveOfflineFeedback(OfflineKind::kConnecting);  // REQ-11/12：窗口期提示，不改状态
            // 协商中：唤醒词上报挂起，待 kCloudUp 兑现时补发（否则服务端不知情，
            // 会把唤醒词尾音当用户话语送 ASR）。
            pending_wake_report_ = wake_word;
        }
        // 仍占位开运行态（pending 待 kCloudUp 兑现，避免竞态，REQ-13）
    } else {  // kCloudDown：会话未就绪 ≠ 云端不可用（上次会话可能只是被 StopChat 正常关闭，REQ-20）。
        // 先尝试重新协商：OpenSession() 发 hello，协议层自行投 kCloudConnecting（C1），
        // 服务端 hello 回来 ⇒ kCloudUp 兑现 pending；transport 不可达（发送失败）⇒ 才判真离线。
        if (OpenSession()) {
            if (is_wake) {
                GiveOfflineFeedback(OfflineKind::kConnecting);  // REQ-11/12：窗口期提示，不改状态
                pending_wake_report_ = wake_word;  // 会话就绪后补发 wake detect（见 OnEvent kCloudUp）
            }
            pending_listen_ = true;  // 占位：待 kCloudUp 兑现挂起监听（re-wake 早退路径不会走到下方赋值，REQ-13）
        } else if (is_wake) {
            GiveOfflineFeedback(OfflineKind::kUnavailable);  // REQ-10/12：失效期提示 + 暂态表情
            // 修复：离线（无服务）时不再立即回退待机态（PostWakeFailed），否则会话界面仅闪现
            // 即被时钟皮肤覆盖，表现为「wake 切换后不刷新界面」。改为停留在会话态呈现离线提示
            // （crying），由 idle 超时（30s，GetVoiceTimeoutMs）或用户主动退出（say/abort）回退
            // 到 kClock；唤醒失败语义保留（不连云端），仅不强制立即回退。
            running_ = true;
            ResetIdleTimer();
            pending_listen_ = false;
            pending_wake_report_.clear();   // 离线未开会话：唤醒词不补发（避免陈旧唤醒被兑现）
            return ESP_OK;
        }
    }

    // ── 开运行态（就绪即开会话，未就绪挂起待 kCloudUp 兑现，REQ-13）──
    if (running_) {
        // 唤醒本身即用户活跃（REQ-15 口径"超时未活跃"）：必须复位空闲计时，
        // 否则先前活动排下的 30s 定时器会在 re-wake 后立即到期 → kXiaozhiIdleTimeout
        // → 状态回 kClock → stop chat（表现为"wake 后一下子就停"）。
        ResetIdleTimer();
        // re-wake 而链路此刻未就绪：唤醒词上报挂起，待 kCloudUp 兑现时补发（同三分支口径）。
        if (is_wake && cloud != CloudState::kCloudUp) {
            pending_wake_report_ = wake_word;
        }
        // 已在运行（re-wake 或 boot 已占位）：确保采集在跑；云端就绪且仍挂起则立刻兑现。
        if (cloud == CloudState::kCloudUp && !pending_wake_report_.empty()) {
            // 补发唤醒词上报必须先于 listen start：服务端 detect 分支会清 asr_audio，
            // 而后面的 listen start 只复位 VAD 判停状态、不清缓冲。
            ReportToCloud(pending_wake_report_);
            pending_wake_report_.clear();
        }
        if (cloud == CloudState::kCloudUp && pending_listen_) {
            pending_listen_ = false;
            OpenSession();
            xiaozhi_.SendStartListening(ListeningMode::kAutoStop);
            ResetIdleTimer();
        }
        return ESP_OK;
    }
    running_ = true;
    ResetIdleTimer();
    // 防御复位（20261129 真机复盘）：上行暂停 / 服务端收尾挂起不得跨会话残留——
    // 正常链路由 listen stop 幂等忽略分支 + StopChat 复位保障，此处兜底 fresh 会话
    // 起点干净（残留 true 会让 audio_input 抑制门静默吞掉整轮上行）。
    uplink_paused_.store(false);
    server_end_pending_.store(false);
    // 诊断埋点：会话开始时刻（start chat → 首帧上行发出的耗时，定位采集/编码/发送链路延迟）
    diag_uplink_start_us_ = esp_timer_get_time();
    diag_uplink_first_logged_ = false;
    if (cloud == CloudState::kCloudUp) {
        OpenSession();  // 打开会话通道
        xiaozhi_.SendStartListening(ListeningMode::kAutoStop);  // 自动监听（REQ-16）
    } else {
        pending_listen_ = true;  // 会话未就绪：挂起，待 kCloudUp 兑现（避免竞态，REQ-13）
    }
    // 启动上行采集（QEMU：经 MMIO 虚拟声卡接宿主系统声音，design D16）。
    if (codec_ != nullptr) {
        // 宿主侧采集常驻（QEMU REC 不随会话启停），会话开启前积压的历史录音必须先排空，
        // 否则上行前若干秒是"会话开始前"的声音，服务端会先听到一段旧噪声。
        input_flush_.store(true);
        codec_->StartInput(nullptr, nullptr);
    }
    ESP_LOGI(kTag, "start chat (running)");
    return ESP_OK;
}

void XiaozhiApp::StopChat() {
    if (!running_) return;
    running_ = false;
    pending_listen_ = false;
    pending_wake_report_.clear();   // 会话结束：挂起的唤醒词上报作废（不得跨会话补发）
    // V10/V21：会话结束 ⇒ 若上行仍判定在说话，补发停止（归还数字人聆听态），再复位检测态。
    if (speech_vad_.speaking && uplink_speech_listener_) {
        uplink_speech_listener_(false);
    }
    speech_vad_reset(&speech_vad_);
    uplink_paused_.store(false);  // 复位监听暂停，避免下行 listen stop 触发的 StopChat 后下次会话仍被挂起
    server_end_pending_.store(false);
    if (idle_timer_ != nullptr) esp_timer_stop(idle_timer_);
    CancelOfflineHint();  // 20261130_offline-wake-prompt：用户主动退出 / 定时器到点均停播+取消定时器
    ReleaseEmote();  // 释放会话期表情占用（neutral 等）：否则回 kClock 后钟面无法恢复（D-wake-view）
    CancelRevertTimer();  // 会话已结束，任何残留暂态回退定时器一并作废
    CloseSession();  // 关会话（保留传输层连接，不发 goodbye，沿用 REQ-2）
    {
        MutexLock lock(playback_mutex_);
        playback_queue_.clear();  // 丢弃残留下行音频，避免下次进入会话串音（D19）
        decode_queue_.clear();
    }
    if (codec_ != nullptr) {
        codec_->StopInput();
        codec_->StopOutput();
        output_started_ = false;
    }
    ESP_LOGI(kTag, "stop chat (stopped)");
}

bool XiaozhiApp::SendAudio(std::unique_ptr<AudioStreamPacket> packet, bool reset_idle) {
    if (!running_) return false;  // 停止态禁止上行（REQ-13 双保险）
    if (reset_idle) {
        ResetIdleTimer();             // 用户说话视为活跃（仅真实语音帧，见 AudioInputTask）
    }
    return xiaozhi_.SendAudio(std::move(packet));
}

void XiaozhiApp::SendMcpMessage(const std::string& payload) {
    xiaozhi_.SendMcpMessage(payload);
}

void XiaozhiApp::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    // ── 设备事实上报（moecat-home T22）：PMU 事件域与板级语义事件域优先分流 ──
    if (base == framework::kPmuEventBase) {
        OnPmuEvent(id, payload);
        return;
    }
    if (base == framework::kBoardEventBase) {
        OnBoardInteractEvent(id);
        return;
    }
    // ── 共存仲裁输入（批 B3 / DEC-5）：主轴状态切换 → 氛围灯让位 / 恢复 ──
    if (base == framework::kStateEventBase) {
        if (id == framework::kMainStateChanged) {
            const auto* change = framework::PayloadAs<framework::MainStateChange>(payload);
            if (change != nullptr) OnMainStateChanged(change->to);
        }
        return;
    }
    if (base != kAppEventBase) return;
    const auto eid = static_cast<AppEventId>(id);
    if (eid == AppEventId::kCloudUp) {
        // 唤醒词补发（2026-11-27 复盘）：必须先于 listen start——服务端 detect 分支会
        // reset_audio_states() 清掉唤醒词尾音已上行的 asr_audio，而 listen start 只复位
        // VAD 判停状态、不清缓冲；顺序颠倒则唤醒词尾音仍会被 ASR 成文本直送大模型。
        if (running_ && !pending_wake_report_.empty()) {
            ReportToCloud(pending_wake_report_);
            pending_wake_report_.clear();
        }
        // 会话就绪 ⇒ 兑现挂起的「开始监听」并重新计时（REQ-13 / REQ-16）。
        if (running_ && pending_listen_) {
            pending_listen_ = false;
            OpenSession();
            xiaozhi_.SendStartListening(ListeningMode::kAutoStop);
            ResetIdleTimer();
            ShowEmote("LISTENING");  // 窗口期挂起兑现进会话：同样呈现倾听基线表情（REQ-19 / AC-19②；AC-110 直连，原 neutral 经退役映射落 LISTENING）
        }
        // MCP 工具预取下发（REQ-19）：会话就绪后把本地工具声明发给大模型。
        SendMcpMessage(GetMcpToolsPayload());
    } else if (eid == AppEventId::kCloudDown) {
        pending_listen_ = false;  // 会话回落，挂起监听作废
    }
}

// ── 设备事实上报（moecat-home · embedded2-api §1.1~§1.5，任务 T22）──

void XiaozhiApp::OnPmuEvent(int32_t id, const void* payload) {
    const uint64_t now_ms = NowMs();
    DeviceReportPolicy::StateDecision d;
    if (id == static_cast<int32_t>(framework::PmuDevice::kBatt)) {
        // 电量采样（载荷 = BatteryInfo）：载荷缺失不判定（不臆造值，AC-29 口径）。
        const auto* info = framework::PayloadAs<framework::PmuDevice::BatteryInfo>(payload);
        if (info == nullptr) return;
        d = state_policy_.OnSample(info->soc, info->charging, now_ms);
    } else if (id == static_cast<int32_t>(framework::PmuDevice::kChargerIn)) {
        d = state_policy_.OnChargerFlip(true, now_ms);   // 充电器插入（无载荷，翻转即时触发）
    } else if (id == static_cast<int32_t>(framework::PmuDevice::kChargerOut)) {
        d = state_policy_.OnChargerFlip(false, now_ms);  // 充电器拔出
    } else {
        return;
    }
    if (!d.send) return;
    // 链路未连接 → 不上报、不缓存（最新值覆盖语义；恢复后由链路恢复后的下一次 PMU 采样
    // 或服务端上线钩子补发；固件 60s 周期兜底定时器已移除，2026-11-08 回流）。
    if (!CloudReady()) {
        ESP_LOGD(kTag, "链路未就绪：device_state(%d, %d) 暂不上报（待链路恢复后补发）",
                 d.battery, d.charging ? 1 : 0);
        return;
    }
    xiaozhi_.SendDeviceState(d.battery, d.charging);
}

void XiaozhiApp::OnBoardInteractEvent(int32_t id) {
    // 板级互动语义扩展位 → action 名；其余板级事件（唤醒 / 熄屏 / 跳过…）不消费。
    const char* action = BoardInteractionAction(id);
    if (action == nullptr) return;
    // 120ms 同类去重（§1.4：抖动/重复只发一次；判定单点在纯逻辑单元，host 可测）。
    if (!interact_dedup_.Allow(action, NowMs())) {
        ESP_LOGD(kTag, "device_event %s 在 120ms 去重窗口内，丢弃", action);
        return;
    }
    // 链路未连接 → 丢弃（互动为即时事实，不补发，§1.4 失败语义）。
    if (!CloudReady()) {
        ESP_LOGD(kTag, "链路未就绪：device_event(%s) 丢弃（不补发）", action);
        return;
    }
    xiaozhi_.SendDeviceEvent(action);
}

bool XiaozhiApp::CloudReady() const {
    // 云端就绪判定复用（embedded2-api §1.3「链路未连接不发」）：与 StartChat 上报分支同口径
    // —— C 轴 kCloudUp = 会话协商完成（kCloudUp/kCloudDown 由 app_net_state 投影 ctx_.net.cloud）。
    return (ctx_ != nullptr) && (ctx_->net.cloud == CloudState::kCloudUp);
}



uint64_t XiaozhiApp::NowMs() {
    // esp_timer 单调时钟（us → ms）；节流 / 去重统一时间基准。
    return static_cast<uint64_t>(esp_timer_get_time() / 1000LL);
}

void XiaozhiApp::IdleTimerCb(void* arg) {
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self == nullptr) return;
    // 单定时器两档分流（20261123_idle-emote-return，design §3.12）：
    if (app::FireOfStage(self->idle_stage_) == app::IdleFiredAction::kEmoteFallback) {
        // 表情档到点（AC-154/AC-155）：回倾听基线 LISTENING——仅切表情，不退出会话、不投
        // 状态机事件；置位回退状态并续订退出档（剩余 voice_timeout−10s）。
        self->idle_emote_fired_ = true;
        self->ShowEmote("LISTENING");
        const uint32_t voice_timeout_ms =
            static_cast<uint32_t>((self->main_app_ != nullptr) ? self->main_app_->GetVoiceTimeoutMs() : 30000);
        const app::IdleArm arm = app::ArmAfterEmoteFallback(voice_timeout_ms);
        self->idle_stage_ = arm.stage;
        esp_timer_start_once(self->idle_timer_, static_cast<uint64_t>(arm.timeout_ms) * 1000ULL);
        return;
    }
    // 退出档到点 ⇒ 应用**内部自行退出**（REQ-5，既有语义零变更）：先停会话（StopChat），再投
    // kXiaozhiIdleTimeout 由状态机迁回 kClock，管理器据此 Resume(clock)。Stop 由应用内部触发，管理器不主动调 Stop。
    self->StopChat();
    if (self->main_app_ == nullptr) return;
    // 经全局事件总线单例投递（framework::App::Bus() 为 protected，外部订阅者取用单例）。
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kXiaozhiIdleTimeout),
                                         nullptr, 0);
}

void XiaozhiApp::ResetIdleTimer() {
    if (idle_timer_ == nullptr) return;
    // 活跃活动复位（20261123_idle-emote-return AC-154）：表情回退状态清零回表情档，
    // 与既有 30s 空闲计时同基准同复位点；voice_timeout ≤ 10s 时 gate 直接给退出档（零回归）。
    idle_emote_fired_ = false;
    const uint32_t voice_timeout_ms =
        static_cast<uint32_t>((main_app_ != nullptr) ? main_app_->GetVoiceTimeoutMs() : 30000);
    const app::IdleArm arm = app::ArmAfterActivity(idle_emote_fired_, voice_timeout_ms);
    idle_stage_ = arm.stage;
    esp_timer_stop(idle_timer_);
    esp_timer_start_once(idle_timer_, static_cast<uint64_t>(arm.timeout_ms) * 1000ULL);
}

std::string XiaozhiApp::GetMcpToolsPayload() const {
    // 本地 MCP 注册表缺位（D9）：本期返回空工具列表占位，仅打通发送链路。
    // 只返回 **payload**（REQ-45）：type = mcp 与 session_id 由协议层 / 消息通道封装。
    return R"({"tools":[]})";
}

// ── 会话出口转发（唤醒链路复用既有能力，REQ-8 / REQ-13）──

bool XiaozhiApp::IsSessionReady() const {
    return xiaozhi_.IsAudioChannelOpened();
}

bool XiaozhiApp::OpenSession() {
    return xiaozhi_.OpenAudioChannel();
}

void XiaozhiApp::CloseSession() {
    xiaozhi_.CloseAudioChannel();
}

void XiaozhiApp::SendWakeWordDetected(const std::string& word) {
    xiaozhi_.SendWakeWordDetected(word);
}

bool XiaozhiApp::SendUserText(const std::string& text) {
    // 未运行态时自动进入运行态（REQ-9）：等价于用户开始一次对话，开会话通道并挂起监听。
    if (!running_) {
        StartChat("");
    }
    // 会话通道未就绪（仍在协商 / 离线）：无法上行文本，返回失败由调用方提示。
    if (!IsSessionReady()) {
        ESP_LOGW(kTag, "say 失败：会话通道未就绪（云端未连接或协商中）");
        return false;
    }
    ResetIdleTimer();  // 用户说话视为活跃
    xiaozhi_.SendUserText(text);
    return true;
}

void XiaozhiApp::AbortSpeaking(AbortReason reason) {
    xiaozhi_.SendAbortSpeaking(reason);
}

// ── 唤醒响应（合并设计，design §2.6；表现端口随 StartChat 走）──

void XiaozhiApp::GiveLocalAck() {
    ESP_LOGI(kWakeTag, "ack");
    PlayPrompt(PromptId::kAckIAmHere);
}

void XiaozhiApp::GiveOfflineFeedback(OfflineKind kind) {
    if (kind == OfflineKind::kConnecting) {
        PlayPrompt(PromptId::kNetworkConnecting);
    } else {
        PlayPrompt(PromptId::kNetworkUnavailable);
    }
    // 暂态表情：离线提示（REQ-10 / AC-10）。
    // AC-110 直连直播：直传主题表情名 WRONGED（原 crying 经已退役的硬编码映射落 WRONGED，行为等价）。
    ShowEmote("WRONGED");
    offline_emote_active_ = true;
    StartRevertTimer();
    // 20261130_offline-wake-prompt：仅失效分支播本地语音并装载回钟表定时器。
    // kConnecting 窗口期维持既有语义（不播、不计时），避免污染在线链路。
    if (kind == OfflineKind::kUnavailable) {
        StartOfflineHint();
    }
}

// ── 20261130_offline-wake-prompt：离线本地播报 + 10s 回钟表（AC-196~199）──

void XiaozhiApp::StartOfflineHint() {
    namespace gate = offline_prompt_gate;
    // 先清残留定时器/任务（重复唤起不重复装载，AC-199）：此时若本地播报仍占用，
    // 由 CancelOfflineHint 释放；随后再尝试占用，避免"先占后清"自相抵消。
    CancelOfflineHint();
    // 占用门控：服务端 TTS 正占用 codec 时不抢占本地提示（在线分支零影响）。
    gate::Owner expected = gate::Owner::kNone;
    if (!codec_owner_.compare_exchange_strong(expected, gate::Owner::kLocalHint)) {
        ESP_LOGW(kWakeTag, "离线提示跳过：codec 已被占用");
        // 降级仍要保证回钟表：播报未起，直接装载定时器。
        ArmOfflineReturn();
        return;
    }
    // 有界等待旧播报任务退出（20261201_opus-dec-lifecycle AC-202①）：CancelOfflineHint 只置
    // 标志，旧任务收尾（close 解码器 + DeleteWithCaps）在自身任务内完成；未退出就复用成员
    // offline_decoder_ 拉新任务，旧任务收尾 close+置空会清掉新任务句柄 → decode 拿到 NULL
    // （真机 handle(0) 根因之一）。超预算则降级：跳过本轮播报、仅装 10s 定时器（AC-197 降级支）。
    {
        namespace lc = app::opus_dec_lifecycle;
        uint32_t waited_ms = 0;
        for (;;) {
            const lc::RestartDecision d =
                lc::DecideRestart(offline_hint_exited_.load(), waited_ms);
            if (d == lc::RestartDecision::kLaunch) break;
            if (d == lc::RestartDecision::kDegradeArmOnly) {
                ESP_LOGW(kWakeTag, "离线提示降级：旧播报任务 %u ms 未退出，仅装载回钟表定时器",
                         static_cast<unsigned>(waited_ms));
                codec_owner_.store(gate::Owner::kNone);
                ArmOfflineReturn();
                return;
            }
            vTaskDelay(DelayTicks(1));  // 事件上下文有界让出，10ms/tick（CONFIG_FREERTOS_HZ=100）
            waited_ms += pdTICKS_TO_MS(1);
        }
    }
    offline_hint_cancel_.store(false);

    // assets ogg 整段预读（AC-201，20261201_offline-prompt-asset-ogg）：本函数在事件任务
    // 片内栈执行，读 flash 只允许片内栈（vadnet/wakenet 红线）；产物 ≤8KB 经成员
    // offline_prompt_data_ 交播报任务内存解码——等待门控（AC-202①）保证旧任务已退出，
    // 此刻对该缓冲无并发读写。失败沿用 F-28 降级支：日志 + 表情，定时器仍 10s 装载。
    if (!offline_prompt_asset::ReadOgg(&offline_prompt_data_)) {
        ESP_LOGW(kWakeTag, "离线提示降级：assets ogg 读取失败，日志+表情");
        ShowEmote("WRONGED");
        codec_owner_.store(gate::Owner::kNone);
        ArmOfflineReturn();
        return;
    }

    EnsureCodec();  // 仅补取 codec（轻量）；解码器在播报任务充裕栈内打开
    if (codec_ == nullptr) {
        ESP_LOGW(kWakeTag, "离线提示降级：codec 未就绪，仅日志+表情");
        codec_owner_.store(gate::Owner::kNone);
        ArmOfflineReturn();  // AC-196 降级支：失败也装载定时器
        return;
    }

    offline_hint_exited_.store(false);
    framework::task::TaskSpec spec{"offline_hint", 8192 * 5, 3, -1,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(spec, OfflineHintTaskCb, this, &offline_hint_task_)) {
        ESP_LOGE(kWakeTag, "离线提示任务创建失败（PSRAM 栈 40KB），降级日志");
        codec_owner_.store(gate::Owner::kNone);
        offline_hint_exited_.store(true);
        ArmOfflineReturn();
    }
}

void XiaozhiApp::OfflineHintTaskCb(void* arg) {
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self != nullptr) self->OfflineHintTask();
    if (self != nullptr) self->offline_hint_exited_.store(true);
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void XiaozhiApp::OfflineHintTask() {
    namespace gate = offline_prompt_gate;
    bool ok = true;
    // 内存 OGG→PCM 解码（AC-201）：esp_audio_simple_dec（含 OGG 容器解析）全部在本
    // PSRAM 充裕栈任务内执行（无 flash 读，pre_skip 已由资产门面丢弃）；取消/输出异常
    // 经 on_pcm 返回 false 中止（AC-197 打断支）。
    const bool decoded = offline_prompt_asset::DecodeToPcm(
        offline_prompt_data_, [this, &ok](const int16_t* samples, size_t count) -> bool {
            if (offline_hint_cancel_.load()) {
                ok = false;
                return false;
            }
            if (!output_started_) {
                codec_->StartOutput(nullptr, nullptr);
                output_started_ = true;
            }
            // 连续投递，靠 codec ring 的背压自然限速：写不进就短让出等 consumer 消费，
            // 写进了立刻写下一帧，保证 ring 始终有水。
            // 教训（2026-11-30 用户「声音很卡」）：初稿每帧后 vTaskDelay(60ms) 做 pacing，
            // 但 consumer 是连续 16kHz 消费，60ms 空窗使 ring 每帧见底 → 播放断续卡顿。
            int sent = 0;
            int idle = 0;
            while (sent < static_cast<int>(count) && !offline_hint_cancel_.load()) {
                const int written =
                    codec_->Write(const_cast<int16_t*>(samples) + sent,
                                  static_cast<int>(count) - sent);
                if (written > 0) {
                    sent += written;
                    idle = 0;
                } else if (++idle < 200) {
                    vTaskDelay(DelayTicks(2));  // ring 满：让 consumer 消费 2ms 再试，不丢样本
                } else {
                    ok = false;  // 长时间写不进，判定输出异常降级
                    return false;
                }
            }
            return !offline_hint_cancel_.load();  // false 即中止解码循环
        });
    if (!decoded && ok) {
        ESP_LOGE(kWakeTag, "离线提示 OGG 解码失败，降级");
        ok = false;
    }
    if (codec_ != nullptr && output_started_) {
        codec_->StopOutput();
        output_started_ = false;
    }
    // offline_hint_task_ 不清写：Launch 出参由新一次 Launch 覆盖，此处置空会与新任务写值竞态。
    codec_owner_.store(gate::Owner::kNone);
    ESP_LOGI(kWakeTag, "离线提示播报%s", ok ? "完成" : "提前结束");
    // 播报结束才装载 10s 定时器（AC-197）；失败/取消也装载，保证回钟表（AC-196 降级支）。
    ArmOfflineReturn();
}

void XiaozhiApp::ArmOfflineReturn() {
    if (offline_return_timer_ == nullptr) {
        esp_timer_create_args_t args{};
        args.callback = &OfflineReturnTimerCb;
        args.arg = this;
        args.name = "xiaozhi_offline_return";
        args.skip_unhandled_events = true;
        if (esp_timer_create(&args, &offline_return_timer_) != ESP_OK) {
            ESP_LOGE(kWakeTag, "创建离线回钟表定时器失败");
            return;
        }
    }
    const auto arm = offline_prompt_gate::ArmReturn();
    esp_timer_stop(offline_return_timer_);
    esp_timer_start_once(offline_return_timer_, static_cast<uint64_t>(arm.timeout_ms) * 1000ULL);
    ESP_LOGI(kWakeTag, "离线提示回钟表定时器已装载 %u ms", arm.timeout_ms);
}

void XiaozhiApp::OfflineReturnTimerCb(void* arg) {
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self == nullptr) return;
    self->StopChat();  // 内含 CancelOfflineHint + 既有 Stop 语义
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kXiaozhiIdleTimeout),
                                         nullptr, 0);
}

void XiaozhiApp::CancelOfflineHint() {
    offline_hint_cancel_.store(true);  // 任务内检查后自行收尾（ decoder/StopOutput）
    if (offline_return_timer_ != nullptr) esp_timer_stop(offline_return_timer_);
    offline_prompt_gate::Owner cur = offline_prompt_gate::Owner::kLocalHint;
    codec_owner_.compare_exchange_strong(cur, offline_prompt_gate::Owner::kNone);
}

void XiaozhiApp::ReportToCloud(const std::string& word) {
    ESP_LOGI(kWakeTag, "send wake word detected: %s", word.c_str());
    // 交互记忆（F-12/AC-60）：唤醒受理读旧值 → 随 listen.detect 追加 last_interaction 上报；
    // 先读后报（顺序颠倒即失败，host 纯逻辑锁死）。写新值在成功返回后的下行处理里（DEC-1）。
    const auto snap = interaction_memory::Load();
    interact_mood_ = snap.last_mood;
    xiaozhi_.SendWakeWordDetected(
        word, interaction_memory::BuildReportFragment(snap.has_act, snap.last_act));
}

void XiaozhiApp::PostWakeFailed() {
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kWakeFailed),
                                         nullptr, 0);
}

void XiaozhiApp::StartRevertTimer() {
    if (revert_timer_ == nullptr) {
        const esp_timer_create_args_t args = {
            .callback = &XiaozhiApp::RevertTimerCallback,
            .arg = this,
            .dispatch_method = ESP_TIMER_TASK,
            .name = "wake_revert",
            .skip_unhandled_events = true,
        };
        if (esp_timer_create(&args, &revert_timer_) != ESP_OK) {
            revert_timer_ = nullptr;
            return;
        }
    }
    esp_timer_stop(revert_timer_);   // 未启动时返回错误，无副作用，忽略
    (void)esp_timer_start_once(revert_timer_, kRevertDelayUs);
}

void XiaozhiApp::CancelRevertTimer() {
    if (revert_timer_ != nullptr) {
        esp_timer_stop(revert_timer_);
    }
    offline_emote_active_ = false;
}

void XiaozhiApp::RevertTimerCallback(void* arg) {
    // 回调在定时器任务上下文：只打日志 + 置标志，不得阻塞（design.md §T12）。
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self == nullptr || !self->offline_emote_active_) {
        return;
    }
    self->offline_emote_active_ = false;
    self->ReleaseEmote();   // 30 秒后释放画面，钟面由钟表应用自行恢复（AC-10 / D-wake-view）
}

// ── 应用生命周期（app-manager REQ-8）──

esp_err_t XiaozhiApp::Start() {
    StartChat(pending_wake_word_);
    pending_wake_word_.clear();
    return ESP_OK;
}

esp_err_t XiaozhiApp::Stop() {
    StopChat();
    return ESP_OK;
}

esp_err_t XiaozhiApp::Pause() {
    // 后台暂停：本期无"保留上下文"语义，等同停会话（REQ-8）。
    StopChat();
    return ESP_OK;
}

esp_err_t XiaozhiApp::Resume() {
    StartChat(pending_wake_word_);
    pending_wake_word_.clear();
    return ESP_OK;
}

framework::MainState XiaozhiApp::State() const {
    return app::kAiChatting;
}

// ── 音频编解码与采集/播放任务（D19/REQ-28/REQ-29）──

// 开机整组恢复数值设置（20261106_split-device-settings）：亮度 / 氛围灯 / 音量。
// 前置：framework::storage::Storage::Init() 已完成（framework::App::Init 编排，先 Init 后取用）；
// 存储失败仅降级不阻断启动（docs/storage.md）。幂等。
// 本函数只在片内栈上下文执行（Init 步③ / fw_evt 事件循环 / MCP 回调），可安全读 NVS；
// 音频任务是 PSRAM 栈，其调用链禁读 flash（2026-11-10 关 cache 断言复盘）。
void XiaozhiApp::RestoreNumericSettings() {
    if (numeric_settings_restored_) return;
    numeric_settings_restored_ = true;
    auto& nvs = framework::storage::Storage::nvs();
    // 屏幕亮度：交由亮度功能模块自管 NVS 恢复 + 硬件生效（AC-5 / AC-5a~5c）。
    brightness_feature_->Restore();
    // 氛围灯：整组读三键，任一键缺失/非法 ⇒ 整组回落默认 (0,0,0)，不部分恢复（防跨次拼接）。
    {
        int32_t stored[3] = {0, 0, 0};
        bool has[3] = {false, false, false};
        const char* keys[3] = {ambient_light::kAmbientLightRKey, ambient_light::kAmbientLightGKey,
                               ambient_light::kAmbientLightBKey};
        for (int i = 0; i < 3; ++i) {
            has[i] = nvs.GetInt<int32_t>(keys[i], &stored[i]) == ESP_OK;
        }
        ambient_light_setting_.Restore(stored, has);
    }
    // 音量：开机在此读回并缓存，codec 就绪后由 EnsureCodec() 纯内存应用（重启保留音量设置）。
    // 键缺失/存储值非法 ⇒ 回落默认 60（sound-volume AC-2①/AC-3③）；合法值原样缓存。
    int32_t saved = framework::CodecDevice::kDefaultVolume;
    const bool has_saved = nvs.GetInt<int32_t>(sound_volume::kVolumeKey, &saved) == ESP_OK;
    (void)sound_volume::ResolveStoredVolume(saved, has_saved, &restored_volume_);
}

// ── 氛围灯硬件下发共存仲裁（20261106_split-device-settings 批 B3，DEC-5/DEC-6）──

ambient_light::LightOutcome XiaozhiApp::PushAmbientAfterWrite(const ambient_light::Rgb& v) {
    if (ambient_light_ctrl_ == nullptr) return ambient_light::LightOutcome::kNoLamp;
    const MutexLock lock(light_mutex_);   // 单写入者：与状态切换路径互斥（IP-2⑤ 生产对应）
    return ambient_light_ctrl_->OnAmbientWritten(v);  // 两维度：只更新亮度，不触发点灯
}

// F-17（emoji-ambient-link）：表情呈现落点 → 12 预设表情名 → RGB → 共存仲裁器下发。
// 经 light_mutex_ 串行化（与状态切换/用户色路径单写入者互斥，IP-2⑤ 生产对应）。
void XiaozhiApp::OnEmotionColorPushed(const char* emotion_name) {
    if (ambient_light_ctrl_ == nullptr || emotion_name == nullptr) return;
    ambient_light::Rgb rgb{};
    if (!ambient_light::EmotionRgbByName(emotion_name, &rgb)) return;  // 未知名/空：忽略
    const MutexLock lock(light_mutex_);
    ambient_light_ctrl_->PushEmotion(rgb);
}

void XiaozhiApp::OnMainStateChanged(framework::MainState to) {
    if (ambient_light_ctrl_ == nullptr) return;
    {
        const MutexLock lock(light_mutex_);
        ambient_light_ctrl_->OnStateChanged(to);   // 亮灭维度：chat 激活切出口径不变
    }
    EnsureAmbientBootPush();   // 板级就绪后补启动恢复（幂等；未就绪等下一次状态事件）
}

void XiaozhiApp::EnsureAmbientBootPush() {
    if (ambient_boot_pushed_) return;
    // 板级未就绪（Init 步③时 GetBoard()==nullptr）⇒ 等下一次状态事件再试（主轴必迁出 Booting）。
    if (main_app_ == nullptr || main_app_->GetBoard() == nullptr) return;
    if (ambient_light_ctrl_ == nullptr) return;
    ambient_boot_pushed_ = true;
    // 启动恢复链（C-2）：存储 Init → 整组读键恢复亮度幅值与数值（缺失即默认 (0,0,0)＝灭）。
    RestoreNumericSettings();
    const MutexLock lock(light_mutex_);
    ambient_light_ctrl_->OnRestored(ambient_light_setting_.value());
}

void XiaozhiApp::EnsureCodec() {
    // Init 阶段板级未就绪（GetBoard()==nullptr），codec_ 当时取不到；此处按需补取板级已就绪的 codec。
    // 仅取指针、不触碰 OPUS 重库，轻量安全，可在任意任务栈调用。
    if (codec_ == nullptr && main_app_ != nullptr && main_app_->GetBoard() != nullptr) {
        codec_ = main_app_->GetBoard()->GetCodec();
    }
    // 首次取到 codec 时应用开机恢复的持久化音量（重启保留「调节声音」设置）。
    // 本函数会被 PSRAM 栈的 audio_input/audio_output 任务循环调用，此处必须保持纯内存：
    // NVS 读已前置到 RestoreNumericSettings()（Init / fw_evt 片内栈上下文）。若在 PSRAM 栈上读
    // NVS，esp_flash_read 临时关 cache 会触发 assert(esp_task_stack_is_sane_cache_disabled()) 并复位
    // （2026-11-10「进入睡眠模式触发重启」复盘）。键缺失/非法已在缓存时回落默认 60（AC-2①/AC-3③）。
    if (codec_ != nullptr && !volume_restored_) {
        volume_restored_ = true;
        codec_->SetVolume(restored_volume_);
        ESP_LOGI(kTag, "恢复持久化音量: %d", codec_->volume());
    }
}

void XiaozhiApp::EnsureAudioReady() {
    // 取 codec（轻量）+ 打开 OPUS 重库（esp_opus_enc/dec_open 栈开销大）。
    // 调用方必须在本任务有足够栈（推荐在音频采集/播放任务栈内调用，见 AudioInput/OutputTask
    // 循环开头）；切勿在小栈的事件/网络回调任务中调用，否则撑爆栈破坏 TCB 致调度器 panic。
    EnsureCodec();
    if ((opus_encoder_ == nullptr || !session_decoder_guard_.HasDecoder()) && codec_ != nullptr) {
        OpenAudioCodec();
    }
}

bool XiaozhiApp::OpenAudioCodec() {
    if (codec_ == nullptr) return false;
    // 编码器：16kHz / mono / 60ms（与 XiaozhiConfig 及 hello 声明一致）。
    esp_opus_enc_config_t enc_cfg = {};
    enc_cfg.sample_rate = 16000;
    enc_cfg.channel = 1;
    enc_cfg.bits_per_sample = 16;
    enc_cfg.bitrate = 20000;
    enc_cfg.frame_duration = ESP_OPUS_ENC_FRAME_DURATION_60_MS;
    enc_cfg.application_mode = ESP_OPUS_ENC_APPLICATION_VOIP;
    // complexity 5→2→0： SILK NSQ 计算量随 complexity 陡增，即便下沉到独立任务，
    // 2 仍会让单帧编码占满 core 0 饿死 IDLE0。取 0（最低）把单帧计算压到最小，
    // 20kbps VOIP 场景对可懂度影响可接受；QEMU 下实测再决定是否回退。
    enc_cfg.complexity = 0;
    enc_cfg.enable_fec = false;
    enc_cfg.enable_dtx = false;
    enc_cfg.enable_vbr = false;
    esp_audio_err_t ret = esp_opus_enc_open(&enc_cfg, sizeof(enc_cfg), &opus_encoder_);
    if (ret != ESP_AUDIO_ERR_OK || opus_encoder_ == nullptr) {
        ESP_LOGE(kTag, "OPUS 编码器打开失败 (%d)", ret);
        opus_encoder_ = nullptr;
    } else {
        esp_opus_enc_get_frame_size(opus_encoder_, &encoder_frame_size_, &encoder_outbuf_size_);
        ESP_LOGI(kTag, "OPUS 编码器就绪 (in=%d out=%d)", encoder_frame_size_, encoder_outbuf_size_);
    }
    // 解码器：默认 16kHz / 60ms（下行参数变化后由 ReopenDecoder 重建）。
    ReopenDecoder(kPlaybackSampleRate, 60);
    return opus_encoder_ != nullptr && session_decoder_guard_.HasDecoder();
}

void XiaozhiApp::CloseAudioCodec() {
    audio_tasks_running_ = false;
    // 等待采集/播放/编码三任务确认退出后再 close 编码器，杜绝编码任务仍在
    // esp_opus_enc_process 时编码器被并发释放（UAF）。单帧编码耗时已因 complexity=2 收敛，
    // 但留足 500ms 上限（QEMU 下最坏情况兜底），超时则记录告警。
    for (int i = 0; i < 100 &&
         !(input_task_exited_.load() && output_task_exited_.load() && opus_task_exited_.load());
         ++i) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (!opus_task_exited_.load()) {
        ESP_LOGW(kTag, "opus_codec 退出超时：仍有编码任务在途，延后释放编码器");
    }
#ifdef XIAOZHI_AEC_CAPABLE
    // 释放 AFE（停 fetch 任务 + 销毁 AFE 实例 + 清队列与互斥）。
    if (afe_engine_ != nullptr) {
        afe_engine_->Stop();
        afe_engine_.reset();
    }
    if (afe_mutex_ != nullptr) {
        vSemaphoreDelete(afe_mutex_);
        afe_mutex_ = nullptr;
    }
    afe_frame_queue_.clear();
#endif
    {
        MutexLock lock(playback_mutex_);
        playback_queue_.clear();
        decode_queue_.clear();
    }
    if (opus_encoder_ != nullptr) {
        esp_opus_enc_close(opus_encoder_);
        opus_encoder_ = nullptr;
    }
    // 会话解码器 close 经同锁守卫（AC-202③）：CloseAudioCodec 已等三任务退出，此处仍有界
    // 持锁防与迟到的 decode 交错；三任务超时兜底路径下同样保证不悬空调用。
    session_decoder_guard_.Reopen([](void* old) -> void* {
        if (old != nullptr) esp_opus_dec_close(old);
        return nullptr;
    });
    // 上行队列互斥：三任务已确认退出（或超时兜底），此时清理安全。
    if (uplink_pcm_mutex_ != nullptr) {
        MutexLock lock(uplink_pcm_mutex_);
        uplink_pcm_queue_.clear();
        vSemaphoreDelete(uplink_pcm_mutex_);
        uplink_pcm_mutex_ = nullptr;
    }
    input_task_ = nullptr;
    output_task_ = nullptr;
    opus_task_ = nullptr;
    output_started_ = false;
}

void XiaozhiApp::ReopenDecoder(int sample_rate, int frame_duration_ms) {
    // close-重建收敛同锁守卫（AC-202③）：ReopenDecoder 可能被 AudioInputTask（EnsureAudioReady
    // → OpenAudioCodec）与 AudioOutputTask（DecodePacketToPlayback）并发触发——旧实现无锁
    // close/置空/重开，与 decode 调用间存在 TOCTOU（真机 handle(0) 根因之二）。cfg 在锁外
    // 构造；close 旧句柄 + open 新句柄 + 元数据更新整体持锁，一次完成。
    esp_opus_dec_cfg_t cfg = {};
    cfg.sample_rate = static_cast<uint32_t>(sample_rate > 0 ? sample_rate : 16000);
    cfg.channel = 1;
    cfg.self_delimited = false;
    switch (frame_duration_ms) {
        case 2:   cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_2_5_MS; break;
        case 5:   cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_5_MS; break;
        case 10:  cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_10_MS; break;
        case 20:  cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_20_MS; break;
        case 40:  cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_40_MS; break;
        case 80:  cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_80_MS; break;
        case 100: cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_100_MS; break;
        case 120: cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_120_MS; break;
        default:  cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_60_MS; break;
    }
    session_decoder_guard_.Reopen([&](void* old) -> void* {
        if (old != nullptr) {
            esp_opus_dec_close(old);
        }
        void* dec = nullptr;
        const esp_audio_err_t ret = esp_opus_dec_open(&cfg, sizeof(cfg), &dec);
        if (ret != ESP_AUDIO_ERR_OK || dec == nullptr) {
            ESP_LOGE(kTag, "OPUS 解码器打开失败 (%d, %dHz/%dms)", ret, sample_rate, frame_duration_ms);
            return nullptr;
        }
        decoder_sample_rate_ = static_cast<int>(cfg.sample_rate);
        decoder_frame_ms_ = frame_duration_ms;
        decoder_frame_size_ = static_cast<int>(cfg.sample_rate) / 1000 * frame_duration_ms;
        ESP_LOGI(kTag, "OPUS 解码器就绪 (%dHz/%dms, %d 样本/帧)",
                 decoder_sample_rate_, decoder_frame_ms_, decoder_frame_size_);
        return dec;
    });
}

void XiaozhiApp::EnqueueDownlinkPacket(std::unique_ptr<AudioStreamPacket> packet) {
    // 下行回调（WS 接收任务栈，栈小）：只做入队，绝不在此解码——esp_opus_dec_decode 栈开销
    // 大，曾把 WS 接收任务（tcp_receive）撑爆（panic: stack overflow）。解码统一移到
    // AudioOutputTask 充裕栈内（对齐老 embedded：WS 回调入 decode 队列、opus_codec 任务解码）。
    if (packet == nullptr || !running_) return;
    {
        MutexLock lock(playback_mutex_);
        // 有界积压：队列原只 push_back 无上限，WS 下行突发 / 解码任务被抢占时每个包都带一份
        // OPUS payload 堆缓冲，积压即堆占用无界增长。超限丢弃队首最旧包（旧音频播放价值最低），
        // 与播放队列"超限丢最旧"口径一致；上限判定抽为纯函数见 audio_backlog.h（host 单测锁死）。
        while (decode_queue_should_evict_oldest(decode_queue_.size(), kDecodeQueueMaxPackets) &&
               !decode_queue_.empty()) {
            decode_queue_.pop_front();
            const int dropped = ++dropped_decode_packets_;
            if (dropped <= 3 || (dropped % 20 == 0)) {
                ESP_LOGW(kTag, "待解码音频积压超 %u 包，丢弃最旧包；累计丢弃 %d 包",
                         static_cast<unsigned>(kDecodeQueueMaxPackets), dropped);
            }
        }
        decode_queue_.push_back(std::move(packet));
        // 诊断埋点：本轮首个下行音频包入队时刻（下行首包入队→实际写出 = 解码/播放链路延迟）
        if (diag_first_downlink_us_ == 0) {
            diag_first_downlink_us_ = esp_timer_get_time();
        }
    }
    ResetIdleTimer();  // 收到下行音频视为活跃（REQ-15）
}

void XiaozhiApp::DecodePacketToPlayback(std::unique_ptr<AudioStreamPacket> packet) {
    // 重解码：仅可在音频任务（AudioOutputTask）栈内调用，不可在 WS 回调/事件任务调用。
    if (packet == nullptr || codec_ == nullptr) return;
    // 下行 TTS 统一按播放采样率解码：OPUS 解码器可直接输出 8/12/16/24/48kHz 任一采样率，
    // 与服务端编码采样率无关。故服务端下发 24kHz 等时也解成 16kHz，与 codec 播放速率
    // （各板固定 16kHz）一致，避免播放变慢变调；只有帧长变化才需重建解码器。
    if (decoder_sample_rate_ != kPlaybackSampleRate || packet->frame_duration != decoder_frame_ms_) {
        if (packet->sample_rate != kPlaybackSampleRate) {
            ESP_LOGI(kTag, "下行 %dHz → 按 %dHz 解码播放", packet->sample_rate, kPlaybackSampleRate);
        }
        ReopenDecoder(kPlaybackSampleRate, packet->frame_duration);
    }
    if (packet->payload.empty()) return;
    // 检查与调用原子化（AC-202③）：句柄有效性判定 + esp_opus_dec_decode 在守卫锁内一次性
    // 完成——旧实现"先空判再 decode"，两步之间解码器可被并发 ReopenDecoder/CloseAudioCodec
    // close 置空，decode 拿到 NULL（真机 handle(0)）。解码得 PCM 出锁后再入播放队列，
    // 避免 guard 锁与 playback_mutex_ 嵌套。
    std::vector<int16_t> pcm(static_cast<size_t>(decoder_frame_size_) * 2);
    std::vector<int16_t> decoded;
    const bool dispatched = session_decoder_guard_.WithDecoder([&](void* dec) {
        esp_audio_dec_in_raw_t raw = {};
        raw.buffer = packet->payload.data();
        raw.len = static_cast<uint32_t>(packet->payload.size());
        raw.consumed = 0;
        esp_audio_dec_out_frame_t out = {};
        out.buffer = reinterpret_cast<uint8_t*>(pcm.data());
        out.len = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
        out.decoded_size = 0;
        esp_audio_dec_info_t info = {};
        const esp_audio_err_t dec_ret = esp_opus_dec_decode(dec, &raw, &out, &info);
        if (dec_ret != ESP_AUDIO_ERR_OK || out.decoded_size == 0) {
            ESP_LOGW(kTag, "下行音频解码失败 ret=%d size=%u", (int)dec_ret, (unsigned)out.decoded_size);
            return;
        }
        pcm.resize(out.decoded_size / sizeof(int16_t));
        decoded = std::move(pcm);
    });
    if (!dispatched) {
        // 解码器未打开（open 失败/尚未装配）：本帧丢弃，与旧空判路径行为一致
        ESP_LOGW(kTag, "下行音频解码跳过：解码器未就绪");
        return;
    }
    if (!decoded.empty()) {
        MutexLock lock(playback_mutex_);
        playback_queue_.push_back(std::move(decoded));
    }
}

void XiaozhiApp::AudioInputTaskCb(void* arg) {
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self != nullptr) self->AudioInputTask();
    if (self != nullptr) self->input_task_exited_.store(true);
    // 经 Launch(WithCaps) 创建的 PSRAM 栈任务：走 caps 版删除门面回收栈/TCB。
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void XiaozhiApp::AudioOutputTaskCb(void* arg) {
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self != nullptr) self->AudioOutputTask();
    if (self != nullptr) self->output_task_exited_.store(true);
    // 同上：注销总账 + caps 版删除，杜绝裸自删泄漏。
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void XiaozhiApp::OpusCodecTaskCb(void* arg) {
    auto* self = static_cast<XiaozhiApp*>(arg);
    if (self != nullptr) self->OpusCodecTask();
    if (self != nullptr) self->opus_task_exited_.store(true);
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void XiaozhiApp::AudioInputTask() {
    constexpr int kSamplesPerFrame = 16000 * 60 / 1000;  // 960 样本/帧（60ms@16kHz）
    constexpr int kChunkSamples = 320;                   // 单次读取上限（20ms）
    constexpr int kMaxBuffered = kSamplesPerFrame * 2;   // 累积缓冲上限：超出丢最旧，避免积压把延迟越拉越长
    // 帧累积缓冲：宿主按真实采样时钟推流，单次 Read 多为短读（远不足 960）。早期实现把短读
    // 直接当整帧编码（不足部分补零）⇒ ①上行帧绝大多数是零、语音被稀释；②发送节奏由任务循环
    // 速度（~10ms/帧）而非真实时钟（60ms/帧）决定 ⇒ 音频被快进数倍，服务端 VAD/ASR 完全听不懂。
    // 修正为：只累积真实到达的样本，攒满一整帧才编码上送，短读不补零、不成帧不发送。
    std::vector<int16_t> acc;
    acc.reserve(kMaxBuffered);
    std::vector<int16_t> pcm(kSamplesPerFrame);
    // 采集缓冲按最大通道数（2 = mic + 播放参考交织）预分配；实际读取长度按循环内
    // 运行时能力 channels 截取。
    std::vector<int16_t> chunk(static_cast<size_t>(kChunkSamples) * 2);

    while (audio_tasks_running_) {
        EnsureAudioReady();  // 在音频任务充裕栈内打开 OPUS（esp_opus_enc_open 栈开销大）
#ifdef XIAOZHI_AEC_CAPABLE
        // 采集通道数（F-18/T-22~T-23 + F-9 qemu 扩板）：AEC 板为 2（麦克风 + 播放参考
        // 交织），无参考/退化板为 1。qemu 板能力为运行时协商（codec CTRL b3 探测，旧
        // QEMU 二进制退化 mono），waveshare/moe 板恒 2 —— 统一经 codec 自报通道数取值，
        // 保证「AFE 装配 / 交织读取 / flush 与上行抑制丢弃口径」三处一致（AC-14 退化
        // 不得错配流格式）。
        const int channels = (codec_ != nullptr) ? codec_->input_channels() : 1;
        // AFE 初始化（仅采集任务执行一次，避免多任务竞态建两个 fetch 任务）。
        // 仅会话期（running_）创建：① 空闲期引擎本就无产出，defer 省内存；② 2026-11-22
        // 真机复盘——boot 期 codec 先于板级 wake 设备就绪时引擎被抢跑创建，其 Init 曾在
        // PSRAM 栈任务里读 flash（esp_srmodel_init 目录扫描）触发关 cache 断言复位；defer
        // 到会话期后 wake 单例必已物化，配合引擎内 get_static_srmodels() 零 IO 解析双保险。
        if (running_ && afe_engine_ == nullptr && codec_ != nullptr) {
            InitAfeEngine();
        }
#else
        // 非 AEC 编译：通道数也按 codec 运行时自报取值（StartInput 的打开通道数跟随
        // BOARD_AUDIO_INPUT_REFERENCE，与本宏独立）——硬编码 1 会在 reference 开启的
        // 板上按 1 通道读 TDM 交织流，取到错位/静音通道（真机 20261130：rms≈16、
        // VAD 永不起音、上行链路活但 ASR 失效）。
        const int channels = (codec_ != nullptr) ? codec_->input_channels() : 1;
#endif
        if (!running_ || codec_ == nullptr || opus_encoder_ == nullptr) {
            // 20261130 真机复盘（回退 32e4e3e7 修复①「会话空闲释放 AFE 引擎」）：
            // 空闲释放 + 会话期懒建改变了会话启动时序（懒建 boot 同步阻塞采集任务
            // 最多 8s），与播放期裸麦检测启停（SetPlaying 边沿 → Start/StopDetection
            // → StopInput → esp_codec_dev_close 无引用计数）交错时把会话 RX 一并关闭
            // → codec_->Read 恒失败（静默）→ 上行零帧 → 服务端零 VAD、30s byebye。
            // 真机对照实验：关闭 AFE 编译参数（不建引擎）链路立即恢复。
            // 恢复引擎常驻（旧固件行为）；音乐态打断装配的片内内存不足问题后续以
            // 正确方案重做（boot 空闲期预建 / 共享 codec 引用计数），不在本处堵。
            vTaskDelay(DelayTicks(10));
            acc.clear();
            continue;
        }
        // 上行抑制门控（20261128 回退 / AC-170、AC-171）：播报期（真在播音频）无条件抑制，
        // 不论板型与 AEC 能力——F-18 播报期全双工已撤销；思考期/空闲（playing_=false）放行上行
        // 支持插话打断在途 LLM。aec_capable 参数恒传 false（门控决策已忽略该参数）。
        // 病态抑制诊断（20261129 真机复盘，边沿触发防刷屏；仅本采集任务触碰）：
        // 会话运行、非播报（playing=0）却处上行暂停（paused=1）= 标志复位链路异常，
        // 历史上由 listen stop 残留毒化引发（表现为 wake 后零上行、无任何日志）。
        static bool s_pause_diag_warned = false;
        if (!s_pause_diag_warned && !playing_.load() && uplink_paused_.load()) {
            s_pause_diag_warned = true;
            ESP_LOGW(kTag, "上行抑制异常：会话运行但非播报即暂停（playing=0 paused=1），核查 listen stop / tts stop 复位链路");
        }
        if (framework::ShouldSuppressUplink(
                playing_.load(), uplink_paused_.load(), /*aec_capable=*/false)) {
            // 20261128/AC-170+172：播报期 mic 让位板级 wake 独占——此处**不读** codec
            // （I2S RX 单消费者，两个任务轮流 Read 会各取半速碎帧、唤醒检测失效）；
            // 仅清成帧缓冲并短延时，wake 命中后 tts stop 恢复 Read 走 input_flush_ 排残留。
            acc.clear();
            vTaskDelay(DelayTicks(10));
            continue;
        }
        s_pause_diag_warned = false;  // 抑制解除（正常放行）：重置诊断边沿
        // 进入会话 / 每轮播报结束时排空宿主 REC 残留（只丢不编），避免历史音频与
        // 播报回声进入编码器。禁用「丢满 4 秒样本」口径：真机 codec 的 Read 为阻塞
        // 满读，那样会持续 4 秒实时时间，把用户刚开口的语音一并丢掉（首响盲区）。
        if (input_flush_.exchange(false)) {
            std::vector<int16_t> dump(static_cast<size_t>(kFlushChunkSamples) *
                                       static_cast<size_t>(channels));
            int dropped = 0;
            int available = kFlushChunkSamples;  // 首次按「有残留」处理
            while (true) {
                const int want = NextFlushReadSamples(dropped, available);
                if (want <= 0) break;
                const int g = codec_->Read(dump.data(), want * channels);
                if (g <= 0) break;  // 短读 codec：REC FIFO 已排空
                dropped += g / channels;
                available = (g / channels) < want ? g / channels : kFlushChunkSamples;  // 短读反馈
            }
            acc.clear();
#ifdef XIAOZHI_AEC_CAPABLE
            // 排空的同时重置 AFE 缓冲：丢弃播报前后的历史音频，避免上行"过去"的噪声。
            if (afe_engine_ != nullptr) {
                afe_engine_->Reset();
            }
#endif
            ESP_LOGI(kTag, "采集启动：排空采集残留 %d 样本（预算 %d）", dropped,
                     kFlushBudgetSamples);
        }
        // ── 播放期 barge-in 打断（F-18/T-23）：AFE VAD 起音（消回声后）即打断播报 ──
        // AFE VAD 回调只置标志（跨任务安全），实际动作在本采集任务上下文执行：
        // 发 abort 帧（零新增帧类型，CHK-3）+ 本地立即停播（不等服务端 tts stop）。
        // 20261128 回退：AFE wakenet 播放期打断链路（含参考资格门 / barge-in 判定动作块）
        // 整体删除——播报期不再上行、唤醒改走板级裸麦 wake（AC-170/172）。
        // 门控纯函数 ShouldTriggerBargeIn 与其 host 用例保留资产化，不再有生产调用点。
        const int got = codec_->Read(chunk.data(), static_cast<int>(chunk.size()));
        if (got <= 0) {
            vTaskDelay(DelayTicks(2));
            continue;
        }
        const int frames = got / channels;  // 单通道帧数（交织帧按通道数折算）

#ifdef XIAOZHI_AEC_CAPABLE
        // ── AFE 路径（F-18/T-21~T-23）：交织帧喂 AFE（消回声）→ 取 AFE 输出帧 → 上行 ──
        if (afe_engine_ != nullptr && afe_engine_->ready()) {
            for (int i = 0; i < frames; ++i) {
                const int16_t s = chunk[static_cast<size_t>(i) * static_cast<size_t>(channels)];
                const int v = (s < 0) ? -static_cast<int>(s) : static_cast<int>(s);
                if (v > batch_peak_) batch_peak_ = v;
                // 饱和守卫统计（20261122_echo-clipping）：mic 通道削波样本占比
                //（绝对值 ≥ kClipSampleLevel 视为削波；moe 板口径为数字增益后，AEC 之前）。
                if (v >= app::kClipSampleLevel) ++batch_clipped_;
                ++batch_mic_samples_;
            }
            afe_engine_->Feed(chunk.data(), static_cast<size_t>(frames));
            // 取一帧 AFE 输出（60ms 单声道，已消回声）；本轮无输出帧则等下一轮。
            std::vector<int16_t> frame;
            {
                MutexLock lock(afe_mutex_);
                if (!afe_frame_queue_.empty()) {
                    frame = std::move(afe_frame_queue_.front());
                    afe_frame_queue_.pop_front();
                }
            }
            if (static_cast<int>(frame.size()) == kSamplesPerFrame) {
                EnqueueUplinkFrame(frame);  // 编码下沉到 opus_codec 任务
            }
            // 不做额外空等：codec_->Read 为阻塞满读（20ms），本身已提供真实时钟
            // pacing 并让出 CPU；额外的 20ms delay 会把上行成帧速率砍半（真机复盘）。
            continue;
        }
        // AFE 不可用（初始化失败降级）：从交织帧抽取麦克风通道（通道 0）走软件路径。
        for (int i = 0; i < frames; ++i) {
            acc.push_back(chunk[static_cast<size_t>(i) * static_cast<size_t>(channels)]);
        }
#else
        // 单通道路径：从交织帧抽取麦克风通道（通道 0）——与 AEC 降级路径同口径；
        // channels=1 时退化为逐样本累积，行为不变。
        for (int i = 0; i < frames; ++i) {
            acc.push_back(chunk[static_cast<size_t>(i) * static_cast<size_t>(channels)]);
        }
#endif
        if (static_cast<int>(acc.size()) > kMaxBuffered) {
            acc.erase(acc.begin(), acc.begin() + (static_cast<int>(acc.size()) - kMaxBuffered));
        }
        if (static_cast<int>(acc.size()) < kSamplesPerFrame) {
            // REC FIFO 空或不足一帧：不上行，等真实样本（不补零凑帧）。
            // 不额外空等：阻塞满读本身已提供 pacing 与 CPU 让出（同上）。
            continue;
        }
        std::copy(acc.begin(), acc.begin() + kSamplesPerFrame, pcm.begin());
        acc.erase(acc.begin(), acc.begin() + kSamplesPerFrame);

        EnqueueUplinkFrame(pcm);  // 编码下沉到 opus_codec 任务
        // 不额外空等：真实样本阻塞满读已提供 pacing，空等会把上行压成半速（同上）。
    }
}

#ifdef XIAOZHI_AEC_CAPABLE
// AFE 初始化（F-18/T-21~T-23，采集任务上下文调用）。
// 按 codec 自报的采集通道数与参考通道能力建 AFE 实例：
//   · 有参考通道 → input_format="MR" + aec_init=true（播放期消回声，支持 barge-in）；
//   · 无参考通道 → 单声道 + aec_init=false（半双工，AC-103）。
// 失败一律降级（不阻断主链路）：采集改走「抽取麦克风通道」的软件路径。
// 引擎装配经 AfeEngineBootSync 片内栈载体（20261122_music-afe-bargein 提炼共享）：
// audio_input 为 PSRAM 栈，禁读 flash（vadnet/wakenet create 含 littlefs fopen）。
void XiaozhiApp::InitAfeEngine() {
    if (afe_mutex_ == nullptr) {
        afe_mutex_ = xSemaphoreCreateMutex();
        if (afe_mutex_ == nullptr) {
            ESP_LOGE(kTag, "AFE 队列互斥创建失败 → 降级为单声道路径");
            return;
        }
    }
    const int channels = codec_->input_channels();
    const bool has_ref = codec_->input_reference();
    auto engine = std::make_unique<app::AfeAudioEngine>();
    // 20261128 回退：播报期不再由 AFE wakenet 打断（改走板级裸麦 wake / AC-172），
    // 故 wakenet 关闭，仅保留 AEC + VAD（思考期上行语音活动信号）。
    const bool ok = app::AfeEngineBootSync(
        engine.get(), {channels, has_ref, kUplinkFrameMs, /*enable_wakenet=*/false},
        /*timeout_ms=*/8000);
    if (!ok) {
        ESP_LOGW(kTag, "AFE 初始化失败 → 降级为单声道路径（无 AEC，无本地 barge-in）");
        return;  // engine 随栈析构自释放
    }
    // 帧回调（AFE fetch 任务上下文）：消回声后的 60ms 单声道帧入队，由采集任务取帧编码。
    engine->SetFrameCallback([this](const int16_t* samples, size_t count) {
        if (afe_mutex_ == nullptr || samples == nullptr || count == 0) {
            return;
        }
        std::vector<int16_t> frame(samples, samples + count);
        MutexLock lock(afe_mutex_);
        afe_frame_queue_.push_back(std::move(frame));
        // 积压保护：消费端跟不上时丢弃最旧帧，避免队列无限增长挤占内存。
        while (afe_frame_queue_.size() > kAfeFrameQueueMax) {
            afe_frame_queue_.pop_front();
        }
    });
    // 20261128 回退：不注册 AFE 唤醒回调——播报期打断改走板级裸麦 wake（AC-172）；
    // 引擎内部 VAD 与去抖器保留（引擎处理 + F-6 上行语音活动信号，非打断用途）。
    afe_engine_ = std::move(engine);
    ESP_LOGI(kTag, "AFE 引擎就绪：通道=%d 参考=%d（AEC %s，VAD=%s，播报期不喂数）", channels,
             has_ref ? 1 : 0, has_ref ? "开" : "关",
             afe_engine_->vadnet_active() ? "vadnet" : "webrtc");
}
#endif  // XIAOZHI_AEC_CAPABLE

// 成帧 PCM 入队（采集任务上下文）：只做一次 vector 拷贝，绝不在此编码。
// 队列积压时丢最旧帧，避免 opus_codec 消费跟不上导致延迟无限增长。
void XiaozhiApp::EnqueueUplinkFrame(const std::vector<int16_t>& pcm) {
    if (uplink_pcm_mutex_ == nullptr) {
        return;
    }
    MutexLock lock(uplink_pcm_mutex_);
    uplink_pcm_queue_.push_back(pcm);
    while (uplink_pcm_queue_.size() > kUplinkPcmQueueMax) {
        uplink_pcm_queue_.pop_front();
    }
}

// 上行编码任务（prio 2、不绑核）：SILK/Opus 编码是重计算，独立低优先级任务承载，
// 不再霸占 audio_input 所属 core 0；与老 embedded 的 opus_codec 任务同构。
void XiaozhiApp::OpusCodecTask() {
    while (audio_tasks_running_) {
        std::vector<int16_t> pcm;
        {
            MutexLock lock(uplink_pcm_mutex_);
            if (!uplink_pcm_queue_.empty()) {
                pcm = std::move(uplink_pcm_queue_.front());
                uplink_pcm_queue_.pop_front();
            }
        }
        if (pcm.empty()) {
            vTaskDelay(DelayTicks(2));
            continue;
        }
        ProcessUplinkFrame(pcm);
        // 每帧后必须阻塞让出：taskYIELD 只在同/高优先级任务间轮转，IDLE0(prio 0)
        // 永远拿不到 CPU。vTaskDelay(1) 在本工程 CONFIG_FREERTOS_HZ=100 下为 10ms，
        // 60ms 帧间隔里编码+10ms 让出足以跟上，同时保证 IDLE0 有机会喂 task_wdt。
        vTaskDelay(1);
    }
    // 退出前排空队列，避免下次会话带入过期 PCM（本任务已停止消费）。
    MutexLock lock(uplink_pcm_mutex_);
    uplink_pcm_queue_.clear();
}

// 上行帧后处理（F-18/T-23）：增益限幅 → 软件VAD → Opus 编码 → 上行发送。
// 在 opus_codec 任务上下文执行；AFE 路径（消回声后单声道帧）与单声道降级路径共用，
// 保证两条路径的编码 / 语音活动 / 呈现语义完全一致。
void XiaozhiApp::ProcessUplinkFrame(const std::vector<int16_t>& pcm) {
    constexpr int kSamplesPerFrame = 16000 * 60 / 1000;  // 960 样本/帧（60ms@16kHz）
    // 采集软件增益（百分比，来自 sdkconfig BOARD_QEMU_MIC_INPUT_GAIN_PCT，默认 50%）：
    // QEMU 无 AEC 且宿主麦克风增益常偏高，采集常削波到 32768（满幅），直接编码会让服务端
    // VAD/ASR 收到爆音。在成帧后、编码前对 PCM 施加并限幅到 int16 范围；说话峰值过大时会在
    // 下方诊断以 WARN 提示调小本值（见 board_qemu/Kconfig）。
#ifndef CONFIG_BOARD_QEMU_MIC_INPUT_GAIN_PCT
#define CONFIG_BOARD_QEMU_MIC_INPUT_GAIN_PCT 50
#endif
    constexpr int kMicGainPct = CONFIG_BOARD_QEMU_MIC_INPUT_GAIN_PCT;
    // 软件增益/限幅：按 sdkconfig 的 BOARD_QEMU_MIC_INPUT_GAIN_PCT 施加（百分比→/100），
    // 抑制采集削波（持续 32768 满幅），避免爆音送进编码器；限幅到 int16 范围。
    std::vector<int16_t> scaled(pcm);
    for (int i = 0; i < kSamplesPerFrame; ++i) {
        int32_t s = static_cast<int32_t>(scaled[static_cast<size_t>(i)]) * kMicGainPct / 100;
        if (s > 32767) s = 32767;
        else if (s < -32768) s = -32768;
        scaled[static_cast<size_t>(i)] = static_cast<int16_t>(s);
    }

    // V10/V21：帧 RMS → 语音活动检测（design §12.11：包络 attack/release + 滞回阈值），
    // 说话起止跃变时经**上行出口**转发（用户在说话 ⇒ 数字人聆听；不再驱动嘴）。
    // 阈值/时间参数对齐 manifest speech.voice（0.07 / 60ms / 120ms / 120ms）。
    float sum_sq = 0.0f;
    for (int i = 0; i < kSamplesPerFrame; ++i) {
        const float s = static_cast<float>(scaled[static_cast<size_t>(i)]);
        sum_sq += s * s;
    }
    const float frame_rms =
        sqrtf(sum_sq / static_cast<float>(kSamplesPerFrame)) / 32768.0f;
    bool vad_started = false;
    bool vad_stopped = false;
    speech_vad_feed(&speech_vad_, frame_rms, 60, audio_frame_ts_, &vad_started, &vad_stopped);
    if (vad_stopped) {
        // 诊断埋点：本地判定"说完"时刻（端到端响应延迟起点，随每句刷新）
        diag_voice_stop_us_ = esp_timer_get_time();
    }
    // 20261108_multi-turn-chat（AC-54/AC-56，DEC-1）：auto 模式判句归服务端，
    // 本地语音起止跃变只驱动呈现出口（AC-50）；语音结束不发 listen stop、
    // 不暂停上行——服务端未播报时设备保持推流，下一句仍可送达（对齐老工程
    // xiaozhi-esp32-embedded application.cc:866-878 / afe_audio_engine.cc:416-445 语义）。
    if ((vad_started || vad_stopped) && uplink_speech_listener_) {
        uplink_speech_listener_(vad_started);
        // ESP-IDF printf 默认（nano-newlib）不支持 %f，rms/energy 以 ×1e4 整数打印（0.07 阈值=700）。
        ESP_LOGI(kTag, "speech %s (rms_x1e4=%d energy_x1e4=%d)", vad_started ? "start" : "stop",
                 (int)(frame_rms * 10000.0f), (int)(speech_vad_.energy * 10000.0f));
    }

    // 空闲复位"活跃"判定（20261123_idle-emote-return 真机缺陷修复轮，design §3.12 D-CHA-04）：
    // 与呈现 VAD 同口径——has_voice = speech_vad.speaking（RMS 0.07 包络 + attack/release 滞回）。
    // 废弃 QEMU 标定的单帧峰值>500 阈值：moe 真机底噪增益后峰值 ≈850~1150 恒超 500，has_voice
    // 恒真 → 空闲计时每 60ms 复位，10s 表情档 / 30s 退出档永不触发。VAD 口径下底噪（真机实测
    // RMS ≈0.006）恒不 speaking、不复位；REQ-22 的 QEMU 静音帧问题同样被覆盖（静音 RMS≈0）。
    const bool has_voice = speech_vad_.speaking;

    if (scaled.size() * sizeof(int16_t) != static_cast<size_t>(encoder_frame_size_)) {
        return;
    }
    std::vector<uint8_t> buf(static_cast<size_t>(encoder_outbuf_size_));
    esp_audio_enc_in_frame_t in = {};
    in.buffer = reinterpret_cast<uint8_t*>(scaled.data());
    in.len = static_cast<uint32_t>(encoder_frame_size_);
    esp_audio_enc_out_frame_t out = {};
    out.buffer = buf.data();
    out.len = static_cast<uint32_t>(encoder_outbuf_size_);
    out.encoded_bytes = 0;
    if (esp_opus_enc_process(opus_encoder_, &in, &out) == ESP_AUDIO_ERR_OK && out.encoded_bytes > 0) {
        auto pkt = std::make_unique<AudioStreamPacket>();
        pkt->sample_rate = 16000;
        pkt->frame_duration = 60;
        pkt->timestamp = audio_frame_ts_;
        const bool first_encoded = (audio_frame_ts_ == 0);  // 首帧编码成功标记（时间戳从 0 起，用于一次性栈水位诊断）
        // 诊断埋点：本会话首帧上行发出耗时（debug 级，需开 Debug 日志可见）
        if (diag_uplink_start_us_ != 0 && !diag_uplink_first_logged_) {
            diag_uplink_first_logged_ = true;
            ESP_LOGD(kTag, "[耗时诊断] start chat→首帧上行发出: %lld ms",
                     static_cast<long long>((esp_timer_get_time() - diag_uplink_start_us_) / 1000));
        }
        audio_frame_ts_ += 60;
        pkt->payload.assign(buf.data(), buf.data() + out.encoded_bytes);
        SendAudio(std::move(pkt), has_voice);  // 仅真实语音帧复位空闲计时（静音帧不清零，保障 30s 超时生效）
        ++uplink_frames_;
        // 首帧编码成功后打印一次栈水位（单位：字），验证 40KB 栈的实际余量（一次性诊断）。
        if (first_encoded) {
            ESP_LOGI(kTag, "audio_input 栈余量 HWM=%u 字（栈总 40KB）",
                     static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
        }
        // 每 50 帧（约 3s）打印一次采集诊断：上行帧数 + 本批 PCM 峰值。
        // 峰值长期为 0 ⇒ 宿主未推真实麦克风数据（QEMU/声卡侧问题）；峰值随说话起伏 ⇒ 采集链路通。
        if (uplink_frames_ % 50 == 0) {
            // batch_peak_ 为近 50 帧原始（增益前）PCM 峰值；经增益后若仍逼近满幅 32768，
            // 说明宿主麦克风信号过冲，编码会削波爆音 → 以 WARN 提示在 menuconfig 调小
            // BOARD_QEMU_MIC_INPUT_GAIN_PCT（仅真实说话时峰值才 >0，静音不会触发）。
            int encoded_peak = batch_peak_ * kMicGainPct / 100;
            if (encoded_peak > 32767) encoded_peak = 32767;
            if (encoded_peak > 30000) {
                ESP_LOGW(kTag, "采集峰值过大：原始峰值=%d，增益 %d%% 后≈%d（逼近满幅 32768）→ "
                               "请调小 BOARD_QEMU_MIC_INPUT_GAIN_PCT（menuconfig）后重新构建",
                         batch_peak_, kMicGainPct, encoded_peak);
            } else {
                ESP_LOGI(kTag, "上行音频 %u 帧（60ms/帧），近 50 帧原始峰值=%d 增益后≈%d",
                         static_cast<unsigned>(uplink_frames_), batch_peak_, encoded_peak);
            }
            batch_peak_ = 0;
#ifdef XIAOZHI_AEC_CAPABLE
            batch_clipped_ = 0;      // 饱和守卫统计同批复位（20261122_echo-clipping）
            batch_mic_samples_ = 0;
#endif
        }
    }
}

void XiaozhiApp::AudioOutputTask() {
    // 嘴部驱动阈值（解码后 PCM 峰值，int16 满幅 32768）：低于视为静音/DTX 帧（闭嘴），
    // 高于视为正在出声（开嘴）。取 400 ≈ 1.2% 满幅，远高于 OPUS 解码静音底噪、能覆盖轻声说话。
    constexpr int kPlaybackVoicePeak = 400;
    constexpr int kDownlinkSilenceStopBlocks = 4;  // 连续静音块数达此值才发 talk:stop（词间短静音去抖）
    while (audio_tasks_running_) {
        EnsureAudioReady();  // 在音频任务充裕栈内打开 OPUS（esp_opus_dec_open 栈开销大）
        // ── 解码（本任务充裕栈内做，对齐老 embedded opus_codec 模式）──
        std::unique_ptr<AudioStreamPacket> pkt;
        {
            MutexLock lock(playback_mutex_);
            if (!decode_queue_.empty()) {
                pkt = std::move(decode_queue_.front());
                decode_queue_.pop_front();
            }
        }
        if (pkt != nullptr) {
            DecodePacketToPlayback(std::move(pkt));
            // 首包解码后打印一次栈水位，验证解码在本任务栈内的实际余量（一次性诊断）。
            static bool hwm_logged = false;
            if (!hwm_logged) {
                hwm_logged = true;
                ESP_LOGI(kTag, "audio_output 栈余量 HWM=%u 字",
                         static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
            }
        }
        // ── 播放 ──
        std::vector<int16_t> pcm;
        {
            MutexLock lock(playback_mutex_);
            if (!playback_queue_.empty()) {
                pcm = std::move(playback_queue_.front());
                playback_queue_.pop_front();
            }
        }
        if (pcm.empty()) {
            // 播放队列瞬空是 TTS 实时节流下发的常态（每 60ms 一块）：统一走门控墙钟去抖，
            // 累计 ≥ kDownlinkSilenceStopBlocks 块时长（≈240ms）才停嘴，杜绝每块 stop/start
            // 翻转（20261112_dh-lipsync-active：翻转使 voice 全程 inactive、嘴完全不动）。
            const int empty_ms = static_cast<int>(pdTICKS_TO_MS(DelayTicks(5)));
            const DhVoiceGateEvent ev = dh_voice_gate_feed_empty(
                &voice_gate_, empty_ms, kDownlinkSilenceStopBlocks * 60);
            if (ev == DH_VOICE_GATE_STOP && downlink_speech_listener_)
                downlink_speech_listener_(false);
            // 静默去抖确认停止 → 清 playing_（真在播音频结束）：恢复上行，支持思考期/句间静音打断在途 LLM
            if (ev == DH_VOICE_GATE_STOP)
                SetPlaying(false);
            vTaskDelay(DelayTicks(5));
            continue;
        }
        // 实际交付到输出通路的样本数：无 codec 时=整块（保留无音频设备的历史喂入行为）；
        // 有 codec 时按 DeliverPcm 实际写出量回填（见下方嘴部驱动，AC-103）。
        int delivered = static_cast<int>(pcm.size());
        if (codec_ != nullptr) {
            // 仅在首次进入播放时开启输出通路：避免每个 60ms PCM 块重复调用
            // esp_codec_dev_open 重置 I2S，造成卡顿甚至写失败；输出门控由 OnTtsMessage
            // 的 start 与首次播放兜底共同维护。
            if (!output_started_) {
                codec_->StartOutput(nullptr, nullptr);
                output_started_ = true;
            }
            // 经抽离的 DeliverPcm 完整投递（写循环 + ring 满退避 + 超限丢弃护栏）；使能输出由
            // 上方 output_started_ 守护（真实 codec StartOutput 可能 re-open I2S，不可每帧重复）。
            // 退避上限：DelayTicks(1) 在 CONFIG_FREERTOS_HZ=100 下为 10ms/tick，故 20 次 ≈ 200ms
            //（与注释口径一致；此前取 200 次实际达 2 秒，播放 ring 一满即每块阻塞 2 秒 → 明显卡顿）。
            // 抗丢块优化：写不进（部分/零）时**不整块丢弃**，而是把未写出的剩余样本压回队头、
            // 下一轮重试——瞬态 ring 满（pa 偶发欠载）期间音频不丢，ring 一恢复即续播；仅当积压
            // 超过上限（ring 长期不排空）才丢弃最旧块防 OOM。真正丢弃与"待播积压"分两条计数/告警，
            // 避免把可恢复的瞬态抖动误报成永久丢失。
            constexpr int kMaxWriteRetry = 20;             // 20×10ms≈200ms 退避上限
            constexpr int kPlaybackMaxQueued = 16000 * 4;  // 播放积压上限≈4s@16k，超出丢最旧块
            constexpr int kBacklogWarnSamples = 16000;     // 积压超 1s 视为 ring 未被消费，周期告警
            const int written = framework::DeliverPcm(
                codec_, pcm.data(), static_cast<int>(pcm.size()),
                []() { vTaskDelay(DelayTicks(1)); }, kMaxWriteRetry);
            // 诊断埋点：本轮下行首包"入队→实际写出"与本地说完→设备实际出声的端到端耗时（debug 级）
            if (diag_first_downlink_us_ != 0 && !diag_first_write_logged_ && written > 0) {
                diag_first_write_logged_ = true;
                ESP_LOGD(kTag,
                         "[耗时诊断] 下行首包: 入队→实际写出 %lld ms；本地说完→设备出声 %lld ms",
                         static_cast<long long>((esp_timer_get_time() - diag_first_downlink_us_) / 1000),
                         diag_voice_stop_us_ != 0
                             ? static_cast<long long>((esp_timer_get_time() - diag_voice_stop_us_) / 1000)
                             : -1LL);
            }
            if (written < static_cast<int>(pcm.size())) {
                // 未写完：剩余样本压回队头重试（仍属待播，不计入"已丢弃"）。
                std::vector<int16_t> remainder(pcm.begin() + written, pcm.end());
                int queued_total = 0;
                {
                    MutexLock lock(playback_mutex_);
                    playback_queue_.push_front(std::move(remainder));
                    for (const auto& b : playback_queue_) queued_total += static_cast<int>(b.size());
                    // 有界积压：超出上限丢弃队尾最旧块（ring 长期不排空时防无限增长/OOM）。
                    while (queued_total > kPlaybackMaxQueued && playback_queue_.size() > 1) {
                        queued_total -= static_cast<int>(playback_queue_.back().size());
                        playback_queue_.pop_back();
                        const int dropped = ++dropped_blocks_;
                        if (dropped <= 3 || (dropped % 20 == 0)) {
                            ESP_LOGW(kTag,
                                     "下行音频积压超限，丢弃最旧块；累计丢弃 %d 块"
                                     "（多为 QEMU 音频后端未在消费播放 ring：检查 paplay/PulseAudio 是否就绪）",
                                     dropped);
                        }
                    }
                }
                // 周期告警：提示 ring 未被消费（此时音频在队列待播、非已丢），定位宿主音频问题。
                if (queued_total > kBacklogWarnSamples) {
                    const int stalled = ++stall_blocks_;
                    if (stalled <= 3 || (stalled % 20 == 0)) {
                        ESP_LOGW(kTag,
                                 "下行音频积压 %d 样本未写出（多为 QEMU 音频后端未在消费播放 ring："
                                 "检查 paplay/PulseAudio 是否就绪）",
                                 queued_total);
                    }
                }
            }
            // 诊断：累计下行写出样本——"后端返回声音但没播放出来"类回归的可观测信号（UT-22）；
            // 每约 1 秒@16kHz 打印一次，验证样本确已交付输出通路（而非仅消费 tts 控制消息）。
            total_playout_samples_ += written;
            if (total_playout_samples_ >= kPlayoutLogThreshold) {
                ESP_LOGI(kTag, "下行音频已写出 %lld 样本到输出通路",
                         static_cast<long long>(total_playout_samples_));
                total_playout_samples_ = 0;
            }
            delivered = written;
        }
        // 真在播音频：实际向下行通路写出 PCM（delivered>0，含 QEMU 无 codec 的模拟交付）→ 置位
        // playing_，使半双工板在播放期间抑制上行（防回声）；思考期/静默窗口 delivered==0 → 不置位，
        // 从而放行上行，支持「大模型未返回前用户再输入」打断在途 LLM。
        // tts stop 后播放队列的残留尾音也会被写到这里，但服务端已结束播报（speaking_=false），
        // 不得再置位 playing_——否则 wake 独占 I2S RX、上行永久抑制，下一句话送不出去。
        if (delivered > 0 && speaking_.load()) {
            SetPlaying(true);
        }
        // ── 嘴部驱动（拦截输出音频，design §12.11 / 20261112_dh-lipsync-sync AC-103）：
        // 在实际写出**之后**、按「实际交付样本前缀」计算能量喂下行出口——部分写出（ring 满
        // 重试）只喂写出前缀、写出 0 样本不喂，杜绝同一块音频能量被重复喂入（旧实现在投递前
        // 按整块喂、重试路径重复喂 → 嘴超前、talk 边沿随重试重复翻转）。经下行出口 →
        // DigitalHuman::OnDownlinkAudio（MouthDriver 延迟补偿 + 自适应归一化）→ rig voice 行为。
        // 相比按 TTS 状态消息驱动：不依赖服务端消息格式、不受仲裁器过期窗影响、DTX/静音块自动闭嘴。
        // ⚠ V21 修正（20261020_listen-on-uplink）：只在上升沿（静音→有声）发一次 talk:start——
        // 重复 start 会把 rig voice 序列钉回头部（seq_index/elapsed 重置，嘴停在首值）。
        if (delivered > 0) {
            int peak = 0;
            double sum_sq = 0.0;
            for (int i = 0; i < delivered; ++i) {
                const int a = (pcm[i] < 0) ? -static_cast<int>(pcm[i]) : static_cast<int>(pcm[i]);
                if (a > peak) peak = a;
                const double v = static_cast<double>(pcm[i]);
                sum_sq += v * v;
            }
            // 把本块实际交付能量的 RMS（相对满幅 [0,1]）+ 交付时长经下行音频能量监听转交数字人，
            // 由 MouthDriver 做输出延迟补偿后喂 rig 的 voice 行为（连续 RMS → 开合度）。
            if (downlink_audio_listener_) {
                const float rms = static_cast<float>(
                    sqrtf(static_cast<float>(sum_sq / static_cast<double>(delivered))) / 32768.0f);
                const uint32_t dt_ms = static_cast<uint32_t>(delivered) * 1000u / 16000u;
                downlink_audio_listener_(rms, dt_ms);
            }
            // 有声块 / 静音块统一经门控产生边沿：仅上升沿发 start（避免 rig voice 序列被
            // 每块重置），连续静音块去抖后发 stop（词间短静音不打断口型）。
            const DhVoiceGateEvent ev = dh_voice_gate_feed_block(
                &voice_gate_, peak, kPlaybackVoicePeak, kDownlinkSilenceStopBlocks);
            if (ev == DH_VOICE_GATE_START && downlink_speech_listener_)
                downlink_speech_listener_(true);
            else if (ev == DH_VOICE_GATE_STOP && downlink_speech_listener_)
                downlink_speech_listener_(false);
        }
    }
}

}  // namespace app
