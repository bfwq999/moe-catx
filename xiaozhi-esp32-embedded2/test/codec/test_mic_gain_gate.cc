/* test_mic_gain_gate.cc — 20261124_self-echo-loop 板级静默增益恢复窗守卫（AC-26 / DEC-B2）
 * host 单测。
 *
 * 背景（真机复盘 2026-11-24）：旧恢复判据「静默超 kMicDuckHoldUs(500ms)」在两句 TTS 之间
 * 的 1.2s 停顿即恢复 37.5dB 顶格（21:11:59.961「静默恢复」日志），下一句回声以顶格增益打进
 * mic（饱和 32768）→ AEC 输入过载 → 消光/残留（打断后上行静音缺陷②主案的物理层诱因）。
 *
 * 覆盖对象：components/board_moe/include/mic_gain_gate.h 的
 *   board_moe::ShouldRecoverMicGain(now_us, last_write_us, duck_hold_us, recover_hold_us)
 * —— 恢复须同时满足「静默命中（距最近播放写入 ≥ duck_hold）AND 距最近播放写入 ≥
 * recover_hold（2000ms，DEC-B2）」；句间停顿与 tts stop 后统一由 last_write 覆盖。
 *
 * host 纯逻辑测试（PC gcc/cmake + Unity + CTest），不依赖 ESP-IDF / 硬件。
 */
#include <cassert>
#include <cstdint>

#include "mic_gain_gate.h"

namespace {

using board_moe::ShouldRecoverMicGain;

constexpr int64_t kDuckHold = 500000;      // 既有降档保持 500ms（moe_devices.h kMicDuckHoldUs）
constexpr int64_t kRecoverHold = 2000000;  // 恢复窗 2000ms（DEC-B2）

void test_silence_within_duck_hold_keeps_duck(void) {
    // 播放写入后 300ms（< duck_hold 500ms）：静默未命中，维持降档。
    assert(ShouldRecoverMicGain(/*now_us=*/1000000, /*last_write_us=*/700000,
                                kDuckHold, kRecoverHold) == false);
}

void test_silence_over_duck_hold_but_within_recover_window(void) {
    // 静默命中（>500ms）但距最近写入 <2000ms：不恢复（治句间停顿 1.2s 与播完 1.1s 场景）。
    assert(ShouldRecoverMicGain(1300000, 700000, kDuckHold, kRecoverHold) == false);   // 600ms 静默命中、距写入 600ms < 2s
    assert(ShouldRecoverMicGain(2100000, 700000, kDuckHold, kRecoverHold) == false);   // 1.4s：句间停顿实证场景，不恢复
}

void test_silence_over_recover_window_recovers(void) {
    // 距最近写入 ≥2s：恢复顶档（tts stop 后 Write 永停，播完 2s 必恢复）。
    assert(ShouldRecoverMicGain(2800000, 700000, kDuckHold, kRecoverHold) == true);    // 2.1s
    assert(ShouldRecoverMicGain(5000000, 700000, kDuckHold, kRecoverHold) == true);
}

void test_threshold_boundary(void) {
    // 恢复窗边界（≥ 语义）：恰 2000ms ⇒ 恢复。
    assert(ShouldRecoverMicGain(2700000, 700000, kDuckHold, kRecoverHold) == true);
    // 静默窗边界：恰 500ms ⇒ 静默命中（但仍在恢复窗内，不恢复）。
    assert(ShouldRecoverMicGain(1200000, 700000, kDuckHold, kRecoverHold) == false);
}

void test_never_played_recovers_immediately(void) {
    // 从未播放过（last_write_us=0，开机静默）：恢复顶档保唤醒灵敏度（既有语义）。
    assert(ShouldRecoverMicGain(1000000, 0, kDuckHold, kRecoverHold) == true);
}

}  // namespace

// Unity 框架桩（纯 assert + main，不依赖 Unity 运行时；unity.c 以 C 链接引用，
// 须以 extern "C" 提供，否则 C++ 名字改编与 unity.c 的引用符号不匹配 → 链接失败）。
extern "C" {
void setUp(void) {}
void tearDown(void) {}
}

int main() {
    test_silence_within_duck_hold_keeps_duck();
    test_silence_over_duck_hold_but_within_recover_window();
    test_silence_over_recover_window_recovers();
    test_threshold_boundary();
    test_never_played_recovers_immediately();
    return 0;
}
