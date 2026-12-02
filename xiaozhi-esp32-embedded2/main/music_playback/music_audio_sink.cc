// 音乐播放独立音频汇实现（music-playback T-7，embedded2-api C-2 / data-model §4）。
//
// 见 music_audio_sink.h 顶部说明。解码/播放任务栈 64KB 放 PSRAM（对齐 sleep_audio 与
// AGENTS 内存纪律：esp_opus_dec 解码栈开销大，片内堆留给常驻任务）；下行回调
// （message_channel 线程）只做入队（EnqueueOpus），绝不在此解码，与 XiaozhiApp / SleepApp
// 音频范式一致。

#include "music_audio_sink.h"

#include <cstring>

#include "audio_route.h"                // framework::message::ParseAudioFrame / AudioFrameView
#include "decoder/impl/esp_opus_dec.h"  // esp_opus_dec_open/decode/close
#include "decoder/esp_audio_dec.h"      // esp_audio_dec_in_raw_t / out_frame_t / info_t
#include "esp_audio_types.h"            // esp_audio_err_t / ESP_AUDIO_ERR_OK
#include "esp_heap_caps.h"              // heap_caps_malloc / heap_caps_free（栈放 PSRAM）
#include "esp_log.h"
#include "freertos/FreeRTOS.h"  // portMAX_DELAY / pdTRUE / pdPASS
#include "freertos/task.h"      // xTaskCreatePinnedToCore / ulTaskNotifyTake / vTaskDelay
#include "task_launcher.h"      // 统一任务创建门面（静态栈登记进总账）

namespace app {
namespace {

constexpr char kTag[] = "music_audio";
// 解码/播放任务栈：64KB（对齐 sleep_audio 同款口径，esp_opus_dec 解码栈开销大）。
constexpr uint32_t kTaskStack = 65536;
constexpr UBaseType_t kTaskPrio = 4;
constexpr int kDecodeSampleRate = 16000;  // 解码输出采样率（与 codec 播放速率一致，对话下行同参）
// 预缓冲帧数阈值（C-2 ① 预缓冲后开输出）：8 帧 × 60ms ≈ 480ms 起播缓冲，覆盖服务端
// 起播预缓冲突发的抖动；另有应用侧 1s 兜底定时器放行（FlushPrebuffer）。
constexpr size_t kPrebufferFrames = 8;

}  // namespace

MusicAudioSink::MusicAudioSink(framework::CodecDevice* codec, uint8_t route)
    : codec_(codec), route_(route) {
  running_ = true;
  // 64KB 解码/播放栈放外部 PSRAM：esp_opus_dec 解码栈开销大，若走片内 DRAM 会与常驻的
  // audio_input(40KB)/audio_output(24KB) 争用片内堆，QEMU 下易分配失败。本任务不写 NVS/Flash
  // （无 cache 关闭敏感操作），栈放 PSRAM 安全；PSRAM 不可用时回退片内（sleep_audio 同款）。
  stack_ = static_cast<StackType_t*>(
      heap_caps_malloc(kTaskStack, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (stack_ == nullptr) {
    stack_ = static_cast<StackType_t*>(
        heap_caps_malloc(kTaskStack, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  }
  tcb_ = static_cast<StaticTask_t*>(
      heap_caps_malloc(sizeof(StaticTask_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (stack_ == nullptr || tcb_ == nullptr) {
    ESP_LOGE(kTag, "解码/播放任务栈/TCB 分配失败（%u 字节）", kTaskStack);
    heap_caps_free(stack_);
    heap_caps_free(tcb_);
    stack_ = nullptr;
    tcb_ = nullptr;
    running_ = false;
    return;
  }
  task_ = xTaskCreateStaticPinnedToCore(&TaskCb, "music_audio",
                                        kTaskStack / sizeof(StackType_t), this,
                                        kTaskPrio, stack_, tcb_, 0);
  if (task_ == nullptr) {
    // 创建失败不得静默（AGENTS L4 静态检查纪律）：报错并回收栈/TCB，本对象降级为静默。
    ESP_LOGE(kTag, "解码/播放任务创建失败（%u 栈）", kTaskStack);
    heap_caps_free(stack_);
    heap_caps_free(tcb_);
    stack_ = nullptr;
    tcb_ = nullptr;
    running_ = false;
  } else {
    // 静态栈任务：登记进栈总账（design 静态处理口径，与 sleep_audio 同款）。
    framework::task::TaskSpec music_audio_spec{"music_audio", kTaskStack, kTaskPrio, 0,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    framework::task::RegisterTask(music_audio_spec, task_);
  }
}

MusicAudioSink::~MusicAudioSink() {
  Shutdown();
  // 跨任务删除后栈/TCB 不再被任务使用，此处释放（自删兜底分支任务也已退出，释放安全）。
  heap_caps_free(stack_);
  heap_caps_free(tcb_);
  stack_ = nullptr;
  tcb_ = nullptr;
}

void MusicAudioSink::AttachCodec(framework::CodecDevice* codec) {
  codec_ = codec;
}

void MusicAudioSink::Shutdown() {
  if (task_ == nullptr) {
    return;
  }
  // 跨任务删除走门面 Delete：内部严格「先 UnregisterTask 再 vTaskDelete」，覆盖
  // 「任务卡死 → 超时强删」分支——避免注册表残留悬垂句柄被 TaskMon 采样（sleep_audio 同款）。
  running_ = false;
  waiter_ = xTaskGetCurrentTaskHandle();  // 标记本上下文为等待者
  xTaskNotifyGive(task_);                 // 唤醒任务退出循环
  // 等任务退出循环并通知（最长 1s，防析构卡死）；超时仍强制删除。
  ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
  framework::task::Delete(task_);  // 跨任务删除：先注销后删，杜绝悬垂 TCB
  task_ = nullptr;
  waiter_ = nullptr;
}

void MusicAudioSink::OpenDecoder(int frame_ms) {
  if (opus_decoder_ != nullptr) {
    esp_opus_dec_close(opus_decoder_);
    opus_decoder_ = nullptr;
  }
  esp_opus_dec_cfg_t cfg = {};
  cfg.sample_rate = kDecodeSampleRate;
  cfg.channel = 1;  // 单声道（与对话下行同参）
  switch (frame_ms) {
    case 20: cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_20_MS; break;
    case 40: cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_40_MS; break;
    case 120: cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_120_MS; break;
    default: cfg.frame_duration = ESP_OPUS_DEC_FRAME_DURATION_60_MS; break;  // 含 60ms
  }
  cfg.self_delimited = false;
  esp_audio_err_t ret = esp_opus_dec_open(&cfg, sizeof(cfg), &opus_decoder_);
  if (ret != ESP_AUDIO_ERR_OK || opus_decoder_ == nullptr) {
    ESP_LOGE(kTag, "OPUS 解码器打开失败 (%d, %dHz/%dms)", (int)ret, kDecodeSampleRate, frame_ms);
    opus_decoder_ = nullptr;
    return;
  }
  decoder_frame_size_ = kDecodeSampleRate * frame_ms / 1000;  // 16000 * 60/1000 = 960
  ESP_LOGI(kTag, "opus dec open ok (%dHz/%dms)", kDecodeSampleRate, frame_ms);
}

void MusicAudioSink::CloseDecoder() {
  if (opus_decoder_ != nullptr) {
    esp_opus_dec_close(opus_decoder_);
    opus_decoder_ = nullptr;
  }
}

void MusicAudioSink::OpenOutputLocked() {
  gate_.store(static_cast<int8_t>(Gate::kOpen), std::memory_order_relaxed);
  if (codec_ != nullptr) {
    codec_->StartOutput(nullptr, nullptr);
  }
  if (task_ != nullptr) {
    xTaskNotifyGive(task_);  // 门开：唤醒任务消费预缓冲期暂存的帧
  }
  ESP_LOGI(kTag, "开输出（预缓冲完成）");
}

void MusicAudioSink::EnqueueOpus(const uint8_t* data, size_t len) {
  if (data == nullptr || len == 0) return;
  const Gate gate = static_cast<Gate>(gate_.load(std::memory_order_relaxed));
  // 保持期（未起播 / 已停止）：入队帧干净丢弃，不堆积、不解码（AC-14 过渡期丢弃）。
  if (gate == Gate::kHold) {
    dropped_frames_++;
    return;
  }
  bool reach_threshold = false;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    decode_queue_.emplace_back(data, data + len);
    // 预缓冲期：锁内判量（攒够阈值即标记），开门动作放锁外执行（StartOutput 可能阻塞，
    // 不持队列锁；OpenOutputLocked 内部会 notify 任务消费暂存帧）。
    if (gate == Gate::kPrebuffer && decode_queue_.size() >= kPrebufferFrames) {
      reach_threshold = true;
    }
  }
  if (reach_threshold) {
    OpenOutputLocked();
  } else if (task_ != nullptr) {
    xTaskNotifyGive(task_);
  }
}

void MusicAudioSink::OnRoutedFrame(const char* frame, size_t len, uint8_t route) {
  (void)route;  // 路由匹配由 message_channel 已保证（本对象只订阅 route_），无需再判帧内 route
  auto& ch = framework::message::MessageChannel::Instance();
  framework::message::AudioFrameView view;
  if (!framework::message::ParseAudioFrame(frame, len, ch.audio_frame_version(), &view)) {
    return;  // 解析失败（长度不足/非音频帧）安全忽略，不崩溃
  }
  EnqueueOpus(view.payload, view.payload_size);
}

void MusicAudioSink::FeedFrame(const char* frame, size_t len, uint8_t route) {
  OnRoutedFrame(frame, len, route);
}

void MusicAudioSink::TaskLoop() {
  ESP_LOGI(kTag, "audio task loop enter route=%u", static_cast<unsigned>(route_));
  while (running_) {
    // 首次/按需打开解码器（栈内打开，对齐 esp_opus_dec 栈纪律）。
    if (opus_decoder_ == nullptr) {
      OpenDecoder(60);
    }
    // 阻塞等待队列通知（portMAX_DELAY）；被 Shutdown 唤醒时 running_ 已 false，循环退出。
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (!running_) {
      ESP_LOGI(kTag, "audio task break (shutdown)");
      break;
    }
    // 未开输出（保持 / 预缓冲期）：帧留在队列（预缓冲暂存）或已被门控丢弃，消费延后。
    if (static_cast<Gate>(gate_.load(std::memory_order_relaxed)) != Gate::kOpen) {
      continue;
    }
    // 取出当前全部包（一次唤醒可能积压多帧）。
    std::deque<std::vector<uint8_t>> batch;
    {
      std::lock_guard<std::mutex> lock(mtx_);
      while (!decode_queue_.empty()) {
        batch.push_back(std::move(decode_queue_.front()));
        decode_queue_.pop_front();
      }
    }
    if (codec_ == nullptr || opus_decoder_ == nullptr) {
      continue;
    }
    for (auto& pkt : batch) {
      if (pkt.empty()) continue;
      std::vector<int16_t> pcm(static_cast<size_t>(decoder_frame_size_) * 2);
      esp_audio_dec_in_raw_t raw = {};
      raw.buffer = pkt.data();
      raw.len = static_cast<uint32_t>(pkt.size());
      raw.consumed = 0;
      esp_audio_dec_out_frame_t out = {};
      out.buffer = reinterpret_cast<uint8_t*>(pcm.data());
      out.len = static_cast<uint32_t>(pcm.size() * sizeof(int16_t));
      out.decoded_size = 0;
      esp_audio_dec_info_t info = {};
      esp_audio_err_t dec_ret = esp_opus_dec_decode(opus_decoder_, &raw, &out, &info);
      if (dec_ret == ESP_AUDIO_ERR_OK && out.decoded_size > 0) {
        pcm.resize(out.decoded_size / sizeof(int16_t));
        const int wrote = codec_->Write(pcm.data(), static_cast<int>(pcm.size()));
        if (wrote > 0) {
          written_samples_ += static_cast<uint32_t>(wrote);
        }
        ++decoded_frames_;
      }
    }
  }
  CloseDecoder();
  // 无论随后是跨任务删除还是兜底自删，句柄都会失效：先注销总账条目，
  // 避免 TaskMon 采样悬垂 TCB（sleep_audio 同款纪律）。
  framework::task::UnregisterTask(xTaskGetCurrentTaskHandle());
  // 不自删：自删无法安全释放自身栈/TCB。正常路径通知等待者（Shutdown/析构上下文）跨任务
  // 删除本任务，再由析构释放栈/TCB；异常（无等待者）兜底自删，栈仍由析构释放。
  if (waiter_ != nullptr) {
    xTaskNotifyGive(waiter_);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);  // 等待被跨任务删除
  } else {
    task_ = nullptr;
    vTaskDelete(nullptr);
  }
}

void MusicAudioSink::TaskCb(void* arg) {
  auto* self = static_cast<MusicAudioSink*>(arg);
  if (self != nullptr) {
    self->TaskLoop();
  }
  // 兜底路径（self 为空或未走 TaskLoop）同样注销；重复注销幂等。
  framework::task::UnregisterTask(xTaskGetCurrentTaskHandle());
  vTaskDelete(nullptr);
}

bool MusicAudioSink::Subscribe() {
  if (sub_id_ > 0) {
    return true;  // 已订阅，幂等
  }
  sub_id_ = framework::message::MessageChannel::Instance().SubscribeAudio(
      route_, [this](const char* frame, size_t len, uint8_t route) {
        OnRoutedFrame(frame, len, route);
      });
  if (sub_id_ > 0) {
    ESP_LOGI(kTag, "订阅 route=%u (id=%d)", static_cast<unsigned>(route_), sub_id_);
  } else {
    ESP_LOGE(kTag, "路由 %u 订阅失败", static_cast<unsigned>(route_));
  }
  return sub_id_ > 0;
}

void MusicAudioSink::Unsubscribe() {
  if (sub_id_ > 0) {
    framework::message::MessageChannel::Instance().UnsubscribeAudio(sub_id_);
    sub_id_ = 0;
    ESP_LOGI(kTag, "撤订阅 route=%u（成对撤销）", static_cast<unsigned>(route_));
  }
}

void MusicAudioSink::BeginPrebuffer() {
  {
    std::lock_guard<std::mutex> lock(mtx_);
    decode_queue_.clear();  // 替换重建 / 首次起播：排空旧残余（C-2 ④ 排空重建）
  }
  gate_.store(static_cast<int8_t>(Gate::kPrebuffer), std::memory_order_relaxed);
  if (codec_ != nullptr) {
    codec_->StopOutput();  // 预缓冲期输出保持关闭（起播等待期静默）
  }
  ESP_LOGI(kTag, "预缓冲开始（阈值 %u 帧）", static_cast<unsigned>(kPrebufferFrames));
}

void MusicAudioSink::SetActive(bool active) {
  if (active) {
    OpenOutputLocked();
  } else {
    gate_.store(static_cast<int8_t>(Gate::kHold), std::memory_order_relaxed);
    if (codec_ != nullptr) {
      codec_->StopOutput();
    }
    ESP_LOGI(kTag, "关输出（保持期：入队帧丢弃）");
  }
}

void MusicAudioSink::FlushPrebuffer() {
  // 仍在等待期才放行（已开输出 / 已停止均为幂等空操作）。
  if (static_cast<Gate>(gate_.load(std::memory_order_relaxed)) == Gate::kPrebuffer) {
    OpenOutputLocked();
  }
}

void MusicAudioSink::Reset() {
  std::lock_guard<std::mutex> lock(mtx_);
  decode_queue_.clear();
}

}  // namespace app
