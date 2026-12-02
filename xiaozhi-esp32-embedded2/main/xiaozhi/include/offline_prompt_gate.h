#pragma once
// 20261130_offline-wake-prompt：离线唤起本地播报的纯逻辑门控（零 ESP 依赖，host 可测）。
// 契约：spec.md F-28 AC-196~200、design.md §3.20、integration-test.md IP-29/IT-29。
// 职责：① 播报结束才装载 10s 定时器的时序判定；② 播报与服务端 TTS 的 codec 占用互斥；
//       ③ 失败降级仍装载定时器（保证一定回钟表）。呈现/定时器本身在 xiaozhi_app.cc。
#include <cstddef>
#include <cstdint>

namespace app::offline_prompt_gate {

// 离线回钟表定时器时长（固件常量，不走 OTA；AC-197）。
inline constexpr uint32_t kReturnTimeoutMs = 10000;

// 本地播报占用状态：与服务端 TTS 互斥，同一时刻 codec 输出仅一路（AC-199）。
enum class Owner {
    kNone,       // 无占用
    kLocalHint,  // 本地离线提示占用
    kServerTts,  // 服务端下行 TTS 占用
};

// 判定一次「播报结束」事件是否应装载回钟表定时器。
// 只有本地播报结束（且未被服务端 TTS 抢占）才装载；播报中 / TTS 占用中不装载。
inline bool ShouldArmOnPlaybackEnd(Owner owner) {
    return owner == Owner::kLocalHint;
}

// 回钟表定时器的装载参数（供 xiaozhi_app.cc 使用；时长恒定，与 voice_timeout 无关）。
struct ReturnArm {
    uint32_t timeout_ms;
};

inline ReturnArm ArmReturn() {
    return {kReturnTimeoutMs};
}

// 占用互斥：请求方能否取得 codec 输出占用。仅当前无占用或自己已持有时成功。
inline bool TryAcquire(Owner current, Owner requester) {
    return current == Owner::kNone || current == requester;
}

// 抢占判定：服务端 TTS 到达时是否可抢占本地提示（可，且须取消本地定时器）。
inline bool CanPreempt(Owner current, Owner requester) {
    return current == Owner::kLocalHint && requester == Owner::kServerTts;
}

// 失败降级：资源不可读 / 播放失败时仍需装载定时器（AC-196 降级支、AC-198 保证回钟表）。
inline bool ShouldArmOnFailure(bool play_failed) {
    return play_failed;
}

}  // namespace app::offline_prompt_gate
