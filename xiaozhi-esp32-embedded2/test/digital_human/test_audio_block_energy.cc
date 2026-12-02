// test_audio_block_energy.cc — V21 下行音频块能量计算（纯逻辑，零 ESP 依赖）。
//
// 生产接线里「xiaozhi_app.cc AudioOutputTask 算 RMS/dt → downlink_audio_listener_」
// 这一层此前没有任何单测，而它是把音频能量送进嘴形驱动的唯一来源。本测试把计算逻辑
// 抽成 audio_energy.h（header-only 纯函数，与生产的同一份）后直接断言，closure 该盲区。

#include "unity.h"
#include "audio_energy.h"   // 与生产 xiaozhi_app.cc 同源：audio_block_rms / audio_block_dt_ms

#include <cmath>
#include <cstddef>

static void test_rms_silence_is_zero(void) {
    int16_t pcm[64] = {0};
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, audio_block_rms(pcm, 64));
}

static void test_rms_full_scale_is_one(void) {
    int16_t pcm[64];
    for (size_t i = 0; i < 64; ++i) pcm[i] = 32767;  // 16bit 有符号满幅上限（非 32768）
    // 满幅方波 RMS = 32767/32768 ≈ 0.999969
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 32767.0f / 32768.0f, audio_block_rms(pcm, 64));
}

static void test_rms_half_scale_square(void) {
    int16_t pcm[64];
    for (size_t i = 0; i < 64; ++i) pcm[i] = 16384;  // 半幅方波 → RMS = 0.5
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, audio_block_rms(pcm, 64));
}

static void test_rms_full_sine_is_peak_over_sqrt2(void) {
    // 满幅正弦：RMS = peak / sqrt(2) / 32768 ≈ 0.7071
    const int N = 256;
    int16_t pcm[N];
    const double k2pi = 6.283185307179586;
    for (int i = 0; i < N; ++i) {
        pcm[i] = static_cast<int16_t>(32767.0 * std::sin(k2pi * i / N));
    }
    const float r = audio_block_rms(pcm, N);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.7071f, r);
}

static void test_dt_ms(void) {
    TEST_ASSERT_EQUAL_UINT32(10, audio_block_dt_ms(160, 16000));   // 160 样点 @16k = 10ms
    TEST_ASSERT_EQUAL_UINT32(20, audio_block_dt_ms(320, 16000));   // 320 样点 = 20ms
    TEST_ASSERT_EQUAL_UINT32(0,  audio_block_dt_ms(0, 16000));     // 空块保护
    TEST_ASSERT_EQUAL_UINT32(0,  audio_block_dt_ms(160, 0));       // 零采样率保护
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_rms_silence_is_zero);
    RUN_TEST(test_rms_full_scale_is_one);
    RUN_TEST(test_rms_half_scale_square);
    RUN_TEST(test_rms_full_sine_is_peak_over_sqrt2);
    RUN_TEST(test_dt_ms);
    return UNITY_END();
}
