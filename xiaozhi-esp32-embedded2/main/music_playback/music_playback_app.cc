// 音乐播放前台应用实现（music-playback T-7，embedded2-api C-1/C-2/C-3）。
//
// 见 music_playback_app.h 顶部说明。本文件只做装配与事件投递：信令解析判定在
// music_signal.h（纯逻辑、host 可测），音频管线在 music_audio_sink.{h,cc}。

#include "music_playback_app.h"

#include <cstring>

#include "app.h"              // framework::App（app_ 基类成员：GetBoard 取板级）
#include "app_events.h"       // kAppEventBase / AppEventId（kMusicEnter / kMusicExit 投递）
#include "app_states.h"       // app::kMusicPlaying（音乐播放二级态）
#include "device/board.h"     // framework::Board（取 codec 设备）
#include "device/codec.h"     // framework::CodecDevice（输出开/关）
#include "event_bus.h"        // framework::EventBus（状态事件投递 / WS 断连事实订阅）
#include "music_signal.h"     // ParseMusicSignal / MusicSignal（信令解析纯逻辑，C-2）
#include "ws_events.h"        // framework::kWebSocketEventBase / WebSocketEvent（AC-13 断连事实）

#ifdef XIAOZHI_AEC_CAPABLE
#include "afe_engine_boot.h"  // app::AfeEngineBootSync（引擎片内栈装配载体，20261122_music-afe-bargein）
#include "task_launcher.h"    // framework::task::Launch / DeleteWithCaps（采集任务，对齐 moe_wake）
#include "ws_service.h"       // framework::WebSocketService（打断时发 abort 停服务端音乐泵）
#endif

#include <esp_err.h>
#include <esp_log.h>
#include <esp_timer.h>  // esp_timer_get_time（装配耗时判定，快速失败/慢失败分流）

namespace app {
namespace {

constexpr char kTag[] = "music";

// 预缓冲兜底放行时延（1s）：帧稀疏（服务端泵抖动）时不至于无声——MusicAudioSink 的
// 帧数阈值（8 帧 ≈ 480ms）为主路径，本定时器仅兜底（一次性，激活管线时重置）。
constexpr uint64_t kPrebufferFallbackUs = 1000000ULL;

// 打断监听引擎装配有界重试（20261130 真机复盘）：进音乐态瞬间会话任务退出 / dhuman
// 交还并发进行，片内堆最大连续块瞬态不足致 afe_boot 载体任务创建失败——而音乐态裸麦
// 检测已关（DetectionEnabledFor=false），装配失败即整个音乐播放期零语音打断。快速失败
// 类（载体未建成，销毁引擎对象无悬垂风险）间隔重试至多 3 次，瞬态内存缓解后大概率自愈。
constexpr int kBootMaxAttempts = 3;
constexpr int kBootRetryDelayMs = 500;
// 快速失败判定阈值（ms）：AfeEngineBootSync 失败且耗时低于此值 ⇒ 载体任务未建成
//（xTaskCreate 失败即返回）；超过则按装配超时处理（载体可能仍在跑，沿用既有口径
// 销毁引擎、不重试直接降级）。
constexpr int64_t kBootFastFailMs = 2000;

}  // namespace

MusicPlaybackApp::~MusicPlaybackApp() {
  // 退订须早于本对象析构（回调在锁外执行，与既有退订纪律一致）：信令订阅、
  // kCloudDown 订阅、预缓冲定时器逐一成对撤销；音频管线由 sink_ unique_ptr 析构 Shutdown。
  if (signal_sub_id_ != 0) {
    framework::message::MessageChannel::Instance().Unsubscribe(signal_sub_id_);
    signal_sub_id_ = 0;
  }
  if (ws_disconnected_subscribed_) {
    framework::EventBus::Instance().Unsubscribe(
        framework::kWebSocketEventBase,
        static_cast<int32_t>(framework::WebSocketEvent::kDisconnected), this);
    ws_disconnected_subscribed_ = false;
  }
  if (ws_error_subscribed_) {
    framework::EventBus::Instance().Unsubscribe(
        framework::kWebSocketEventBase,
        static_cast<int32_t>(framework::WebSocketEvent::kError), this);
    ws_error_subscribed_ = false;
  }
  if (prebuffer_timer_ != nullptr) {
    esp_timer_stop(prebuffer_timer_);
    esp_timer_delete(prebuffer_timer_);
    prebuffer_timer_ = nullptr;
  }
}

esp_err_t MusicPlaybackApp::Init() {
  if (inited_) {
    return ESP_OK;
  }
  // music_playback 信令订阅（C-2）：服务端下行音乐起播 / 停止；解析产物见 OnMusicMessage。
  // 订阅失败只记日志不崩溃（C-2 错误语义）。
  using framework::message::IncomingMessage;
  signal_sub_id_ = framework::message::MessageChannel::Instance().Subscribe(
      kMusicPlaybackType, [this](const IncomingMessage& m) { OnMusicMessage(m.payload); });
  if (signal_sub_id_ == 0) {
    ESP_LOGW(kTag, "music_playback 订阅失败（不接收服务端音乐信令）");
  }
  // 断连退出（AC-13）：订阅框架 WS 层连接断开**事实**事件（kWebSocketEventBase 的
  // kDisconnected / kError，WebSocketService 在真实传输断开时投递）——音乐态下真实断连
  // 随既有连接断开链投递 kMusicExit 迁出音乐态，不新增独立断连链路。**刻意不订阅**应用域
  // kCloudDown：会话应用 Pause（StopChat 保留传输层）也投 kCloudDown，进入音乐态编排
  // （先 Pause 会话后 Start 音乐）会产生该副产物事件，误杀刚建立的音乐态。
  const esp_err_t dis_err = framework::EventBus::Instance().Subscribe(
      framework::kWebSocketEventBase,
      static_cast<int32_t>(framework::WebSocketEvent::kDisconnected), this);
  ws_disconnected_subscribed_ = (dis_err == ESP_OK);
  const esp_err_t err_sub = framework::EventBus::Instance().Subscribe(
      framework::kWebSocketEventBase,
      static_cast<int32_t>(framework::WebSocketEvent::kError), this);
  ws_error_subscribed_ = (err_sub == ESP_OK);
  if (dis_err != ESP_OK || err_sub != ESP_OK) {
    ESP_LOGW(kTag, "WS 断连事实订阅失败（dis=%d err=%d）：断连退出降级为信令驱动",
             static_cast<int>(dis_err), static_cast<int>(err_sub));
  }
  // 独立音乐音频管线：创建对象（codec 延迟绑定，Init 时 board 可能未就绪；
  // 进入音乐态 Start 时再取真实 codec 并订阅 route-3）。
  sink_ = std::make_unique<MusicAudioSink>(nullptr);
  EnsurePrebufferTimer();
  inited_ = true;
  return ESP_OK;
}

esp_err_t MusicPlaybackApp::Start() {
  ActivatePipeline();
  return ESP_OK;
}

esp_err_t MusicPlaybackApp::Resume() {
  ActivatePipeline();
  return ESP_OK;
}

esp_err_t MusicPlaybackApp::Pause() {
  TeardownPipeline();
  return ESP_OK;
}

esp_err_t MusicPlaybackApp::Stop() {
  // Stop 由应用内部触发（app-manager REQ-5）：全量拆管收摊，不投迁移事件
  // （状态迁移已由触发本收摊的退出路径完成）。
  TeardownPipeline();
  return ESP_OK;
}

framework::MainState MusicPlaybackApp::State() const {
  return app::kMusicPlaying;
}

void MusicPlaybackApp::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
  (void)payload;
  // 断连退出（AC-13 / embedded2-api C-1）：框架 WS 层连接断开**事实**事件到达时，音乐态随
  // 既有连接断开链退出（投递 kMusicExit，状态机迁移钟表待机）。幂等：非音乐态（未激活）
  // 收下保持——状态机对非音乐态的 kMusicExit 本就幂等，此处仅省一次无谓投递。
  if (base == framework::kWebSocketEventBase &&
      (id == static_cast<int32_t>(framework::WebSocketEvent::kDisconnected) ||
       id == static_cast<int32_t>(framework::WebSocketEvent::kError))) {
    if (entered_) {
      ESP_LOGI(kTag, "传输断开（WS disconnected/error）：随既有连接断开链退出音乐态（AC-13）");
      framework::EventBus::Instance().Post(
          kAppEventBase, static_cast<int32_t>(AppEventId::kMusicExit), nullptr, 0);
    }
  }
}

void MusicPlaybackApp::OnMusicMessage(const std::string& payload) {
  // 解析判定在 music_signal.h（纯逻辑，host 单测覆盖）；此处只做装配与事件投递。
  const MusicSignal sig = ParseMusicSignal(payload);
  if (!sig.valid) {
    ESP_LOGW(kTag, "music_playback 报文无效，安全忽略（C-2 错误语义）");
    return;
  }
  if (sig.action == MusicSignalAction::kStart) {
    track_ = sig.track;
    if (entered_ && active_ && sink_ != nullptr) {
      // 替换起播（播放中再收 start）：排空重建管线（C-2 ④），不重复投递进入事件
      // （状态机对音乐态的 kMusicEnter 幂等，替换语义由应用层落实）。
      sink_->BeginPrebuffer();  // 内部先排空旧队列再进预缓冲（排空重建）
      ESP_LOGI(kTag, "music start（替换点歌 track=%s）：排空重建管线", track_.c_str());
      return;
    }
    // 非音乐态收 start：投递进入事件（embedded2-api C-1/C-2 ①）——状态机迁移
    // kMusicPlaying（运行一级态守卫内）→ AppManager 编排生命周期切换：
    // 会话应用 Pause=停会话（C-3 结构性会话静默，零新增上行门控）+ 本应用 Start 建管线。
    ESP_LOGI(kTag, "music start（track=%s）→ 投递 kMusicEnter", track_.c_str());
    framework::EventBus::Instance().Post(
        kAppEventBase, static_cast<int32_t>(AppEventId::kMusicEnter), nullptr, 0);
    return;
  }
  // stop 信令（reason 见 sig.reason：finished/interrupted/replaced/error，data-model §1）。
  if (!entered_) {
    // 幂等空操作（embedded2-api §4 退出编排）：唤醒已先行迁出音乐态（应用已被 Pause）
    // 或重复 stop——迟到/重复信令不重复投递、不重复迁移（AC-12）。
    ESP_LOGI(kTag, "music stop（reason=%d）：非音乐态，幂等空操作", static_cast<int>(sig.reason));
    return;
  }
  ESP_LOGI(kTag, "music stop（reason=%d）→ 投递 kMusicExit", static_cast<int>(sig.reason));
  framework::EventBus::Instance().Post(
      kAppEventBase, static_cast<int32_t>(AppEventId::kMusicExit), nullptr, 0);
}

// ── 内部：管线激活 / 拆收（Start/Resume、Pause/Stop 各自收敛）──

void MusicPlaybackApp::ActivatePipeline() {
  if (active_) {
    return;  // 幂等：重复激活不叠加订阅/定时器
  }
  // 绑定播放设备（板级现取：进入态时 board 已就绪；缺失时静默降级，帧照常入队不出声）。
  if (sink_ != nullptr) {
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    framework::CodecDevice* codec = (board != nullptr) ? board->GetCodec() : nullptr;
    sink_->AttachCodec(codec);
    sink_->Subscribe();       // 建订阅（C-2：进入态建立，退出态成对撤销）
    sink_->BeginPrebuffer();  // 预缓冲（C-2 ①：状态迁移先于订阅，帧攒够阈值自动开输出）
  }
  entered_ = true;
  active_ = true;
  if (prebuffer_timer_ != nullptr) {
    esp_timer_stop(prebuffer_timer_);   // 重启兜底计时（替换重建路径同样生效）
    esp_timer_start_once(prebuffer_timer_, kPrebufferFallbackUs);
  }
#ifdef XIAOZHI_AEC_CAPABLE
  StartBargeInMonitor();  // 打断监听通路（AEC 板才有；20261122_music-afe-bargein）
#endif
  ESP_LOGI(kTag, "音乐管线激活（route-3 订阅 + 预缓冲，track=%s）", track_.c_str());
}

void MusicPlaybackApp::TeardownPipeline() {
  if (!active_ && !entered_) {
    return;  // 幂等：未激活无需拆收
  }
  active_ = false;
  entered_ = false;
  if (prebuffer_timer_ != nullptr) {
    esp_timer_stop(prebuffer_timer_);
  }
  if (sink_ != nullptr) {
    sink_->SetActive(false);  // 关输出（过渡期入队帧干净丢弃，AC-14）
    sink_->Unsubscribe();     // 撤订阅成对撤销（C-2 ③）
    sink_->Reset();           // 排残余（队列清空，干净退出）
  }
#ifdef XIAOZHI_AEC_CAPABLE
  StopBargeInMonitor();  // 打断监听通路成对停止（20261122_music-afe-bargein）
#endif
  ESP_LOGI(kTag, "音乐管线拆收（撤订阅 route-3、关输出、残余帧丢弃）");
}

// ── 内部：打断监听通路（20261122_music-afe-bargein）──
//
// 音乐态独立引擎：codec 立体声 [mic, ref] → AfeAudioEngine（AEC 消音乐回声 + vadnet VAD +
// wakenet）→ wakenet 命中 → OnBargeInDetected（发 abort 停服务端泵 + 投
// kMusicBargeIn → 状态机迁会话）。栈纪律：引擎装配经 AfeEngineBootSync 片内栈载体（模型
// create 含 flash 读）；采集任务 PSRAM 栈（只读 I2S + 喂内存缓冲，零 flash 访问）。

#ifdef XIAOZHI_AEC_CAPABLE

void MusicPlaybackApp::BargeInCaptureTask(void* arg) {
  auto* self = static_cast<MusicPlaybackApp*>(arg);
  self->RunBargeInCapture();
  xSemaphoreGive(self->bargein_exited_);  // 通知 StopBargeInMonitor：本任务不再触碰 codec / 缓冲
  // 栈在 PSRAM（xTaskCreateWithCaps），不能自删；挂起等 DeleteWithCaps 回收（moe_wake 同口径）。
  vTaskSuspend(nullptr);
}

void MusicPlaybackApp::RunBargeInCapture() {
  while (bargein_running_) {
    // 交织帧契约（F-18）：Read 返回 [mic, ref] 交织总样本数；参考通道 = 扬声器音乐输出
    // （硬件回环），AFE 据此消音乐回声。整帧直接喂引擎（不做降混——AEC 需要参考通道）。
    const int n = bargein_codec_->Read(bargein_stereo_.data(),
                                       static_cast<int>(bargein_stereo_.size()));
    if (n <= 0) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    bargein_engine_->Feed(bargein_stereo_.data(), static_cast<size_t>(n) / 2);
  }
}

void MusicPlaybackApp::OnBargeInDetected() {
  if (bargein_fired_) {
    return;  // 一次音乐会话至多打断一次（防 abort / 事件风暴）
  }
  bargein_fired_ = true;
  ESP_LOGI(kTag, "音乐态打断命中（AFE 通路：wakenet）→ 发 abort 停泵 + 投 kMusicBargeIn");
  // 先发 abort：服务端 abortHandle 无条件停聊天音乐泵（REASON_INTERRUPTED，已核对），
  // 早于状态迁移到达，避免泵在会话协商期间继续推歌。
  framework::WebSocketService::Instance().Send(R"({"type":"abort"})");
  framework::EventBus::Instance().Post(kAppEventBase,
                                       static_cast<int32_t>(AppEventId::kMusicBargeIn),
                                       nullptr, 0);
}

void MusicPlaybackApp::StartBargeInMonitor() {
  framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
  framework::CodecDevice* codec = (board != nullptr) ? board->GetCodec() : nullptr;
  // 前提：双通道 + 参考通道（AEC 消音乐回声的前提）；单声道 codec 无监听（裸麦唤醒兜底）。
  if (codec == nullptr || !codec->input_reference()) {
    ESP_LOGW(kTag, "打断监听通路不可用（codec 缺失/无参考通道）→ 仅裸麦唤醒兜底");
    return;
  }
  bargein_codec_ = codec;
  bargein_exited_ = xSemaphoreCreateBinary();
  if (bargein_exited_ == nullptr) {
    ESP_LOGW(kTag, "打断监听退出信号量创建失败 → 仅裸麦唤醒兜底");
    bargein_codec_ = nullptr;
    return;
  }
  // 引擎装配走片内栈载体（模型 create 含 flash 读，红线）；参数：立体声 + AEC + wakenet。
  // 有界重试：仅快速失败类重试（每次新建引擎对象，防前次超时载体并发 Init）；慢失败
  //（装配超时）不重试，沿用既有降级口径。
  std::unique_ptr<app::AfeAudioEngine> engine;
  bool boot_ok = false;
  for (int attempt = 1; attempt <= kBootMaxAttempts && !boot_ok; ++attempt) {
    if (attempt > 1) {
      ESP_LOGW(kTag, "打断监听引擎装配失败（%d/%d），%dms 后重试", attempt - 1,
               kBootMaxAttempts, kBootRetryDelayMs);
      vTaskDelay(pdMS_TO_TICKS(kBootRetryDelayMs));
    }
    engine = std::make_unique<app::AfeAudioEngine>();
    const int64_t t0 = esp_timer_get_time();
    boot_ok = app::AfeEngineBootSync(
        engine.get(), {2, /*has_reference=*/true, 60, /*enable_wakenet=*/true}, 8000);
    const int64_t elapsed_ms = (esp_timer_get_time() - t0) / 1000;
    if (!boot_ok && elapsed_ms > kBootFastFailMs) {
      ESP_LOGW(kTag, "装配耗时 %lldms 仍失败（非瞬态片内内存问题），不再重试",
               static_cast<long long>(elapsed_ms));
      break;
    }
  }
  if (!boot_ok) {
    ESP_LOGW(kTag, "打断监听引擎装配失败 → 仅裸麦唤醒兜底");
    vSemaphoreDelete(bargein_exited_);
    bargein_exited_ = nullptr;
    bargein_codec_ = nullptr;
    return;
  }
  engine->SetWakeCallback([this]() { OnBargeInDetected(); });
  // 打断触发源唯一为唤醒词命中（20261125_afe-wake-bargein）：VAD 起音不再触发打断。
  bargein_engine_ = std::move(engine);
  // codec 输入（引用计数：与小智会话共享同一路麦克风，互不关闭对方，F-18 既有机制）。
  const esp_err_t err = bargein_codec_->StartInput(nullptr, nullptr);
  if (err != ESP_OK) {
    ESP_LOGW(kTag, "打开音频输入失败 (err=%d) → 仅裸麦唤醒兜底", static_cast<int>(err));
    bargein_engine_->Stop();
    bargein_engine_.reset();
    vSemaphoreDelete(bargein_exited_);
    bargein_exited_ = nullptr;
    bargein_codec_ = nullptr;
    return;
  }
  bargein_running_ = true;
  bargein_fired_ = false;
  bargein_stereo_.resize(static_cast<size_t>(kBargeInChunk) * 2);
  xSemaphoreTake(bargein_exited_, 0);  // 清残留退出信号
  // 栈放 PSRAM：本任务只做 I2S 读 + 喂内存缓冲，不碰 flash，PSRAM 栈安全（moe_wake 同口径）。
  framework::task::TaskSpec spec{"music_bargein", kBargeInTaskStackBytes, 5, -1,
      framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
  if (!framework::task::Launch(spec, &MusicPlaybackApp::BargeInCaptureTask, this,
                               &bargein_task_)) {
    ESP_LOGW(kTag, "打断监听采集任务创建失败 → 仅裸麦唤醒兜底");
    bargein_running_ = false;
    bargein_codec_->StopInput();
    bargein_engine_->Stop();
    bargein_engine_.reset();
    vSemaphoreDelete(bargein_exited_);
    bargein_exited_ = nullptr;
    return;
  }
  ESP_LOGI(kTag, "打断监听通路已启动（AEC+wakenet，music_bargein 任务）");
}

void MusicPlaybackApp::StopBargeInMonitor() {
  if (!bargein_running_ && bargein_engine_ == nullptr && bargein_codec_ == nullptr) {
    return;  // 幂等：监听未启动
  }
  bargein_running_ = false;
  if (bargein_task_ != nullptr && bargein_exited_ != nullptr) {
    // 先等采集任务退出（单次 Read 为 20ms 帧，正常远小于超时），再删除任务、关输入。
    if (xSemaphoreTake(bargein_exited_, pdMS_TO_TICKS(1000)) == pdTRUE) {
      while (eTaskGetState(bargein_task_) != eSuspended) {
        vTaskDelay(1);
      }
      framework::task::DeleteWithCaps(bargein_task_);  // 门面删除（先 Unregister 再删，防悬垂句柄）
    }
    bargein_task_ = nullptr;
  }
  if (bargein_codec_ != nullptr) {
    bargein_codec_->StopInput();
    bargein_codec_ = nullptr;
  }
  if (bargein_engine_ != nullptr) {
    bargein_engine_->Stop();
    bargein_engine_.reset();
  }
  bargein_fired_ = false;
  bargein_stereo_.clear();
  bargein_stereo_.shrink_to_fit();
  if (bargein_exited_ != nullptr) {
    vSemaphoreDelete(bargein_exited_);
    bargein_exited_ = nullptr;
  }
  ESP_LOGI(kTag, "打断监听通路已停止");
}

#endif  // XIAOZHI_AEC_CAPABLE

// ── 内部：预缓冲兜底定时器 ──

void MusicPlaybackApp::EnsurePrebufferTimer() {
  if (prebuffer_timer_ != nullptr) {
    return;
  }
  const esp_timer_create_args_t args = {
      .callback = &MusicPlaybackApp::PrebufferTimerCb,
      .arg = this,
      .dispatch_method = ESP_TIMER_TASK,
      .name = "music_prebuf",
      .skip_unhandled_events = false,
  };
  if (esp_timer_create(&args, &prebuffer_timer_) != ESP_OK) {
    ESP_LOGW(kTag, "预缓冲兜底定时器创建失败（帧稀疏时起播无声，主路径不受影响）");
    prebuffer_timer_ = nullptr;
  }
}

void MusicPlaybackApp::PrebufferTimerCb(void* arg) {
  auto* self = static_cast<MusicPlaybackApp*>(arg);
  if (self == nullptr || self->sink_ == nullptr) {
    return;
  }
  if (!self->active_) {
    return;  // 已拆收：定时器空转
  }
  self->sink_->FlushPrebuffer();  // 仍在等待期则放行（帧数阈值未达的兜底）
}

}  // namespace app
