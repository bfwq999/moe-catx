// test_rig_speech.cc — 语音驱动口型：voice（audio 型）连续 RMS 开合映射（AC-55）。
//
// 纯 host 测试：直接喂 RMS 与时间，断言嘴型参数（MouthShape）取值与**时间对齐**。
// 喂入值为归一化域能量——生产路径中由 MouthDriver 自适应归一化产出（norm=rms/max(env_max,ε)），
// theme voice 区间为 [0,1] 固定区间（20261111_dh-lipsync-agc）。
//  ① continuous：不同能量段得到连续开合度（静音→闭、满能量→全开、中段→半开）；
//  ② command：talk:start/talk:stop 改指 voice 行为，启动/停止控制 active 窗口；
//  ③ alignment：**时间对齐**——嘴只在有声区段张开、静音区段闭合，且张开的起止落在
//     有声窗口附近（允许 attack/release 包络松弛），证明嘴型随真实波形起伏而非固定序列。

#define UNITY_INCLUDE_DOUBLE  // 参数边界断言需要双精度

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rig/rig_pack.h"
#include "rig/rig_rule.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

static uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = (uint8_t*)malloc((size_t)n);
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return nullptr; }
    fclose(f);
    *out_size = (size_t)n;
    return buf;
}

static RigTheme* load(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, size, &t, err, sizeof(err)) != RIG_OK) return nullptr;
    free(buf);
    return t;
}

void setUp(void) {}
void tearDown(void) {}

// 把 voice 行为推进 n 步：每步先喂 rms 再 update。
static double pump(RigRule* r, double rms, int n, double dt_ms, int mouth) {
    double last = 0;
    for (int i = 0; i < n; ++i) {
        rig_rule_feed_audio(r, rms, dt_ms);
        const double* v = rig_rule_update(r, dt_ms);
        last = v[mouth];
    }
    (void)r;
    return last;
}

// AC-55.1：连续开合映射——能量分段得到连续 MouthShape，而非固定序列。
static void test_voice_continuous(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    TEST_ASSERT_TRUE(mouth >= 0);
    TEST_ASSERT_TRUE(rig_rule_start_behavior(r, "voice"));

    // 静音 → 闭嘴（0）
    TEST_ASSERT_EQUAL_DOUBLE(0.0, pump(r, 0.0, 10, 16, mouth));
    // 满能量（>= rms_max=1，归一化域满幅）→ 全开（max=16，包络渐近用容差）
    TEST_ASSERT_DOUBLE_WITHIN(0.2, 16.0, pump(r, 1.0, 30, 16, mouth));
    // 中段能量（归一化区间 [0,1] 中点的理论开合度 ≈ 8）
    const double mid = pump(r, 0.5, 30, 16, mouth);
    printf("  中段 rms=0.5 → MouthShape=%.2f（理论 8.0）\n", mid);
    TEST_ASSERT_DOUBLE_WITHIN(1.5, 8.0, mid);
    // 回到静音 → 闭嘴（release 包络收敛；归一化 [0,1] 区间无 rms_min 死区钳位，渐近趋 0，
    // MouthShape < 1（<6% 开合）即视觉闭嘴；talk:stop 去激活回中性精确 0 由 downlink/speak 用例锁）
    const double tail = pump(r, 0.0, 40, 16, mouth);
    TEST_ASSERT_TRUE_MESSAGE(tail < 1.0, "回到静音 → release 包络应收敛至视觉闭嘴");

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-55.2：talk:start/talk:stop 命令改指 voice 行为，控制 active 窗口。
static void test_talk_command_starts_voice(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    TEST_ASSERT_TRUE(mouth >= 0);

    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:start"));
    TEST_ASSERT_TRUE(rig_rule_is_active(r, "voice"));

    const double open = pump(r, 0.5, 30, 16, mouth);
    TEST_ASSERT_TRUE(open > 4.0);  // 有声 → 嘴开

    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:stop"));
    TEST_ASSERT_FALSE(rig_rule_is_active(r, "voice"));
    const double closed = pump(r, 0.0, 40, 16, mouth);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, closed);  // 停止后回归闭嘴

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-55.3（新增）：时间对齐——嘴型随波形在时间上对齐，而非固定序列循环。
static void test_voice_alignment(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    TEST_ASSERT_TRUE(mouth >= 0);
    TEST_ASSERT_TRUE(rig_rule_start_behavior(r, "voice"));

    int first_open = -1, last_open = -1;
    const int N = 60;
    const int loud_start = 10, loud_end = 30;  // 有声区段 [10,30)
    for (int i = 0; i < N; ++i) {
        const double rms = (i >= loud_start && i < loud_end) ? 0.5 : 0.0;
        rig_rule_feed_audio(r, rms, 16);
        const double v = rig_rule_update(r, 16)[mouth];
        if (v > 4.0) {
            if (first_open < 0) first_open = i;
            last_open = i;
        }
    }
    printf("  张开起=%d 止=%d（有声窗口 [%d,%d)）\n", first_open, last_open, loud_start, loud_end);
    // 嘴必须在有声区段内开始张开（允许 attack 包络数帧松弛，但不应提前到静音区或拖到末尾）
    TEST_ASSERT_TRUE(first_open >= loud_start && first_open <= loud_end + 6);
    // 嘴必须在静音恢复后闭合（release 包络松弛，但不应一直张着）
    TEST_ASSERT_TRUE(last_open < N - 2);
    // 末尾（持续静音）必须回到闭嘴（release 收敛，同上：归一化区间下渐近趋 0、<6% 开合）
    TEST_ASSERT_TRUE_MESSAGE(rig_rule_update(r, 16)[mouth] < 1.0, "持续静音后 release 包络应收敛至视觉闭嘴");

    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_voice_continuous);
    RUN_TEST(test_talk_command_starts_voice);
    RUN_TEST(test_voice_alignment);
    return UNITY_END();
}
