#ifndef APP_AUDIO_AFE_FETCH_GATE_H_
#define APP_AUDIO_AFE_FETCH_GATE_H_

#include <cstdint>

namespace app {

// AFE fetch 空闲期判据（纯函数，便于 host 单测）：
// 距最近一次 feed 的 tick 差超过阈值即认为处于会话外空闲，此时不应调用 esp-sr 的
// fetch_with_delay——库在 ringbuffer 空时每 200ms 打一条 "Ringbuffer of AFE is empty"
// WARN，QEMU 下会形成日志/CPU 洪泛，把 Booting 屏与 REPL 一起拖死。
// 用 uint32_t 减法天然处理 tick 环绕；last_feed_tick_ 初值 0、当前 tick 通常远大于 0，
// 故开机未 feed 时判为空闲，符合预期。
inline bool AfeFetchIdle(uint32_t now_tick, uint32_t last_feed_tick,
                         uint32_t idle_threshold_ticks) {
    return static_cast<uint32_t>(now_tick - last_feed_tick) > idle_threshold_ticks;
}

}  // namespace app

#endif  // APP_AUDIO_AFE_FETCH_GATE_H_
