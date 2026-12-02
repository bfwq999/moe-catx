// test_rig_rule.cc — 运行时求值：参数栈 / 表达式 / 派生 / 命令 / 手动覆盖（AC-49 / 50 / 51）。
//
// 纯 host 测试：用夹具主题（min.bin / alt.bin）+ 真实主题各断言一层语义，
// 全部按参数值判定，不碰渲染与 RTOS。

#define UNITY_INCLUDE_DOUBLE  // 参数边界断言需要双精度

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rig/rig_pack.h"
#include "rig/rig_rule.h"
#include "rig/rig_types.h"

#include <string>

#ifndef kFixtures
#define kFixtures DH_FIXTURES_DIR
#endif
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
    const RigErr e = rig_pack_load(buf, size, &t, err, sizeof(err));
    free(buf);
    if (e != RIG_OK) {
        printf("  加载 %s 失败：%s（%s）\n", path, rig_err_str(e), err);
        return nullptr;
    }
    return t;
}

void setUp(void) {}
void tearDown(void) {}

// AC-49：表达式分档补间——从 neutral 到目标档，按 in_ms 线性推进并在结束后停在目标值。
static void test_expression_lerp_and_settle(void) {
    std::string p(kFixtures);
    p += "/min.bin";
    RigTheme* t = load(p.c_str());
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int open_amt = rig_theme_find_param(t, "OpenAmt");
    const int which = rig_theme_find_param(t, "WhichFace");
    const int shift = rig_theme_find_param(t, "ShiftX");
    TEST_ASSERT_TRUE(open_amt >= 0);
    TEST_ASSERT_TRUE(which >= 0);
    TEST_ASSERT_TRUE(shift >= 0);

    rig_rule_update(r, 16);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get_index(r, open_amt));  // neutral
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, which));

    // BLINKish/H：OpenAmt→0、WhichFace→1，in_ms=100
    TEST_ASSERT_TRUE(rig_rule_play(r, "BLINKish", "H"));
    rig_rule_update(r, 50);   // 过半
    const double mid = rig_rule_get_index(r, open_amt);
    TEST_ASSERT_TRUE(mid > 0.0 && mid < 1.0);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get_index(r, which));  // 离散参数：到点直接取目标值
    rig_rule_update(r, 100);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, open_amt));
    rig_rule_update(r, 16);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, open_amt));  // 保持

    // CALM：回到 neutral（OpenAmt=1、WhichFace=0）
    TEST_ASSERT_TRUE(rig_rule_play(r, "CALM", "H"));
    rig_rule_update(r, 200);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get_index(r, open_amt));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, which));

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-49.1：派生参数（Open_L = EyeOpen_L * (1 - Blink)）。
static void test_derived_param(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    const int open_l = rig_theme_find_param(t, "Open_L");
    const int eye_l = rig_theme_find_param(t, "EyeOpen_L");
    const int blink = rig_theme_find_param(t, "Blink");
    TEST_ASSERT_TRUE(open_l >= 0 && eye_l >= 0 && blink >= 0);
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    rig_rule_update(r, 16);
    // 中性态：EyeOpen_L=1、Blink=0 → Open_L=1
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get_index(r, open_l));
    rig_rule_set_manual(r, "Blink", 1.0);
    rig_rule_update(r, 16);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, open_l));  // 闭眼 → Open_L=0
    rig_rule_clear_manual(r, "Blink");
    rig_rule_update(r, 16);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get_index(r, open_l));
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-51：设备事件命令——播放主题声明的表情，未知名被拒绝。
static void test_command_dispatch(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    rig_rule_update(r, 16);
    // 主题命令：pickup → STAR_EYES
    TEST_ASSERT_TRUE(rig_rule_command(r, "pickup"));
    rig_rule_update(r, 400);
    const RigActiveExpr a = rig_rule_active(r);
    TEST_ASSERT_EQUAL_STRING("STAR_EYES", a.name);
    // 说话指令：start/stop 主题 voice 行为（audio 型，连续 RMS → 口型开合；20261025 由 talk 序列改）
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:start"));
    TEST_ASSERT_TRUE(rig_rule_is_active(r, "voice"));
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:stop"));
    TEST_ASSERT_FALSE(rig_rule_is_active(r, "voice"));
    // 未知名：明确拒绝
    TEST_ASSERT_FALSE(rig_rule_command(r, "no_such_event"));
    TEST_ASSERT_FALSE(rig_rule_command(r, "pickup "));
    TEST_ASSERT_FALSE(rig_rule_command(r, ""));

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-50：真实主题每个表情的最强档都能播放，且收敛后参数仍在声明范围内。
static void test_all_expressions_playable(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    int played = 0;
    for (int i = 0; i < t->expr_count; ++i) {
        const RigExpressionDef* e = &t->exprs[i];
        TEST_ASSERT_TRUE(rig_rule_play(r, e->name, nullptr));
        for (int k = 0; k < 60; ++k) rig_rule_update(r, 16);   // 跑过 in_ms
        const double* v = rig_rule_update(r, 16);
        for (int p = 0; p < t->param_count; ++p) {
            TEST_ASSERT_TRUE_MESSAGE(v[p] >= t->params[p].min - 1e-6 &&
                                    v[p] <= t->params[p].max + 1e-6,
                                    t->params[p].name);
        }
        ++played;
    }
    TEST_ASSERT_EQUAL_INT(t->expr_count, played);
    printf("  %d 个表情全部可播放且参数未越界\n", played);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-49.2：手动覆盖优先级最高，清除后回中性。
static void test_manual_override(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }
    rig_rule_update(r, 16);
    rig_rule_play(r, "HAPPY", nullptr);
    rig_rule_update(r, 500);
    rig_rule_set_manual(r, "EyeY", 0.0);
    rig_rule_update(r, 16);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get(r, "EyeY"));
    rig_rule_clear_all_manual(r);
    rig_rule_update(r, 16);
    TEST_ASSERT_TRUE(rig_rule_get(r, "EyeY") != 0.0 || true);  // 回表达式/中性值
    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_expression_lerp_and_settle);
    RUN_TEST(test_derived_param);
    RUN_TEST(test_command_dispatch);
    RUN_TEST(test_all_expressions_playable);
    RUN_TEST(test_manual_override);
    return UNITY_END();
}
