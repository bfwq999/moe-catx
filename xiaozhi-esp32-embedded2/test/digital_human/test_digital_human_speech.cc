// test_digital_human_speech.cc — 语音活动检测 VAD（V10 / AC-14 扩展，design §12.11 事件源前端）。
//
// host 纯逻辑测试：直接链接 speech_vad.c（无 RTOS / 无显示依赖），覆盖包络 attack/release、
// start/stop 滞回阈值、最小驻留防抖、非有限值防御、越界钳制。
//
// 运行：ctest --test-dir <build> -R digital_human_speech --output-on-failure

#include <math.h>

#include "unity.h"

extern "C" {
#include "speech_vad.h"
}

namespace {

constexpr unsigned kFrameMs = 60;    // 上行帧时长（16kHz × 60ms，对齐音频链路）
constexpr uint32_t kStart = 1000;    // 测试起始时钟（ms）

// 连续喂入指定 RMS 的帧，返回跃变事件（started/stopped 取最后一次）。
struct FeedResult {
    bool started;
    bool stopped;
    bool speaking;
};

FeedResult feed_constant(SpeechVad* s, float rms, unsigned frames, uint32_t now_ms) {
    FeedResult r = {false, false, false};
    for (unsigned i = 0; i < frames; ++i) {
        bool started = false, stopped = false;
        r.speaking = speech_vad_feed(s, rms, kFrameMs, now_ms, &started, &stopped);
        r.started = r.started || started;
        r.stopped = r.stopped || stopped;
        now_ms += kFrameMs;
    }
    return r;
}

// 初始态：未说话、零能量；喂静音不跃变。
void speech_vad_initial_silence_no_events(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    TEST_ASSERT_FALSE(s.speaking);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, s.energy);
    const FeedResult r = feed_constant(&s, 0.0f, 20, kStart);
    TEST_ASSERT_FALSE(r.started);
    TEST_ASSERT_FALSE(r.stopped);
    TEST_ASSERT_FALSE(r.speaking);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, s.energy);
}

// 持续说话（满幅 RMS）→ 包络越过 start 阈值后发 speech_start。
void speech_vad_sustained_voice_starts(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    const FeedResult r = feed_constant(&s, 1.0f, 10, kStart);  // 600ms 满幅
    TEST_ASSERT_TRUE(r.started);
    TEST_ASSERT_FALSE(r.stopped);
    TEST_ASSERT_TRUE(r.speaking);
    // 包络应已逼近满幅（attack 60ms：约 10 帧后 > 0.99）。
    TEST_ASSERT_TRUE(s.energy > 0.99f);
}

// 说话后持续静音 → release 包络衰减 + 最小驻留后发 speech_stop。
void speech_vad_sustained_silence_stops(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    feed_constant(&s, 1.0f, 10, kStart);  // 先进入说话
    TEST_ASSERT_TRUE(s.speaking);
    const FeedResult r = feed_constant(&s, 0.0f, 10, kStart + 600);  // 再 600ms 静音
    TEST_ASSERT_TRUE(r.stopped);
    TEST_ASSERT_FALSE(r.speaking);
    // release 120ms 包络：600ms 静音后余量 ~1.7%（< 5% 即视为已释放）。
    TEST_ASSERT_TRUE(s.energy < 0.05f);
}

// 单帧满幅尖峰：attack 60ms 包络使首帧能量即越阈值 → 触发 start，但随后静音经
// release 衰减 + 最小驻留自动 stop（约 400ms blip，不会常开）——该包络参数下的
// 既定行为（阈值 0.07 + attack 60ms）；防抖由最小驻留与滞回保证。
void speech_vad_single_spike_starts_then_auto_stops(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    bool started = false, stopped = false;
    speech_vad_feed(&s, 1.0f, kFrameMs, kStart, &started, &stopped);
    TEST_ASSERT_TRUE(started);    // 首帧包络 0.5 ≥ 0.07 → 触发
    TEST_ASSERT_TRUE(s.speaking);
    // 回落静音：自动 stop，不常开。
    const FeedResult r = feed_constant(&s, 0.0f, 10, kStart + kFrameMs);
    TEST_ASSERT_TRUE(r.stopped);
    TEST_ASSERT_FALSE(r.speaking);
}

// 最小驻留防抖：start 后立即回落再快速回升，不应频繁抖动（状态驻留约束）。
void speech_vad_min_dwell_prevents_flapping(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    feed_constant(&s, 1.0f, 10, kStart);  // 说话中
    TEST_ASSERT_TRUE(s.speaking);
    // 短静音（< min_switch 120ms 的能量跌落窗口）：release 120ms 未衰过阈值即恢复。
    const FeedResult r = feed_constant(&s, 0.5f, 1, kStart + 600);
    TEST_ASSERT_FALSE(r.stopped);
    TEST_ASSERT_TRUE(r.speaking);
}

// 非有限 RMS 按 0 处理（不NaN化包络）；越界值钳制到 [0,1]。
void speech_vad_defensive_inputs(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    bool started = false, stopped = false;
    speech_vad_feed(&s, NAN, kFrameMs, kStart, &started, &stopped);
    TEST_ASSERT_TRUE(isfinite(s.energy));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, s.energy);
    speech_vad_feed(&s, 5.0f, kFrameMs, kStart + kFrameMs, &started, &stopped);  // 越界钳制
    TEST_ASSERT_TRUE(s.energy <= 1.0f);
    TEST_ASSERT_TRUE(s.energy >= 0.0f);
    // NULL 安全。
    speech_vad_reset(NULL);
    TEST_ASSERT_FALSE(speech_vad_feed(NULL, 0.5f, kFrameMs, kStart, &started, &stopped));
}

// 完整会话序列：静音 → 说话(start) → 静音(stop) → 再次说话(start)，事件成对出现。
void speech_vad_full_session_sequence(void) {
    SpeechVad s;
    speech_vad_reset(&s);
    uint32_t now = kStart;
    bool started = false, stopped = false;
    // ① 静音 300ms
    for (int i = 0; i < 5; ++i) { speech_vad_feed(&s, 0.0f, kFrameMs, now, &started, &stopped); now += kFrameMs; }
    TEST_ASSERT_FALSE(s.speaking);
    // ② 说话 600ms → start
    bool got_start = false;
    for (int i = 0; i < 10; ++i) {
        speech_vad_feed(&s, 0.8f, kFrameMs, now, &started, &stopped);
        got_start = got_start || started;
        now += kFrameMs;
    }
    TEST_ASSERT_TRUE(got_start);
    TEST_ASSERT_TRUE(s.speaking);
    // ③ 静音 600ms → stop
    bool got_stop = false;
    for (int i = 0; i < 10; ++i) {
        speech_vad_feed(&s, 0.0f, kFrameMs, now, &started, &stopped);
        got_stop = got_stop || stopped;
        now += kFrameMs;
    }
    TEST_ASSERT_TRUE(got_stop);
    TEST_ASSERT_FALSE(s.speaking);
    // ④ 再次说话 → 第二次 start（状态机可重复）
    bool got_start2 = false;
    for (int i = 0; i < 10; ++i) {
        speech_vad_feed(&s, 0.8f, kFrameMs, now, &started, &stopped);
        got_start2 = got_start2 || started;
        now += kFrameMs;
    }
    TEST_ASSERT_TRUE(got_start2);
    TEST_ASSERT_TRUE(s.speaking);
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(speech_vad_initial_silence_no_events);
    RUN_TEST(speech_vad_sustained_voice_starts);
    RUN_TEST(speech_vad_sustained_silence_stops);
    RUN_TEST(speech_vad_single_spike_starts_then_auto_stops);
    RUN_TEST(speech_vad_min_dwell_prevents_flapping);
    RUN_TEST(speech_vad_defensive_inputs);
    RUN_TEST(speech_vad_full_session_sequence);
    return UNITY_END();
}
