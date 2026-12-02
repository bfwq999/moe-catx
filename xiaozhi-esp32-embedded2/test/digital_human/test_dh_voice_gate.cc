// test_dh_voice_gate.cc — 下行 talk 边沿门控 UT（specs/digital-human AC-104 /
// 20261112_dh-lipsync-active）。
//
// host 纯逻辑测试：直接驱动门控状态机（零 ESP 依赖）。回归锁针对用户实测缺陷——
// 真实 TTS 实时节流下发（60ms/块）下播放队列每块后短暂排空，旧实现一空即发 talk:stop，
// 使 voice 行为每块被停用/重激活、rig 跳过开合映射 → 嘴完全不动。
//
// 覆盖：
//   · 每块后瞬空（10ms）不产生 STOP、下一块不产生重复 START（旧实现每块一对翻转）；
//   · 任意播放块到达清零队列空累计；
//   · 连续静音块去抖（4 块）才 STOP；
//   · 真播报结束（队列持续空 ≥ 240ms）可靠闭嘴且不重复 STOP；
//   · 会话强制收尾不悬挂、幂等。
//
// 运行：ctest --test-dir <build> -R dh_voice_gate --output-on-failure

#include "unity.h"

#include "dh_voice_gate.h"

namespace {

constexpr int kPeakThreshold = 400;   // 与固件 kPlaybackVoicePeak 同口径
constexpr int kStopBlocks = 4;        // 与固件 kDownlinkSilenceStopBlocks 同口径
constexpr int kBlockMs = 60;          // 生产播放块长
constexpr int kEmptyPollMs = 10;      // QEMU 配置下 DelayTicks(5) 实为 10ms/tick
constexpr int kStopMs = kStopBlocks * kBlockMs;  // 240ms
constexpr int kLoudPeak = 1000;
constexpr int kSilentPeak = 0;

// AC-104 回归锁：模拟真实 TTS 播报——20 个有声块，每块后队列瞬空 10ms。
// 旧实现（队列一空立即 stop）会在每块产生一对 stop/start；本用例下必须只有首个块产生
// START、全程零 STOP。
void gate_per_block_transient_empty_no_flip() {
    DhVoiceGate g;
    dh_voice_gate_init(&g);
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_START,
                      dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    for (int i = 1; i < 20; ++i) {
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE,
                          dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE,
                          dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    }
    TEST_ASSERT_TRUE(g.voiced);
}

// 队列空累计须被任意播放块清零：先累计 200ms（未到阈值），来一块有声，再累计 200ms
// 仍不得 STOP（若未清零会误停）。
void gate_block_arrival_resets_empty_accumulation() {
    DhVoiceGate g;
    dh_voice_gate_init(&g);
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_START,
                      dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    for (int i = 0; i < 20; ++i)
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE,
                      dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    for (int i = 0; i < 20; ++i)
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_TRUE(g.voiced);
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_STOP, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
}

// 连续静音块去抖：词间 3 块静音不打断口型，第 4 块才停。
void gate_silence_block_debounce() {
    DhVoiceGate g;
    dh_voice_gate_init(&g);
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_START,
                      dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    for (int i = 0; i < kStopBlocks - 1; ++i)
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE,
                          dh_voice_gate_feed_block(&g, kSilentPeak, kPeakThreshold, kStopBlocks));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_STOP,
                      dh_voice_gate_feed_block(&g, kSilentPeak, kPeakThreshold, kStopBlocks));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE,
                      dh_voice_gate_feed_block(&g, kSilentPeak, kPeakThreshold, kStopBlocks));
}

// 真播报结束：队列持续空累计到 240ms 后可靠闭嘴，且不再重复 STOP。
void gate_real_end_stops_once() {
    DhVoiceGate g;
    dh_voice_gate_init(&g);
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_START,
                      dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    for (int i = 0; i < kStopMs / kEmptyPollMs - 1; ++i)
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_STOP, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    for (int i = 0; i < 10; ++i)
        TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_feed_empty(&g, kEmptyPollMs, kStopMs));
    TEST_ASSERT_FALSE(g.voiced);
}

// 会话强制收尾： voiced 时收尾发一次 STOP，之后幂等不重复。
void gate_force_stop_is_idempotent() {
    DhVoiceGate g;
    dh_voice_gate_init(&g);
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_force_stop(&g));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_START,
                      dh_voice_gate_feed_block(&g, kLoudPeak, kPeakThreshold, kStopBlocks));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_STOP, dh_voice_gate_force_stop(&g));
    TEST_ASSERT_EQUAL(DH_VOICE_GATE_NONE, dh_voice_gate_force_stop(&g));
    TEST_ASSERT_FALSE(g.voiced);
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(gate_per_block_transient_empty_no_flip);
    RUN_TEST(gate_block_arrival_resets_empty_accumulation);
    RUN_TEST(gate_silence_block_debounce);
    RUN_TEST(gate_real_end_stops_once);
    RUN_TEST(gate_force_stop_is_idempotent);
    return UNITY_END();
}
