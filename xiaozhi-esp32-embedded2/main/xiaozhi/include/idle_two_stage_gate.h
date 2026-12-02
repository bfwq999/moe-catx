#pragma once
// 20261123_idle-emote-return：会话静默表情回退——单定时器两档续订状态机（零依赖纯逻辑，host 可测）。
// 契约：spec.md F-7 AC-154~153、design.md §3.12、integration-test.md IP-22/IT-22。
// DEC-1（用户裁定「按单定时器改」）：单个一次性 esp_timer 走两档——表情档 10s（固件常量，DEC-2）
// → 续订退出档 voice_timeout−10s；到点按档分流：表情档只回倾听基线、不退出会话（AC-155），
// 退出档走既有 kXiaozhiIdleTimeout 语义（AC-20/21，零变更）。
// 边界：voice_timeout ≤ 表情档静默时长时跳过表情档直接退出档（AC-157 边界支，天然正确）。
#include <cstdint>

namespace app {

// 表情档静默时长（固件常量，不走 OTA 下发，DEC-2；升级条件：需远程调节时随 OTA 字段扩展另立需求）。
inline constexpr uint32_t kEmoteSilenceMs = 10000;

// 下一次到点的档位。
enum class IdleStage {
    kEmote,  // 表情档：静默满 kEmoteSilenceMs → 回倾听基线（AC-154），随后续订退出档
    kExit,   // 退出档：静默满 voice_timeout → 既有空闲超时退出（REQ-15/REQ-22 既有语义）
};

// 到点后应执行的动作（档位分流，呈现层动作不进状态机迁移链）。
enum class IdleFiredAction {
    kEmoteFallback,  // 推倾听基线表情并续订退出档（不投状态机事件、不退出会话）
    kExitSession,    // 既有空闲超时退出：StopChat + 投 kXiaozhiIdleTimeout（原语义不变）
};

// 一次活跃活动后定时器应装载的档位与启动时长。
struct IdleArm {
    IdleStage stage;
    uint32_t timeout_ms;
};

// 活跃活动复位（与既有 30s 空闲计时同基准：任一活跃活动同时重置回退状态）：
// 表情档未触发且 voice_timeout 足够 → 表情档 10s；
// 表情档已触发（回退已发生、未再活跃）→ 退出档剩余 voice_timeout−10s；
// voice_timeout ≤ kEmoteSilenceMs → 跳过表情档直接退出档（时长=原 voice_timeout，与既有行为一致零回归）。
inline IdleArm ArmAfterActivity(bool emote_fired, uint32_t voice_timeout_ms) {
    if (!emote_fired && voice_timeout_ms > kEmoteSilenceMs) {
        return {IdleStage::kEmote, kEmoteSilenceMs};
    }
    const uint32_t exit_ms = (voice_timeout_ms > kEmoteSilenceMs)
                                 ? (voice_timeout_ms - kEmoteSilenceMs)
                                 : voice_timeout_ms;
    return {IdleStage::kExit, exit_ms};
}

// 表情档到点（回退已推送）后的续订装载：进入退出档。
// 防御：仅在 voice_timeout > kEmoteSilenceMs 时表情档才可能触发，此处仍对异常入参兜底最小 1ms。
inline IdleArm ArmAfterEmoteFallback(uint32_t voice_timeout_ms) {
    const uint32_t remain = (voice_timeout_ms > kEmoteSilenceMs)
                                ? (voice_timeout_ms - kEmoteSilenceMs)
                                : 1;
    return {IdleStage::kExit, remain};
}

// 档位 → 到点动作分流。
inline IdleFiredAction FireOfStage(IdleStage stage) {
    return stage == IdleStage::kEmote ? IdleFiredAction::kEmoteFallback
                                      : IdleFiredAction::kExitSession;
}

}  // namespace app
