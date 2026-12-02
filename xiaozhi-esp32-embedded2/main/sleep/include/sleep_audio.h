// 睡眠音乐独立音频管线（sleep 组件 T-13 + T-19，spec F-2 AC-1~AC-6 / embedded2-api §1.7）。
//
// 职责：在传输层按 route 订阅睡眠音乐帧（与小智 route-0 对话下行物理为两条管线，由 route
// 订阅状态保证互斥），经自有解码/播放任务（栈 ≥24KB，对齐 esp_opus_dec 栈纪律）输出到板级
// codec。服务端以 route=2 标记音乐帧（xiaozhi-server F-2 S-3 SLEEP_MUSIC_ROUTE_ID），设备侧
// 不订阅即被通道层丢弃（设计如此）。
//
// 接线（sleep_app.cc）：
//   SleepApp::Init   建本对象（codec 延迟绑定，Init 时 board 可能未就绪）；
//   SleepApp::Start  绑 codec + SubscribeAudio(route)；
//   OnMusicMessage   music start → SetActive(true)（unduck 起播）/ stop → SetActive(false)（duck）；
//   Pause/Resume     仅切 active（保留订阅）；
//   Stop/ExitSleep   UnsubscribeAudio + Reset（清残留）；
//   ~SleepApp        Shutdown（停任务，早于对象析构）。
//
// 不变量：与 route-0 共享 DAC，但由 route 订阅状态保证互斥、不并发写 codec_；音频重操作只
// 在本任务栈内；route 0 对话下行不受影响（本对象只订阅 route 2）。

#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

#include "device/codec.h"    // framework::CodecDevice
#include "freertos/FreeRTOS.h"  // portMAX_DELAY / pdTRUE / pdPASS 等
#include "freertos/task.h"      // TaskHandle_t / xTaskCreatePinnedToCore / ulTaskNotifyTake
#include "message_channel.h"  // framework::message::MessageChannel / AudioHandler

namespace app {

// 睡眠音乐路由 id（REQ-15 语音分流）：与服务端 xiaozhi-server F-2 S-3 的 SLEEP_MUSIC_ROUTE_ID=2
// 对齐。常量按用户拍板置于本模块（不污染框架通道层，REQ-11「本层不内置任何业务名称」）。
constexpr uint8_t kAudioRouteSleepMusic = 2;

class SleepAudioSink {
 public:
  // codec：板级播放设备（QEMU 下 QemuCodecDevice；未就绪则静默）。route：订阅的路由 id。
  explicit SleepAudioSink(framework::CodecDevice* codec, uint8_t route = kAudioRouteSleepMusic);
  ~SleepAudioSink();

  SleepAudioSink(const SleepAudioSink&) = delete;
  SleepAudioSink& operator=(const SleepAudioSink&) = delete;

  // 延迟绑定播放设备（Init 时 board 可能未就绪；进入睡眠态 Start 时再取真实 codec）。
  void AttachCodec(framework::CodecDevice* codec);

  // 订阅 / 退订（T-13）：进入睡眠态 Start 时 Subscribe；彻底退出会话时 Unsubscribe。
  // 返回是否订阅成功（>0 = 已注册 route 监听者）。
  bool Subscribe();
  void Unsubscribe();

  // 播放门控（T-13）：music start → SetActive(true)（unduck 起播）/ stop → SetActive(false)（duck 静默）。
  void SetActive(bool active);

  // 清解码队列（F-4 AC-7 退出清残留）：仅清，不断订阅。
  void Reset();

  // 停任务（早于对象析构；回调在锁外执行，与既有退订纪律一致）。
  void Shutdown();

  // 注入 / 处理入口（handler 与测试共用）：整帧字节（含 v3 路由头）→ 解析取净荷 → 入解码队列。
  // 测试经此绕过 MessageChannel 私有 OnData 直接构造 route-2 帧验证链路。
  void FeedFrame(const char* frame, size_t len, uint8_t route);

  // 统计（测试断言）：已解码帧数、已写 codec 样本数。
  uint32_t decoded_frames() const { return decoded_frames_; }
  uint32_t written_samples() const { return written_samples_; }
  int sub_id() const { return sub_id_; }

 private:
  void OnRoutedFrame(const char* frame, size_t len, uint8_t route);
  void TaskLoop();
  static void TaskCb(void* arg);
  void OpenDecoder(int frame_ms);
  void CloseDecoder();
  void EnqueueOpus(const uint8_t* data, size_t len);

  framework::CodecDevice* codec_ = nullptr;
  uint8_t route_ = kAudioRouteSleepMusic;
  int sub_id_ = 0;

  void* opus_decoder_ = nullptr;       // esp_opus_dec 句柄（栈内打开）
  int decoder_frame_size_ = 960;       // 解码输出样本数（16k/60ms），随帧长重建更新

  std::atomic<bool> active_{false};    // 播放门控（duck/unduck）
  bool running_ = false;               // 任务运行标志
  TaskHandle_t task_ = nullptr;
  TaskHandle_t waiter_ = nullptr;      // Shutdown/析构等待者（跨任务删除同步）
  StackType_t* stack_ = nullptr;       // 任务栈（PSRAM，不可用时回退片内），析构释放
  StaticTask_t* tcb_ = nullptr;        // 静态 TCB，析构释放
  std::mutex mtx_;                     // 保护 decode_queue_
  std::deque<std::vector<uint8_t>> decode_queue_;

  uint32_t decoded_frames_ = 0;
  uint32_t written_samples_ = 0;
};

}  // namespace app
