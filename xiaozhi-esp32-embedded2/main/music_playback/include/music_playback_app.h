// 音乐播放前台应用（music-playback T-7，embedded2-api C-1/C-2/C-3）。
//
// 职责：实现 app::Application 生命周期接口并注册到音乐播放二级态（app::kMusicPlaying），
// 由 AppManager 在状态迁移时统一编排（Start / Pause / Resume）。本应用不呈现画面（音乐态
// 保持既有前台画面），只做三件事：
//   ① 信令订阅：Init 期订阅 music_playback 信令类型（C-2），解析产物驱动状态事件投递
//      （start → kMusicEnter / stop → kMusicExit，迁移与生命周期编排归状态机 + AppManager）；
//   ② 音频管线：进入态时建 route-3 订阅 + 预缓冲后开输出（经 MusicAudioSink）；替换 start
//      排空重建；退出撤订阅成对、残余帧干净丢弃（AC-14）；
//   ③ 会话静默（C-3）：**零新增上行门控**——进入音乐态的迁移让 AppManager 对会话应用统一
//      Pause=停会话（既有语义：停上行任务、关采集、清播放队列），本应用不做任何额外动作。
//
// 生命周期语义（对齐 AppManager 编排 + embedded2-api §4 编排）：
//   Start/Resume = 激活管线（绑 codec + 订阅 route-3 + 预缓冲）；两者收敛同一实现——
//     音乐 → 钟表 → 再次点歌的路径里，AppManager 判「回到上一个应用」走 Resume，
//     故 Resume 必须能从零重建管线（Pause 是全量拆管，无后台驻留语义）。
//   Pause        = 全量拆管（撤订阅、排残余、关输出）；音乐会话不保留后台（唤醒打断 / 停止
//     退出都终结本次音乐会话，重复 stop / 迟到 stop 幂等空操作）。
//   Stop         = 应用自身退出收摊（同 Pause 全量拆管；管理器永不调用，契约保留实现）。
//
// 断连退出（AC-13）：本应用订阅框架 WS 层的连接断开事实事件（kWebSocketEventBase 的
// kDisconnected / kError，framework::WebSocketService 在真实传输断开时投递）——音乐态下
// 真实断连随链投递 kMusicExit 迁出音乐态。**不**订阅应用域 kCloudDown：会话应用 Pause
// （StopChat，保留传输层）同样会投 kCloudDown——进入音乐态编排（先 Pause 会话后 Start
// 音乐）产生的该事件是生命周期副产物而非断连，据此区分才是精确触发（会话关闭不动传输）。

#ifndef APP_MUSIC_PLAYBACK_MUSIC_PLAYBACK_APP_H_
#define APP_MUSIC_PLAYBACK_MUSIC_PLAYBACK_APP_H_

#include <cstdint>
#include <memory>
#include <string>

#include "app_interface.h"     // app::Application（生命周期接口，app-manager REQ-1）
#include "event_bus.h"         // framework::Subscriber（WS 断连事实事件订阅，AC-13）
#include "main_state.h"        // framework::MainState（二级态类型）
#include "music_audio_sink.h"  // app::MusicAudioSink（独立音乐音频管线）

#ifdef XIAOZHI_AEC_CAPABLE
#include "afe_audio_engine.h"  // app::AfeAudioEngine（打断监听引擎，20261122_music-afe-bargein）
#include "device/codec.h"      // framework::CodecDevice（打断通路采集输入）
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <vector>
#endif

#include <esp_timer.h>

namespace app {

class MusicPlaybackApp : public Application, public framework::Subscriber {
 public:
  MusicPlaybackApp() = default;
  ~MusicPlaybackApp() override;

  esp_err_t Init() override;      // 一次性：订阅 music_playback 信令 + kCloudDown（断连退出）
  esp_err_t Start() override;     // 进入前台：激活管线（订阅 route-3 + 预缓冲后开输出）
  esp_err_t Stop() override;      // 应用生命周期结束：全量拆管（同 Pause）
  esp_err_t Pause() override;     // 让出前台：全量拆管（撤订阅、排残余、关输出）
  esp_err_t Resume() override;    // 回到前台：重建管线（与 Start 收敛同一实现）
  framework::MainState State() const override;

  // 总线事件（framework::Subscriber，AC-13）：传输层断连（kDisconnected / kError）→
  // 音乐态随既有连接断开链退出。
  void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

  // 信令入口（Init 期订阅回调）：解析 music_playback 信令并驱动状态事件投递
  // （start → kMusicEnter；播放中重复 start → 替换重建；stop → kMusicExit；幂等空操作见实现）。
  void OnMusicMessage(const std::string& payload);

  // 状态查询（QEMU e2e / 诊断观测面）。
  bool active() const { return active_; }
  const std::string& track() const { return track_; }

 private:
  void ActivatePipeline();              // Start/Resume 收敛：绑 codec + 订阅 + 预缓冲
  void TeardownPipeline();              // Pause/Stop 收敛：撤订阅 + 排残余 + 关输出
  void EnsurePrebufferTimer();          // 预缓冲兜底定时器（帧稀疏时 1s 放行，幂等创建）
  static void PrebufferTimerCb(void* arg);

  std::unique_ptr<MusicAudioSink> sink_;  // 独立音乐音频管线（Init 创建、Start 订阅）
  bool inited_ = false;
  bool entered_ = false;              // 音乐会话存活（前台激活中；Pause 即终结）
  bool active_ = false;               // 与 entered_ 同步（保留双标志对齐 sleep 命名习惯）
  std::string track_;                 // 当前曲目呈现名（start 信令携带，日志/观测用）

  int signal_sub_id_ = 0;             // music_playback 信令订阅 id（退订须早于本对象析构）
  bool ws_disconnected_subscribed_ = false;  // WS 断连事实事件订阅在位标志（析构成对退订）
  bool ws_error_subscribed_ = false;         // WS 错误事实事件订阅在位标志（析构成对退订）
  esp_timer_handle_t prebuffer_timer_ = nullptr;  // 预缓冲兜底定时器（一次性）

#ifdef XIAOZHI_AEC_CAPABLE
  // ── 打断监听通路（20261122_music-afe-bargein）：音乐态 AFE 三件套 ──
  // 采集（codec 立体声 [mic, ref]，引用计数与 xiaozhi 会话共享）→ AfeAudioEngine
  //（AEC 消音乐回声 + vadnet VAD + wakenet）→ 命中即「发 abort 停服务端泵 + 投
  // kMusicBargeIn」。生命周期随 Activate/Teardown 成对；引擎装配走片内栈载体
  //（afe_engine_boot.h），采集任务 PSRAM 栈（只读 I2S + 喂内存缓冲，零 flash 访问）。
  static constexpr int kBargeInChunk = 320;       // 16k × 20ms（单通道帧数，对齐板级口径）
  static constexpr int kBargeInTaskStackBytes = 8192;  // 对齐板级 WakeNet/采集口径

  void StartBargeInMonitor();               // Activate 期启动（codec 输入 + 引擎 + 采集任务）
  void StopBargeInMonitor();                // Teardown 期成对停止（幂等）
  static void BargeInCaptureTask(void* arg);
  void RunBargeInCapture();
  void OnBargeInDetected();                 // wakenet 命中 / VAD 起音收敛出口（一次会话至多一次）

  std::unique_ptr<app::AfeAudioEngine> bargein_engine_;  // 打断监听引擎
  framework::CodecDevice* bargein_codec_ = nullptr;      // 采集 codec（板级现取，Teardown 置空）
  bool bargein_running_ = false;          // 采集任务存活标志（Stop 置 false 令其退出）
  bool bargein_fired_ = false;            // 本轮音乐会话打断已触发（防 abort/事件风暴）
  TaskHandle_t bargein_task_ = nullptr;   // 采集任务句柄（Launch 创建，DeleteWithCaps 回收）
  SemaphoreHandle_t bargein_exited_ = nullptr;  // 采集任务退出信号（对齐 moe_wake 回收口径）
  std::vector<int16_t> bargein_stereo_;   // 交织帧缓冲（[mic, ref]）
#endif
};

}  // namespace app

#endif  // APP_MUSIC_PLAYBACK_MUSIC_PLAYBACK_APP_H_
