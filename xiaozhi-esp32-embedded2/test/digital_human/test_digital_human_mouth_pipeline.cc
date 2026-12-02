// test_digital_human_mouth_pipeline.cc — 下行嘴形驱动端到端集成（真实 MouthDriver + 真实 rig）。
//
// 背景（20261026 真机 bug「嘴巴不跟着声音动」）：单元测试此前只覆盖 rig 层——
//   · test_rig_speech.cc 手动 rig_rule_start_behavior("voice") + 手动 rig_rule_feed_audio；
//   · test_digital_human_downlink.cc 在 run_downlink 里自己复刻接线、自己发 talk:start + 喂 RMS。
// 两者都绕过了生产侧 digital_human.cc 的真实接线，于是「生产代码漏接下行 RMS 数据流」这一 bug
// 长期未被任何单测捕获：重构后 AudioOutputTask 只剩 talk:start/stop 二值，voice（audio 型）行为
// 从不被 feed_audio，audio_rms 恒为 0，MouthShape 恒闭嘴。
//
// 本测试把「下行音频 → 嘴形」的接线逻辑抽到 dh_mouth_driver（与生产 digital_human.cc 委托的同一
// 份真实代码）后，直接 link 它做端到端断言，closure 该盲区：
//   ① 连续 RMS 喂入 → MouthShape 随能量起伏（不再恒闭）；
//   ② 上升沿 talk:start 仅一次 + 持续 feed → 嘴持续开合（不钉死在固定值）；
//   ③ 句间停顿 stop → 回归中性（闭嘴）；
//   ④ 输出延迟补偿：刚喂入的能量不会立即被 rig 采用，约 latency 后才进（消除恒定提前量）；
//   ⑤ 自适应能量归一化（AC-101，20261111_dh-lipsync-agc）：恒定低 RMS 归一化后饱满开合、
//     跨响度终值一致、高→低切换平滑不闪闭（真实 TTS RMS 0.02~0.15 在旧绝对区间下长期≈0）；
//   ⑥ 生产块长延迟补偿 ≠ 0（AC-102，20261112_dh-lipsync-sync）：60ms 块 / 60ms latency 下
//     取帧仍回退（旧 off-by-one 实现补偿恒为 0，嘴超前一个输出通路延迟）。

#include "unity.h"   // UNITY_INCLUDE_DOUBLE 由 CMake（DH_TEST_NEEDS_RIG）注入

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rig/rig_pack.h"
#include "rig/rig_rule.h"
#include "rig/rig_types.h"
#include "dh_mouth_driver.h"   // 与 digital_human.cc 委托的同一份真实驱动逻辑

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

namespace {

RigTheme* load(const char* path) {
    size_t size = 0;
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) { free(buf); fclose(f); return nullptr; }
    fclose(f);
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, static_cast<size_t>(n), &t, err, sizeof(err)) != RIG_OK) {
        printf("  主题加载失败：%s\n", err);
        free(buf);
        return nullptr;
    }
    free(buf);
    return t;
}

const double kLoudRms = 0.4;     // 有声段能量（经 MouthDriver 自适应归一化后映射开合度，归一化域）
const double kRmsMin = 0.04;     // 下行说话检测阈值（talk 二值激活判据，与主题 voice 区间解耦）
const int kFramesPerBlock = 4;   // 每块 PCM 在渲染帧内分摊的 update 次数（与 downlink 测试一致）

// 跑一段「有声 → 静音 → 有声」序列，speaking 仅在上升沿置 true（与 AudioOutputTask 真实逻辑一致）。
// 返回 MouthShape 的 [min, max]。
void run_pipeline(RigTheme* t, RigRule* r, MouthDriver* md, double* out_min, double* out_max) {
    double seq[] = {kLoudRms, kLoudRms, kLoudRms, kLoudRms, 0.0, 0.0, 0.0,
                   0.3, 0.3, 0.3, 0.0, 0.0};
    const int n = static_cast<int>(sizeof(seq) / sizeof(seq[0]));
    const int mouth = rig_theme_find_param(t, "MouthShape");
    bool speaking = false;
    double mn = 1e9, mx = -1e9;
    for (int b = 0; b < n; ++b) {
        const double rms = seq[b];
        const bool sp = rms >= kRmsMin;
        if (sp && !speaking) mouth_driver_set_speaking(md, true);       // 上升沿：talk:start
        else if (!sp && speaking) mouth_driver_set_speaking(md, false);  // 下降沿：talk:stop
        speaking = sp;
        for (int f = 0; f < kFramesPerBlock; ++f) {
            mouth_driver_feed_audio(md, rms, 16.0);
            const double* v = rig_rule_update(r, 16.0);
            const double mv = v[mouth];
            if (mv < mn) mn = mv;
            if (mv > mx) mx = mv;
        }
    }
    if (out_min) *out_min = mn;
    if (out_max) *out_max = mx;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// ④ 延迟补偿：刚喂入的能量不立即被采用，约 latency 后才进 rig。
static void test_pipeline_delay_compensation(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    MouthDriver* md = mouth_driver_new(r, /*latency_ms=*/60);
    TEST_ASSERT_NOT_NULL(md);
    mouth_driver_set_speaking(md, true);  // 激活 voice 行为

    // 建立延迟线基线全 0（dt=20ms × 8 块）。
    for (int i = 0; i < 8; ++i) mouth_driver_feed_audio(md, 0.0, 20.0);

    // 第 9 块喂入大声 0.5（首发块 env_max 即抬到 0.5 → 归一化 norm=1.0，AC-101）：选中帧须为
    // 「年龄 ≥ latency(60ms)」的那一帧（dt=20 → 回退 3 帧），loud 块年龄 0，故转发给 rig 的
    // 仍是静音帧 → peek 为 0（能量被推迟，未立即采用）。
    mouth_driver_feed_audio(md, 0.5, 20.0);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 0.0, mouth_driver_peek_delayed_rms(md));

    // 再喂 3 块静音：loud 块年龄达 60ms（≥ latency），延迟补偿生效 → peek 变成该块的
    // 归一化转发值 1.0（0.5 / env_max(0.5) = 1.0）。（20261112_dh-lipsync-sync：旧取帧
    // 循环 off-by-one 少回退一帧、2 块静音即误选中 loud——断言随取帧语义修正补喂一块。）
    mouth_driver_feed_audio(md, 0.0, 20.0);
    mouth_driver_feed_audio(md, 0.0, 20.0);
    mouth_driver_feed_audio(md, 0.0, 20.0);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1.0, mouth_driver_peek_delayed_rms(md));

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// ④b（AC-102，绑 20261112_dh-lipsync-sync）生产块长下延迟补偿 ≠ 0：生产播放块 60ms、latency
// 60ms，旧取帧循环「把最新帧自己的时长先累加 → 块长 ≥ latency 即命中」→ 永远选中最新帧、补偿
// 恒为 0（嘴超前整整一个输出通路延迟）。修正后选中帧年龄 ≥ latency → 60ms 块下恰好推迟一个块：
// 新块能量不得立即采用，下一块到达（60ms 后）时才进 voice 行为。
static void test_pipeline_delay_compensation_production_block(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    MouthDriver* md = mouth_driver_new(r, /*latency_ms=*/60);
    TEST_ASSERT_NOT_NULL(md);
    mouth_driver_set_speaking(md, true);  // 激活 voice 行为

    // 基线全 0（dt=60ms × 4 块，生产块长）。
    for (int i = 0; i < 4; ++i) mouth_driver_feed_audio(md, 0.0, 60.0);

    // 喂入大声块（env_max 即抬到 0.5 → 归一化 norm=1.0）：块长 60 ≥ latency 60，旧实现立即
    // 选中该最新帧（补偿为 0、嘴超前）；修正后须选中上一帧（年龄 60ms）→ peek 仍为 0。
    mouth_driver_feed_audio(md, 0.5, 60.0);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 0.0, mouth_driver_peek_delayed_rms(md));

    // 下一块（60ms 后）到达时，loud 块年龄恰 60ms ≥ latency → 被采用（嘴此刻才随 loud 开）。
    mouth_driver_feed_audio(md, 0.0, 60.0);
    TEST_ASSERT_DOUBLE_WITHIN(1e-6, 1.0, mouth_driver_peek_delayed_rms(md));

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// ① + ②：连续 RMS 喂入 → 嘴随声开合；有声段张大、静音段闭合。
static void test_pipeline_mouth_tracks_audio(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    MouthDriver* md = mouth_driver_new(r, /*latency_ms=*/60);
    TEST_ASSERT_NOT_NULL(md);

    double mn = 0, mx = 0;
    run_pipeline(t, r, md, &mn, &mx);
    printf("  嘴型范围 [min=%.2f, max=%.2f]\n", mn, mx);
    // 大声段（连续 feed 0.4 RMS）→ 嘴明显张大。
    TEST_ASSERT_TRUE_MESSAGE(mx >= 8.0, "大声段应把嘴张大（连续 RMS 模型下 MouthShape 跟随能量）");
    // 静音段（RMS=0）→ 闭嘴归中性。
    TEST_ASSERT_EQUAL_DOUBLE(0.0, mn);

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// ③ 句间停顿：上升沿 start → 播报（有声）→ 下降沿 stop 后，嘴归中性（闭嘴）。
static void test_pipeline_stop_returns_to_neutral(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    MouthDriver* md = mouth_driver_new(r, /*latency_ms=*/60);
    TEST_ASSERT_NOT_NULL(md);

    mouth_driver_set_speaking(md, true);                 // 上升沿（一次性 talk:start）
    double open = 0.0;
    for (int i = 0; i < 10; ++i) {                       // 持续播报（有声）
        mouth_driver_feed_audio(md, kLoudRms, 16.0);
        for (int f = 0; f < kFramesPerBlock; ++f) {
            const double* v = rig_rule_update(r, 16.0);
            open = v[mouth];
        }
    }
    printf("  张嘴峰值 open=%.2f\n", open);
    TEST_ASSERT_TRUE(open > 4.0);                         // 有声 → 嘴开
    mouth_driver_set_speaking(md, false);                 // 下降沿（句间停顿 talk:stop）
    for (int i = 0; i < 16; ++i) {                       // 释放包络 + 回归（约 256ms）
        mouth_driver_feed_audio(md, 0.0, 16.0);
        rig_rule_update(r, 16.0);
    }
    TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(0.0, rig_rule_update(r, 16.0)[mouth],
                                     "句间停顿后应闭嘴归中性");

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// 边界：激活 voice 行为但只喂静音能量 → 嘴必须闭合（0），而非被激活信号钉死在张开值。
// 这正是真机 bug 的反例：bug 是「从不激活导致恒闭」，本用例验证「正确激活但无能量也闭」。
static void test_pipeline_active_but_silent_is_closed(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    const int mouth = rig_theme_find_param(t, "MouthShape");
    MouthDriver* md = mouth_driver_new(r, 60);
    TEST_ASSERT_NOT_NULL(md);

    mouth_driver_set_speaking(md, true);          // 上升沿 talk:start 已发出
    for (int i = 0; i < 12; ++i) {                // 但持续只有静音能量
        mouth_driver_feed_audio(md, 0.0, 16.0);
        rig_rule_update(r, 16.0);
    }
    TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(0.0, rig_rule_update(r, 16.0)[mouth],
                                     "激活但无能量输入时嘴应闭合（闭嘴），而非钉死在张开值");

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// 边界：多轮 start/stop（两段播报）应可重复开合，而非「一次性」激活后失灵。
static void test_pipeline_reactivate_opens_again(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    const int mouth = rig_theme_find_param(t, "MouthShape");
    MouthDriver* md = mouth_driver_new(r, 60);
    TEST_ASSERT_NOT_NULL(md);

    auto open_after_phrase = [&](int blocks) -> double {
        double open = 0.0;
        for (int i = 0; i < blocks; ++i) {
            mouth_driver_feed_audio(md, kLoudRms, 16.0);
            for (int f = 0; f < kFramesPerBlock; ++f) {
                const double* v = rig_rule_update(r, 16.0);
                open = v[mouth];
            }
        }
        return open;
    };

    mouth_driver_set_speaking(md, true);
    TEST_ASSERT_TRUE(open_after_phrase(10) > 4.0);   // 第一段播报：嘴开
    mouth_driver_set_speaking(md, false);            // 句间停顿
    for (int i = 0; i < 16; ++i) { mouth_driver_feed_audio(md, 0.0, 16.0); rig_rule_update(r, 16.0); }
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_update(r, 16.0)[mouth]);
    mouth_driver_set_speaking(md, true);             // 第二段播报：再次激活
    TEST_ASSERT_TRUE(open_after_phrase(10) > 4.0);   // 重新开嘴

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// ────────────────────────── AC-101 下行口型自适应能量归一化 ──────────────────────────
//
// 20261111_dh-lipsync-agc：真实下行 TTS RMS 普遍 0.02~0.15，落在旧绝对区间 [0.04,0.5] 极低端，
// 开合度长期≈0 → 用户报「偶尔开口」。MouthDriver 归一化（norm = rms/max(env_max,ε)）后，恒定
// 低 RMS 也应饱满开合。三用例分别锁 AC-101 判据 ①②③；无归一化的旧实现下 ①②③ 必红。

// 经 MouthDriver 连喂 n 块恒定 RMS（每块 16ms、块内 4 次 update，与 run_pipeline 一致），
// 返回末次 MouthShape。
static double feed_constant(RigRule* r, MouthDriver* md, int mouth, double rms, int blocks) {
    double v = 0.0;
    for (int i = 0; i < blocks; ++i) {
        mouth_driver_feed_audio(md, rms, 16.0);
        for (int f = 0; f < kFramesPerBlock; ++f) {
            v = rig_rule_update(r, 16.0)[mouth];
        }
    }
    return v;
}

// AC-101.1：恒定低 RMS（0.03，旧绝对区间下开合度=0）经归一化后开合度接近满幅。
static void test_pipeline_low_rms_normalized_full_open(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    const int mouth = rig_theme_find_param(t, "MouthShape");
    MouthDriver* md = mouth_driver_new(r, 60);
    TEST_ASSERT_NOT_NULL(md);
    mouth_driver_set_speaking(md, true);

    const double open = feed_constant(r, md, mouth, 0.03, 40);
    printf("  恒定低 RMS 0.03 → MouthShape=%.2f（旧绝对区间模型≈0）\n", open);
    TEST_ASSERT_TRUE_MESSAGE(open > 12.0, "低 RMS 经自适应归一化后应饱满开合（不被绝对阈值掐闭）");

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-101.2：跨响度一致——恒定高 RMS（0.2）与恒定低 RMS（0.03）各自终值开合度都饱满且接近
//（低/高比值 ≥ 0.7），低 RMS 不再被掐成闭嘴（旧模型：0.2→≈5.5、0.03→0，比值≈0）。
static void test_pipeline_loudness_parity(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    const int mouth = rig_theme_find_param(t, "MouthShape");

    // 高响度段：独立 RigRule（行为状态归零）+ 独立 MouthDriver（env_max 归零）。
    RigRule* r1 = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r1);
    MouthDriver* md1 = mouth_driver_new(r1, 60);
    TEST_ASSERT_NOT_NULL(md1);
    mouth_driver_set_speaking(md1, true);
    const double hi = feed_constant(r1, md1, mouth, 0.2, 40);
    mouth_driver_free(md1);
    rig_rule_free(r1);

    // 低响度段：全新 RigRule + MouthDriver（等价一条新语句的起点）。
    RigRule* r2 = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r2);
    MouthDriver* md2 = mouth_driver_new(r2, 60);
    TEST_ASSERT_NOT_NULL(md2);
    mouth_driver_set_speaking(md2, true);
    const double lo = feed_constant(r2, md2, mouth, 0.03, 40);
    mouth_driver_free(md2);
    rig_rule_free(r2);

    printf("  高 RMS 0.2 → %.2f，低 RMS 0.03 → %.2f（低/高比值 %.2f）\n", hi, lo, lo / hi);
    TEST_ASSERT_TRUE_MESSAGE(hi > 12.0, "高 RMS 段应饱满开合");
    TEST_ASSERT_TRUE_MESSAGE(lo > 12.0, "低 RMS 段应饱满开合（不被掐成闭嘴）");
    TEST_ASSERT_TRUE_MESSAGE(lo >= hi * 0.7, "跨响度终值开合度应一致（低/高 ≥ 0.7）");

    rig_theme_free(t);
}

// AC-101.3：高→低响度切换平滑——先恒定 0.2（饱满），切到 0.03：过渡期开合度由 release 包络与
// 慢速峰值衰减支配，不得闪闭归零（突跳），并随 env_max 衰减在约 2s 内恢复饱满。
static void test_pipeline_loud_to_soft_smooth(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    const int mouth = rig_theme_find_param(t, "MouthShape");
    MouthDriver* md = mouth_driver_new(r, 60);
    TEST_ASSERT_NOT_NULL(md);
    mouth_driver_set_speaking(md, true);

    feed_constant(r, md, mouth, 0.2, 40);   // 高响度段：饱满开合
    double mn_transition = 1e9;             // 过渡窗口（切换后前 ~384ms）最低开合度
    double last = 0.0;
    for (int i = 0; i < 140; ++i) {         // 140 块 ≈ 2.24s：env_max 衰减至 0.03 后 norm→1
        mouth_driver_feed_audio(md, 0.03, 16.0);
        for (int f = 0; f < kFramesPerBlock; ++f) last = rig_rule_update(r, 16.0)[mouth];
        if (i < 24 && last < mn_transition) mn_transition = last;
    }
    printf("  高→低切换：过渡期最低 MouthShape=%.2f，2.2s 后=%.2f\n", mn_transition, last);
    TEST_ASSERT_TRUE_MESSAGE(mn_transition > 1.0, "高→低切换过渡期不得闪闭（无突跳归零）");
    TEST_ASSERT_TRUE_MESSAGE(last > 12.0, "低响度段随 env_max 衰减应恢复饱满开合");

    mouth_driver_free(md);
    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_pipeline_delay_compensation);
    RUN_TEST(test_pipeline_delay_compensation_production_block);  // AC-102（20261112_dh-lipsync-sync）
    RUN_TEST(test_pipeline_mouth_tracks_audio);
    RUN_TEST(test_pipeline_stop_returns_to_neutral);
    RUN_TEST(test_pipeline_active_but_silent_is_closed);
    RUN_TEST(test_pipeline_reactivate_opens_again);
    RUN_TEST(test_pipeline_low_rms_normalized_full_open);   // AC-101.1
    RUN_TEST(test_pipeline_loudness_parity);                // AC-101.2
    RUN_TEST(test_pipeline_loud_to_soft_smooth);            // AC-101.3
    return UNITY_END();
}
