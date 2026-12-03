#ifndef APP_AUDIO_AFE_AUDIO_ENGINE_H_
#define APP_AUDIO_AFE_AUDIO_ENGINE_H_

// esp-sr AFE 声学前端（裁剪版）：核心「AEC 回声消除 + VAD 语音活动」，可选「wakenet 唤醒词」。
//
// 裁剪取舍（20261114_full-duplex-voice / F-18 · T-21；20261122_vadnet-bargein / music-afe-bargein 增量）：
//   · 唤醒词**默认关闭**（enable_wakenet=false）——常规会话期唤醒由板级 wake_word 组件独立
//     承载（components/wake_word，裸麦直喂），AFE 内再开 wakenet 会重复检出、互抢音频帧；
//     **音乐播放态例外**（20261122_music-afe-bargein）：音乐态走本引擎 AEC 通路（参考通道 =
//     音乐输出），enable_wakenet=true 时唤醒词在消回声后信号上检出——裸麦路径被大音量音乐
//     削波致聋（真机复盘）的根治，同时 vadnet VAD 支持直呼打断。
//   · VAD 优先 **vadnet 神经模型**（噪声鲁棒，根治 WebRTC VAD 对削波残留/突发噪声的单帧
//     误报）——模型随唤醒词统一 SR 模型根（/assets/wake_word）由板级 EspWakeWord 物化进
//     esp-sr 全局单例，本引擎经 get_static_srmodels() 零 IO 读单例按名取用（调用方任务若为
//     PSRAM 栈禁读 flash，引擎装配须走 afe_engine_boot.h 的片内栈载体）；单例未建/未物化时
//     回退 WebRTC VAD（纯算法，AEC 不受影响），下次装配自愈重解析。
//   · 保留 AFE_TYPE_FD（全双工，含非线性回声抑制）以支持播放期持续上行。

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <vector>

#include <esp_afe_sr_models.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "afe_assembly_config.h"  // AEC/NS 装配开关常量（20261203_disable-aec）
#include "afe_fetch_gate.h"
#include "barge_in_gate.h"  // app::VadEdgeDebouncer（VAD 起音去抖纯逻辑，与 host 单测共用）

namespace app {

// 会话外空闲多久（tick）后 fetch 任务转入低功耗空等（不调用 fetch_with_delay）：
// 远大于一帧 60ms，避免会话刚开始的短暂静音被误判为空闲；又足够小以尽快切断
// 空闲期 esp-sr "Ringbuffer is empty" WARN 洪泛。
constexpr uint32_t kAfeFetchIdleThresholdTicks = pdMS_TO_TICKS(1000);

// VAD 起音去抖帧数：连续 3 帧 VAD_SPEECH（AFE 帧长 60ms → ≈180ms）才确认用户起音并
// 允许 barge-in 打断。真人插话持续时长远超 180ms；削波残留/突发噪声的瞬态过不了窗。
constexpr int kVadDebounceFrames = 3;

// AFE 声学前端引擎。生命周期：由 XiaozhiApp 持有，随音频链路启停（Init / Stop）。
class AfeAudioEngine {
public:
    // 消回声后的单声道帧回调（每帧 frame_samples_ 个 int16，16kHz）。
    using FrameCallback = std::function<void(const int16_t* samples, size_t count)>;
    // VAD 边沿回调（true = 用户起音，false = 止音）。
    using VadCallback = std::function<void(bool speaking)>;
    // wakenet 命中回调（enable_wakenet=true 时由 fetch 任务触发；20261122_music-afe-bargein）。
    using WakeCallback = std::function<void()>;

    AfeAudioEngine() = default;
    ~AfeAudioEngine();

    // 初始化。
    //   channels        : 采集总通道数（mic + 参考），须与实际喂入的交织帧一致
    //   has_reference   : 末通道是否为播放参考通道（true → input_format 末位 'R' 且 aec_init=true）
    //   frame_duration_ms: 上行帧长（60ms），决定回调帧长
    //   enable_wakenet  : 是否装载 AFE 内置唤醒词（音乐态打断通路用，20261122_music-afe-bargein；
    //                     默认 false——会话期唤醒由板级 wake_word 承载，详见文件头注释）。
    //                     wakenet 模型同走 esp-sr 全局单例按名取用（wn 前缀），未物化时关闭。
    // 返回 false 表示 AFE 不可用（调用方须降级为半双工，不得阻断主链路）。
    // 注意：Init 含 vadnet/wakenet 模型 create 的 flash 读（sdcard 模式重开模型文件），
    // PSRAM 栈任务须走 afe_engine_boot.h 片内栈载体，不得直接调用。
    bool Init(int channels, bool has_reference, int frame_duration_ms,
              bool enable_wakenet = false);

    // 喂入交织多通道 PCM（mic 与 ref 交替）。frames 为**单通道**帧数。
    // 本函数只做入队（持锁时间仅够一次拷贝）；按 AFE feed chunk 边界切分并调用
    // afe_feed（内含 AEC FFT 重计算）由低优先级 FetchTask 执行，避免高优先级
    // 采集任务独占 CPU 饿死同核 IDLE / 抢占播放任务。
    void Feed(const int16_t* interleaved, size_t frames);

    // 复位 AFE 缓冲（丢弃上次会话残留，如播报切换 / 采集排空后调用）。
    void Reset();

    // 停止并释放（停 fetch 任务 + 销毁 AFE 实例）。析构会自动调用。
    void Stop();

    void SetFrameCallback(FrameCallback cb) { frame_cb_ = std::move(cb); }
    void SetVadCallback(VadCallback cb) { vad_cb_ = std::move(cb); }
    void SetWakeCallback(WakeCallback cb) { wake_cb_ = std::move(cb); }

    // AFE 是否可用（不可用时上层走半双工路径）。
    bool ready() const { return afe_data_ != nullptr; }
    // VAD 是否启用 vadnet 神经模型（false = WebRTC 回退档；诊断/真机回归用）。
    bool vadnet_active() const { return vadnet_active_; }
    // AFE 单通道 feed chunk 样本数（0 = 不可用）。
    int feed_chunk_samples() const;
    // feed 缓冲超限丢旧累计（自引擎装配起；Reset 会话边界清零）——20261123_bargein-echo-gate
    // AC-146：采集任务每批上行采样该值，监测窗内增长即判 mic/参考对齐不可信（丢帧错位），
    // 喂入 barge-in 门控禁打断。
    uint32_t feed_overflow_count() const { return feed_overflow_count_.load(std::memory_order_relaxed); }

private:
    static void FetchTaskEntry(void* arg);
    void FetchTask();
    void HandleFetchResult(const afe_fetch_result_t* result);

    // ── 固定容量 PCM 缓冲（2026-11-27 真机 std::bad_alloc 复盘）──
    // 原实现用 std::vector 承载 feed/output 缓冲：FetchTask 每轮 swap 走容量、下次 Feed 又从 0
    // 翻倍扩容，运行期反复向堆申请/释放数十 KB 大块；一旦连续块不足（dhuman 渲染与 TTS 同期
    // 占用），_M_range_insert 内 operator new 抛 bad_alloc，而工程 -fno-exceptions 下
    // __cxa_allocate_exception 直接 abort（真机 22:03 播报期重启实证）。
    // 改为 Init 期一次性分配（PSRAM 优先、内部兜底）、运行期零动态分配；分配失败仅降级半双工。
    int16_t* feed_buf_ = nullptr;        // 待喂交织缓冲（线性，头部为最旧样本）
    size_t feed_cap_samples_ = 0;        // 容量（int16 元素数）
    size_t feed_len_ = 0;                // 当前有效样本数
    int16_t* fetch_scratch_ = nullptr;   // fetch 任务搬运区（容量同 feed_buf_，免每轮 malloc）
    int16_t* out_buf_ = nullptr;         // AFE 输出成帧缓冲（单声道）
    size_t out_cap_samples_ = 0;
    size_t out_len_ = 0;

    bool AllocBuffers();
    void FreeBuffers();
    int16_t* AllocSamples(size_t samples);
    void NoteFeedOverflow();                              // 丢旧计数 + 2 的幂节流告警
    void PrependToFeed(const int16_t* src, size_t n);     // 尾块插回队首（调用方持锁）

    const esp_afe_sr_iface_t* afe_iface_ = nullptr;
    esp_afe_sr_data_t* afe_data_ = nullptr;
    TaskHandle_t fetch_task_ = nullptr;
    int channels_ = 1;             // 采集总通道数
    int frame_samples_ = 960;      // 回调帧长（单声道样本数）

    std::mutex feed_mutex_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> task_exited_{false};
    // VAD 起音去抖（20261122_vadnet-bargein）：连续 kVadDebounceFrames 帧才确认起音，
    // 防削波残留/突发噪声的单帧 VAD_SPEECH 误打断播报。仅 fetch 任务读写。
    VadEdgeDebouncer vad_debouncer_{kVadDebounceFrames};
    bool vadnet_active_ = false;   // vadnet 神经 VAD 是否生效（Init 时判定，只读）
    // 最近一次成功喂数的 tick（会话外不 feed → 保持旧值 → fetch 转空闲空等）。
    std::atomic<uint32_t> last_feed_tick_{0};
    // feed 缓冲超限丢旧累计（fetch/feed 上下文写、任意任务读；诊断 + AC-146 门控喂入）。
    std::atomic<uint32_t> feed_overflow_count_{0};
    FrameCallback frame_cb_;
    VadCallback vad_cb_;
    WakeCallback wake_cb_;         // wakenet 命中回调（enable_wakenet=true 时有效）

    // ── AFE 输出帧峰值埋点（20261124_self-echo-loop · AC-166 三案区分之一）──
    // 近窗（kAfeOutPeakWindowFrames 帧 ≈3s）消回声后信号峰值，仅 fetch 任务读写
    //（HandleFetchResult 累计 + 周期打印 + 复位，无跨任务并发）。诊断口径：上行批
    // 原始 mic 峰值活跃而本值长期 ≈0 ⇒ AEC 消光/切碎案定案（与 mic 原始 [MIC] 统计、
    // mic_slot 状态三案对齐，静音复现时一处日志即可定案）。
    int afe_out_peak_ = 0;         // 窗内 AEC 后帧峰值（int16 口径）
    int afe_out_frame_cnt_ = 0;    // 窗内已累计帧数
};

}  // namespace app

#endif  // APP_AUDIO_AFE_AUDIO_ENGINE_H_
