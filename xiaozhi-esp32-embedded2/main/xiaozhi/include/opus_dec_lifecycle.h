#pragma once
// 20261201_opus-dec-lifecycle：OPUS 解码器生命周期并发安全的纯逻辑门面
// （零业务依赖，host 经 __has_include 分支与固件结构同构，host 可测）。
//
// 契约：spec.md F-28 AC-202、design.md §3.20「解码器生命周期互斥」段、
// integration-test.md IP-30/IT-30。真机根因复盘见 changes/20261201_opus-dec-lifecycle/。
//
// 职责：① 离线提示重复唤起的有界等待决策（杜绝旧任务收尾 close 置空新任务句柄）；
//       ② 离线解码器上下文策略（open/decode/close 仅限播报任务栈内）；
//       ③ 会话解码器 close-重建与 decode 的同锁互斥（关闭检查-调用 TOCTOU 窗口）。

#include <cstddef>
#include <cstdint>

// 锁原语按编译环境二选一（include 必须在 namespace 外，防止污染 std 查找）：
// 固件档 FreeRTOS 静态互斥量；host 档 std::mutex/std::thread（真线程并发可测）。
#if __has_include(<freertos/FreeRTOS.h>)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#define XZ_OPUS_DEC_GUARD_USE_FREERTOS 1
#else
#include <mutex>
#endif

namespace app::opus_dec_lifecycle {

// ── ① 离线提示重复唤起：旧任务退出等待决策 ──

// 旧播报任务退出等待预算（固件常量）：超时即降级，绝不无限阻塞事件上下文。
inline constexpr uint32_t kPrevExitWaitBudgetMs = 1000;

enum class RestartDecision {
    kLaunch,         // 旧任务已退出 → 可安全拉起新播报任务
    kWaitPrevExit,   // 旧任务仍在途且未超预算 → 继续有界等待
    kDegradeArmOnly, // 等待超预算 → 降级：跳过本轮播报、仅装载 10s 回钟表定时器（AC-197 降级支）
};

// 单轮等待决策：旧任务退出即放行；在途则等待；超预算即降级。
// 违反此决策即复现真机 handle(0)：cancel 置位后不等收尾就复用成员句柄拉新任务。
inline RestartDecision DecideRestart(bool prev_exited, uint32_t waited_ms,
                                     uint32_t budget_ms = kPrevExitWaitBudgetMs) {
    if (prev_exited) return RestartDecision::kLaunch;
    if (waited_ms >= budget_ms) return RestartDecision::kDegradeArmOnly;
    return RestartDecision::kWaitPrevExit;
}

// ── ② 离线解码器上下文策略 ──
// offline_decoder_ 的 open/decode/close 只允许发生在播报任务栈内（esp_opus_dec 栈开销大，
// 事件/网络回调上下文禁止触碰——历史 panic 红线）。收敛后句柄不再以可跨任务写的成员共享。

enum class DecoderCtx {
    kPlaybackTask,  // 离线播报专用任务（充裕栈）
    kEventTask,     // 事件分发/应用状态任务（小栈）
    kNetCallback,   // WS 接收回调链（曾把 tcp_receive 撑爆）
};

inline bool MayTouchOfflineDecoder(DecoderCtx ctx) {
    return ctx == DecoderCtx::kPlaybackTask;
}

// ── ③ 会话解码器同锁互斥 ──
// close-重建（ReopenDecoder/OpenAudioCodec）与 decode（DecodePacketToPlayback）必须经同一
// 把锁串行：锁内检查句柄有效性并立即调用，杜绝"检查时非空、调用前被他人 close 置空"。
// host 档用 std::mutex，固件档用 FreeRTOS 静态互斥量——两分支结构同构（host 真线程并发测试）。

#ifdef XZ_OPUS_DEC_GUARD_USE_FREERTOS
class SessionDecoderGuard {
 public:
    SessionDecoderGuard() {
        lock_ = xSemaphoreCreateMutexStatic(&lock_storage_);
    }
    // 禁拷贝/移动：句柄与锁一一对应
    SessionDecoderGuard(const SessionDecoderGuard&) = delete;
    SessionDecoderGuard& operator=(const SessionDecoderGuard&) = delete;

    // 持锁执行 decode：句柄有效时调用 fn(decoder)（检查与调用原子），无效返回 false 不执行。
    template <typename F>
    bool WithDecoder(F&& fn) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        if (decoder_ == nullptr) {
            xSemaphoreGive(lock_);
            return false;
        }
        fn(decoder_);
        xSemaphoreGive(lock_);
        return true;
    }

    // 持锁执行 close+open：fn(old_decoder) 负责 close 旧句柄并打开/返回新句柄（失败返回 nullptr）。
    template <typename F>
    void Reopen(F&& fn) {
        xSemaphoreTake(lock_, portMAX_DELAY);
        decoder_ = fn(decoder_);
        xSemaphoreGive(lock_);
    }

    // 锁内查询句柄是否已打开（供装配门控判定，避免裸读成员）。
    bool HasDecoder() {
        xSemaphoreTake(lock_, portMAX_DELAY);
        const bool has = decoder_ != nullptr;
        xSemaphoreGive(lock_);
        return has;
    }

 private:
    void* decoder_ = nullptr;       // esp_opus_dec 句柄（仅在锁内读写）
    StaticSemaphore_t lock_storage_;
    SemaphoreHandle_t lock_;
};

#else
#include <mutex>

class SessionDecoderGuard {
 public:
    SessionDecoderGuard() = default;
    SessionDecoderGuard(const SessionDecoderGuard&) = delete;
    SessionDecoderGuard& operator=(const SessionDecoderGuard&) = delete;

    template <typename F>
    bool WithDecoder(F&& fn) {
        std::lock_guard<std::mutex> g(lock_);
        if (decoder_ == nullptr) return false;
        fn(decoder_);
        return true;
    }

    template <typename F>
    void Reopen(F&& fn) {
        std::lock_guard<std::mutex> g(lock_);
        decoder_ = fn(decoder_);
    }

    // 锁内查询句柄是否已打开（供装配门控判定，避免裸读成员）。
    bool HasDecoder() {
        std::lock_guard<std::mutex> g(lock_);
        return decoder_ != nullptr;
    }

 private:
    void* decoder_ = nullptr;  // esp_opus_dec 句柄（仅在锁内读写）
    std::mutex lock_;
};

#endif  // __has_include(<freertos/FreeRTOS.h>)

}  // namespace app::opus_dec_lifecycle
