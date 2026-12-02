#pragma once
#include <cstdint>

/* 渲染资源生命周期门禁纯判定（20261109_dh-render-uaf，AC-95 / AC-96）。
 *
 * 与 dh_load_gate.h / dh_display_gate.h 同范式：零 ESP / RTOS 依赖，host 可直接编译进 Unity
 * 单测；固件侧 DigitalHuman::EnsureLoaded / ReloadTheme 与单测同源引用，避免各写一套判定。
 *
 * 不变量（design §11）：只有「呈现态已关闭 + 渲染任务自报空闲 + 无交还在途 + 无其它重建在途」
 * 四条同时成立，才允许卸载或重建主题与运行时；否则一律等待或拒绝，绝不静默放行。
 * 这是 2026-11-09 QEMU 日志里 theme_unload() 与渲染帧并发导致 UAF 的防线。
 */
namespace app {

enum class LifecycleDecision : uint8_t {
    kAllow = 0,   // 允许进入卸载/重建临界区
    kWait = 1,    // 继续等渲染任务落回空闲
    kReject = 2,  // 等待超时 / 交还在途 / 已有重建在途 → 本次放弃并保持暂停
};

struct LifecycleState {
    bool presenting;        // 数字人是否仍在呈现态
    bool render_idle;       // 渲染任务是否已自报空闲（不访问任何缓冲）
    bool unloading;         // 非阻塞交还是否进行中
    bool rebuild_busy;      // 是否已有其它任务在装载/重建
    uint32_t waited_ms;     // 已等待时长
    uint32_t wait_limit_ms; // 有界等待上限（超时即拒绝，不得静默放行）
};

/* 判定一次是否允许重建。调用方在等待循环里反复以新快照调用本函数。 */
inline LifecycleDecision dh_lifecycle_decide(const LifecycleState& s) {
    if (s.unloading || s.rebuild_busy) return LifecycleDecision::kReject;
    // fail-closed：等待一旦超时即拒绝本次重建，即便此时渲染刚好空闲也不静默放行；
    // 调用方须重新起一轮等待（重置 waited_ms），避免在超时边沿抢进临界区。
    if (s.waited_ms >= s.wait_limit_ms) return LifecycleDecision::kReject;
    if (s.presenting || !s.render_idle) return LifecycleDecision::kWait;
    return LifecycleDecision::kAllow;
}

/* 是否真的需要执行重量级装载：已装载或已有装载在途都不得再装一次（AC-95 幂等）。 */
inline bool dh_lifecycle_should_load(bool loaded, bool busy) {
    return !loaded && !busy;
}

/* 「判忙 + 置忙」的原子性口径（固件侧由 std::atomic<bool>::exchange(true) 兑现）。
 * 两个并发调用者只有第一个能拿到 true，第二个必须放弃或等待，不得重复装载。 */
inline bool dh_lifecycle_try_claim(bool* busy) {
    if (busy == nullptr || *busy) return false;
    *busy = true;
    return true;
}

}  // namespace app
