// test_digital_human_downlink.cc — 下行口型驱动（AC-51 / 20261025 连续 RMS 口型）。
//
// 20261025 之前：下行口型由 talk 序列行为驱动，若对每块有声 PCM 都发 talk:start 会把序列
// 重置回头部，嘴被钉在开口段（"张开不动"）。20261025 起改为 voice（audio 型）连续 RMS 开合映射：
// 嘴型随真实波形能量连续变化、且经输出延迟补偿与声音对齐。本测试验证新契约：
//   · 嘴型随能量连续开合（大声→张大、静音→闭合），不再被钉死在固定值；
//   · talk:start 仅上升沿发一次（当前固件逻辑），且不破坏能量跟踪（幂等）；
//   · 句间停顿（下降沿 stop）后嘴回归中性（闭嘴）。
//
// host 直跑真实 rig 引擎 + 真实主题，复现两种信号逻辑并断言嘴型范围（非目视）。

#define UNITY_INCLUDE_DOUBLE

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

namespace {

uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
        free(buf);
        fclose(f);
        return nullptr;
    }
    fclose(f);
    *out_size = static_cast<size_t>(n);
    return buf;
}

RigTheme* load(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, size, &t, err, sizeof(err)) != RIG_OK) {
        printf("  主题加载失败：%s\n", err);
        free(buf);
        return nullptr;
    }
    free(buf);
    return t;
}

void advance(RigRule* r, int ms) {
    for (int i = 0; i < ms / 16; ++i) rig_rule_update(r, 16);
}

// 模拟一场播报并统计嘴型范围：有声（loud_rms）与静音交替两轮，每块约 64ms。
// edge_only=true  → 仅上升沿发 talk:start（当前固件逻辑）；
// edge_only=false → 每块有声都发 talk:start（历史 bug 复现逻辑，连续模型下幂等无害）。
// 返回 MouthShape 去重变化次数；通过出参给范围 [min,max]。
int run_downlink(RigTheme* t, RigRule* r, bool edge_only, int* out_min, int* out_max) {
    const double kLoudRms = 1.0;    // 大声段能量（归一化域满幅；生产路径喂 rig 前已由 MouthDriver 归一化）
    const double kRmsMin = 0.04;    // 下行说话检测阈值（talk 二值激活判据，与主题 voice 区间解耦）
    const int kFramesPerBlock = 4;
    const int spoken = 24, silence = 5;
    double rms[2 * spoken + 2 * silence];
    int n = 0;
    for (int i = 0; i < spoken; ++i) rms[n++] = kLoudRms;
    for (int i = 0; i < silence; ++i) rms[n++] = 0.0;
    for (int i = 0; i < spoken; ++i) rms[n++] = kLoudRms;
    for (int i = 0; i < silence; ++i) rms[n++] = 0.0;

    const int mouth = rig_theme_find_param(t, "MouthShape");
    int prev_speaking = 0;
    int distinct = 0;
    double last = -1e9;
    double mn = 1e9, mx = -1e9;
    for (int b = 0; b < n; ++b) {
        const bool speaking = rms[b] >= kRmsMin;
        if (speaking) {
            if (!edge_only || !prev_speaking) rig_rule_command(r, "talk:start");
        } else {
            if (prev_speaking) rig_rule_command(r, "talk:stop");
        }
        prev_speaking = speaking ? 1 : 0;
        for (int f = 0; f < kFramesPerBlock; ++f) {
            rig_rule_feed_audio(r, rms[b], 16);
            const double* v = rig_rule_update(r, 16);
            const double mv = v[mouth];
            if (mv < mn) mn = mv;
            if (mv > mx) mx = mv;
            if (mv != last) { ++distinct; last = mv; }
        }
    }
    if (out_min) *out_min = static_cast<int>(mn);
    if (out_max) *out_max = static_cast<int>(mx);
    return distinct;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// 新契约：连续 RMS 模型下嘴随能量连续开合，不再被钉死在固定值（旧序列重置 bug 已不存在）。
static void test_downlink_mouth_tracks_audio(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;

    int omin, omax;
    RigRule* r1 = rig_rule_new(t);
    const int o_distinct = run_downlink(t, r1, /*edge_only=*/false, &omin, &omax);
    rig_rule_free(r1);

    int nmin, nmax;
    RigRule* r2 = rig_rule_new(t);
    const int n_distinct = run_downlink(t, r2, /*edge_only=*/true, &nmin, &nmax);
    rig_rule_free(r2);

    printf("  [每块start] 嘴型范围 [%d,%d]（变化 %d 次）\n", omin, omax, o_distinct);
    printf("  [仅上升沿] 嘴型范围 [%d,%d]（变化 %d 次）\n", nmin, nmax, n_distinct);

    // 无论每块 start 还是仅上升沿，连续模型下嘴都随能量大幅开合（不再被钉在开口段）。
    TEST_ASSERT_TRUE_MESSAGE(omax >= 8, "每块 start 也应在大声段把嘴张大（连续模型无序列重置 bug）");
    TEST_ASSERT_TRUE_MESSAGE(nmax >= 8, "仅上升沿也应在大声段把嘴张大");
    // 静音段必须闭合到 0（能量→开合度映射：静音→闭嘴）。
    TEST_ASSERT_EQUAL_DOUBLE(0.0, nmin);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, omin);

    rig_theme_free(t);
}

// 句间停顿：上升沿 start → 播报（有声）→ 下降沿 stop 后，嘴归中性（闭嘴）。
static void test_downlink_stop_returns_to_neutral(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    advance(r, 32);
    rig_rule_command(r, "talk:start");                       // 上升沿（一次性）
    for (int i = 0; i < 10; ++i) {                           // 持续播报（有声）
        rig_rule_feed_audio(r, 0.4, 16);
        for (int f = 0; f < 4; ++f) rig_rule_update(r, 16);
    }
    const double open = rig_rule_get_index(r, mouth);
    TEST_ASSERT_TRUE(open > 4.0);                            // 有声 → 嘴开
    rig_rule_command(r, "talk:stop");                        // 下降沿（句间停顿）
    advance(r, 256);                                         // 释放包络 + 回归
    TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(0.0, rig_rule_get_index(r, mouth),
                                     "句间停顿后应闭嘴归中性");

    rig_rule_free(r);
    rig_theme_free(t);
}

// ── AC-110 / DEC-2（T38-11）：PushServerEmotion 直连直播下行口径 ─────────────
// 服务端已完成「符号→表情卡→形象」全部解析，emote/llm 携带的 emotion 字段即当前主题的
// 表情形象名；设备侧 23 名硬编码映射表（server_emotion_map，原 smile→HAPPY 等跨语义映射）
// 退役，不再做任何映射改写。可观测口径与既有 downlink 用例同源：真实主题 + rig_rule_play
// （DigitalHuman::PlayByName 的底层入口）——形象名直接可达、未声明名拒绝。

// 主题已声明的形象名（服务端新契约下发形态，如 HAPPY/WRONGED）→ 播放路径不变：
// 直传即可被引擎接受（含主题全部形象名逐个直查，无映射改写）。
static void test_AC110_downlink_theme_expression_names_play(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, "HAPPY", nullptr),
                             "HAPPY 直传应被引擎接受（播放路径不变）");
    TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, "WRONGED", nullptr),
                             "WRONGED 直传应被引擎接受（播放路径不变）");
    for (int i = 0; i < t->expr_count; ++i) {
        TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, t->exprs[i].name, nullptr),
                                 "主题声明的形象名应全部可直传播放（AC-110 直连，无映射）");
    }

    rig_rule_free(r);
    rig_theme_free(t);
}

// 未声明名 → 忽略：引擎拒绝、参数快照不变（无表情切换）、规则不污染（不崩溃）。
static void test_AC110_downlink_undeclared_name_ignored(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const char* undeclared[] = {"NO_SUCH_EXPRESSION", "banana", "HAPPy"};
    const int nparams = (t->param_count < 64) ? t->param_count : 64;
    for (const char* name : undeclared) {
        double snap[64];
        for (int i = 0; i < nparams; ++i) snap[i] = rig_rule_get_index(r, i);
        TEST_ASSERT_FALSE_MESSAGE(rig_rule_play(r, name, nullptr), name);
        for (int i = 0; i < nparams; ++i) {
            TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(snap[i], rig_rule_get_index(r, i), name);
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, "HAPPY", nullptr),
                             "拒绝路径不得污染规则状态");

    rig_rule_free(r);
    rig_theme_free(t);
}

// 退役守护的下行侧：不再经过任何跨语义映射表——退役前服务端 23 名小写名一律拒绝
// （原 server_emotion_map 曾把 smile→HAPPY、crying→WRONGED 等就近映射；直连后这些
// 名字不再是设备契约，协议不同步即整体忽略）。
static void test_AC110_downlink_no_cross_semantic_mapping(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    static const char* const legacy[] = {
        "smile", "laughing", "tearsjoy", "cool", "relieved",
        "adoring", "kiss", "craving",
        "wink", "playful", "smirk", "eyeroll",
        "sad", "crying",
        "angry", "shy", "surprised", "shocked", "thinking", "sleepy",
        "neutral", "music", "voice",
    };
    for (const char* name : legacy) {
        TEST_ASSERT_FALSE_MESSAGE(rig_rule_play(r, name, nullptr), name);
    }

    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_downlink_mouth_tracks_audio);
    RUN_TEST(test_downlink_stop_returns_to_neutral);
    RUN_TEST(test_AC110_downlink_theme_expression_names_play);
    RUN_TEST(test_AC110_downlink_undeclared_name_ignored);
    RUN_TEST(test_AC110_downlink_no_cross_semantic_mapping);
    return UNITY_END();
}
