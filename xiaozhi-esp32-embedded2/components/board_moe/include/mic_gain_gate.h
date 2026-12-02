#ifndef BOARD_MOE_MIC_GAIN_GATE_H_
#define BOARD_MOE_MIC_GAIN_GATE_H_

// 板级采集增益「静默恢复」守卫（20261124_self-echo-loop · AC-26 / DEC-B2）。
//
// 背景（真机复盘 2026-11-24）：旧恢复判据「静默超 kMicDuckHoldUs(500ms)」在两句 TTS
// 之间的 1.2s 停顿即恢复 37.5dB 顶格（21:11:59.961「静默恢复」日志），下一句回声以顶格
// 增益打进 mic（饱和 32768）→ AEC 输入过载 → 消光/残留（打断后上行静音缺陷②主案的
// 物理层诱因）；播完 1.1s 恢复同样把回声尾放大 4.7 倍上行（服务端误识别 → 同句重播）。
//
// header-only 纯逻辑、零 ESP / FreeRTOS 依赖 → 可由 host 单测直接编译，
// 生产代码与测试共用同一份判定（与 barge_in_gate.h / tts_stop_gate.h 同纪律）。
//
// 判据（AC-26）：恢复须同时满足——
//   1. 静默命中：距最近播放写入 ≥ duck_hold_us（既有 500ms 降档保持判据）；
//   2. 恢复窗：距最近播放写入 ≥ recover_hold_us（2000ms，DEC-B2 已裁定）。
// 判据取「最近播放写入时刻（last_write_us）」而非 StopOutput 时刻：句间停顿（tts stop
// 未发生）与 tts stop 后（Write 永停）统一由 last_write 覆盖——句间 <2s 不恢复、
// tts stop 后 ≥2s 必恢复；从未播放（last_write_us=0）视为早已恢复窗口外，放行保唤醒灵敏度。

#include <cstdint>

namespace board_moe {

// 恢复窗常量（us）：DEC-B2 已裁定 2000ms（与 AEC 收敛静默窗 1500ms 同量级）。
inline constexpr int64_t kMicDuckRecoverHoldUs = 2000000;

inline bool ShouldRecoverMicGain(int64_t now_us, int64_t last_write_us,
                                 int64_t duck_hold_us, int64_t recover_hold_us) {
    const int64_t since_write = now_us - last_write_us;
    if (since_write < duck_hold_us) {
        return false;  // 静默未命中：播报中（或刚停），维持降档
    }
    if (last_write_us <= 0) {
        return true;   // 从未播放过：开机静默，恢复顶档保唤醒灵敏度（既有语义）
    }
    return since_write >= recover_hold_us;  // 恢复窗：距最近播放写入 ≥ 2000ms 才恢复
}

}  // namespace board_moe

#endif  // BOARD_MOE_MIC_GAIN_GATE_H_
