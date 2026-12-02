// 音乐播放独立音频汇（music-playback T-7，embedded2-api C-2 / data-model §4 设备端内存态）。
//
// 职责：在传输层按 route-3 订阅聊天态音乐帧（与小智 route-0 对话下行、睡眠 route-2 音乐
// 物理为三条管线，由 route 订阅状态保证互斥），经自有解码/播放任务（栈 64KB 放 PSRAM，
// 对齐 esp_opus_dec 栈纪律与 AGENTS 内存纪律）输出到板级 codec。服务端以 route=3 标记
// 聊天态音乐帧（xiaozhi-esp32-server ChatMusicPump），设备侧不订阅即被通道层丢弃（设计如此）。
//
// 输出门控三态（data-model §4：起播等待期静默 / 停止过渡期丢弃残余帧）：
//   kHold       —— 保持期（未起播 / 已停止）：入队帧干净丢弃、不堆积（AC-14 残余帧丢弃）；
//   kPrebuffer  —— 起播等待期：帧入队暂存、输出保持关闭（静默），队列攒够 kPrebufferFrames
//                  帧或应用侧兜底定时器到点 → 自动转 kOpen（C-2 ① 预缓冲后开输出）；
//   kOpen       —— 播放期：入队帧解码写出（codec StartOutput 已开）。
//
// 接线（music_playback_app.cc）：
//   Init                建本对象（codec 延迟绑定，Init 时 board 可能未就绪）；
//   Start/Resume        绑 codec + SubscribeAudio(route-3) + BeginPrebuffer（预缓冲后开输出）；
//   替换 start          RestartPrebuffer（排空重建管线，C-2 ④）；
//   Pause/Stop/退出     SetActive(false) + Unsubscribe + Reset（撤订阅成对、残余帧干净丢弃）；
//   ~MusicPlaybackApp   Shutdown（停任务，早于对象析构）。
//
// 不变量：与 route-0/route-2 共享 DAC，但由 route 订阅状态保证互斥、不并发写 codec_；
// 音频重操作只在本任务栈内；route-0 对话下行与 route-2 睡眠音乐不受影响（只订阅 route-3）。

#ifndef APP_MUSIC_PLAYBACK_MUSIC_AUDIO_SINK_H_
#define APP_MUSIC_PLAYBACK_MUSIC_AUDIO_SINK_H_

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#include "device/codec.h"       // framework::CodecDevice
#include "freertos/FreeRTOS.h"  // portMAX_DELAY / pdTRUE 等
#include "freertos/task.h"      // TaskHandle_t / xTaskCreatePinnedToCore / ulTaskNotifyTake
#include "message_channel.h"    // framework::message::MessageChannel / AudioHandler
#include "music_routes.h"       // app::kAudioRouteChatMusic（路由值单点真源，embedded2-api §1）

namespace app {

// 聊天态音乐路由 id 取 music_routes.h 的 kAudioRouteChatMusic（单点真源，勿在此另定义）。

class MusicAudioSink {
 public:
  // codec：板级播放设备（QEMU 下 QemuCodecDevice；未就绪则静默）。route：订阅的路由 id。
  explicit MusicAudioSink(framework::CodecDevice* codec, uint8_t route = kAudioRouteChatMusic);
  ~MusicAudioSink();

  MusicAudioSink(const MusicAudioSink&) = delete;
  MusicAudioSink& operator=(const MusicAudioSink&) = delete;

  // 延迟绑定播放设备（Init 时 board 可能未就绪；进入音乐态 Start 时再取真实 codec）。
  void AttachCodec(framework::CodecDevice* codec);

  // 订阅 / 退订（C-2）：进入音乐态 Start 时 Subscribe；退出/被打断时 Unsubscribe（成对撤销）。
  // 返回是否订阅成功（>0 = 已注册 route 监听者）。
  bool Subscribe();
  void Unsubscribe();

  // 起播等待期（C-2 ① 预缓冲）：清空旧队列、转入 kPrebuffer——帧入队暂存、输出保持关闭；
  // 队列攒够 kPrebufferFrames 帧自动开输出。替换起播（播放中再收 start）复用本入口排空重建。
  void BeginPrebuffer();

  // 输出门控（C-2）：开输出（kOpen，codec StartOutput）/ 关输出（kHold，codec StopOutput）。
  // 关闭期间到达的帧干净丢弃（AC-14 过渡期丢弃）。
  void SetActive(bool active);

  // 预缓冲兜底放行（应用侧 1s 兜底定时器调用）：仍在等待期则立即开输出（帧稀疏时不至于无声）。
  void FlushPrebuffer();

  // 排空队列（C-2 ③④ 停止/替换重建）：仅清队列，不断订阅、不动门控。
  void Reset();

  // 停任务（早于对象析构；回调在锁外执行，与既有退订纪律一致）。
  void Shutdown();

  // 注入 / 处理入口（handler 与测试共用）：整帧字节（含 v3 路由头）→ 解析取净荷 → 按门控入队/丢弃。
  // 与 sleep_audio 同款：测试可经此绕过 MessageChannel 私有 OnData 直接构造 route-3 帧验证链路。
  void FeedFrame(const char* frame, size_t len, uint8_t route);

  // 统计（测试断言）：已解码帧数、已写 codec 样本数、门控丢弃帧数、订阅 id。
  uint32_t decoded_frames() const { return decoded_frames_; }
  uint32_t written_samples() const { return written_samples_; }
  uint32_t dropped_frames() const { return dropped_frames_; }
  int sub_id() const { return sub_id_; }

 private:
  // 输出门控三态（见头注）：kHold 丢弃 / kPrebuffer 预缓冲 / kOpen 播放。
  enum class Gate : int8_t { kHold = 0, kPrebuffer = 1, kOpen = 2 };

  void OnRoutedFrame(const char* frame, size_t len, uint8_t route);
  void TaskLoop();
  static void TaskCb(void* arg);
  void OpenDecoder(int frame_ms);
  void CloseDecoder();
  void EnqueueOpus(const uint8_t* data, size_t len);
  void OpenOutputLocked();  // 由 Prebuffer 自动放行 / SetActive(true) 共用（开 codec 输出）

  framework::CodecDevice* codec_ = nullptr;
  uint8_t route_ = kAudioRouteChatMusic;
  int sub_id_ = 0;

  void* opus_decoder_ = nullptr;       // esp_opus_dec 句柄（栈内打开）
  int decoder_frame_size_ = 960;       // 解码输出样本数（16k/60ms）

  std::atomic<int8_t> gate_{static_cast<int8_t>(Gate::kHold)};  // 输出门控（kHold/kPrebuffer/kOpen）
  bool running_ = false;               // 任务运行标志
  TaskHandle_t task_ = nullptr;
  TaskHandle_t waiter_ = nullptr;      // Shutdown/析构等待者（跨任务删除同步）
  StackType_t* stack_ = nullptr;       // 任务栈（PSRAM，不可用时回退片内），析构释放
  StaticTask_t* tcb_ = nullptr;        // 静态 TCB，析构释放
  std::mutex mtx_;                     // 保护 decode_queue_
  std::deque<std::vector<uint8_t>> decode_queue_;

  uint32_t decoded_frames_ = 0;
  uint32_t written_samples_ = 0;
  uint32_t dropped_frames_ = 0;        // 门控丢弃帧计数（AC-14 观测面，仅诊断用）
};

}  // namespace app

#endif  // APP_MUSIC_PLAYBACK_MUSIC_AUDIO_SINK_H_
