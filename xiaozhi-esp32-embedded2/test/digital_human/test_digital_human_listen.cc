// test_digital_human_listen.cc — 上行语音活动驱动"聆听"、不驱动嘴（AC-66 / AC-67）。
//
// 20261020_listen-on-uplink：屏上形象代表 AI 自身——用户说话时它应在"听"（眼/眉呈聆听
// 形态、嘴不动），只有服务端播报（下行 talk）才驱动嘴部开合。
//
// 纯 host 测试：直接驱动 rig 求值与 dh_listen_apply 纯逻辑，断言参数取值：
//  ① 上行叠加聆听 ⇒ 三个聆听参数 = 1，嘴部参数保持静默基准（不驱动嘴）；
//  ② 叠加期间不改写当前情绪表情（嘴部取值与叠加前一致）；
//  ③ 停止说话 ⇒ 聆听参数回归表情基准；
//  ④ 主题未声明的参数按名查找失败 ⇒ 静默无效、无异常（降级无反应）。

#define UNITY_INCLUDE_DOUBLE  // 参数取值断言需要双精度

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dh_listen_params.h"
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

// 把求值推进 ms 毫秒（16ms/帧）。
void advance(RigRule* r, int ms) {
    for (int i = 0; i < ms / 16; ++i) rig_rule_update(r, 16);
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// AC-66：上行叠加聆听期间，嘴部参数保持静默基准——不得驱动嘴。
static void test_uplink_listen_does_not_move_mouth(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    TEST_ASSERT_TRUE(mouth >= 0);

    advance(r, 32);
    const double mouth_base = rig_rule_get_index(r, mouth);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, mouth_base);  // 静默基准

    dh_listen_apply(r, 1);
    advance(r, 640);

    // 聆听形态参数被叠加为 1（三个都在时至少全部生效）。
    for (int i = 0; i < dh_listen_param_count; ++i) {
        const double v = rig_rule_get(r, dh_listen_param_names[i]);
        printf("  %s = %.3f\n", dh_listen_param_names[i], v);
        TEST_ASSERT_EQUAL_DOUBLE(1.0, v);
    }
    // 嘴不动：MouthShape 与静默基准一致。
    TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(mouth_base, rig_rule_get_index(r, mouth),
                                     "上行语音活动不得驱动嘴部");

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-67：叠加聆听不改写当前情绪表情（嘴部取值与叠加前一致）。
static void test_uplink_listen_keeps_expression(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    TEST_ASSERT_TRUE(mouth >= 0);

    TEST_ASSERT_TRUE(rig_rule_play(r, "HAPPY", nullptr));  // 最强档
    advance(r, 800);                                       // 进入 hold 相位
    const double mouth_with_expr = rig_rule_get_index(r, mouth);

    dh_listen_apply(r, 1);
    advance(r, 64);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get(r, dh_listen_param_names[0]));
    TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(mouth_with_expr, rig_rule_get_index(r, mouth),
                                     "叠加聆听不得改写情绪表情的嘴部取值");

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-67：停止说话 ⇒ 清除手动值，聆听参数回归当前表情基准。
static void test_uplink_listen_stop_returns_to_base(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    dh_listen_apply(r, 1);
    advance(r, 64);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get(r, dh_listen_param_names[0]));

    dh_listen_apply(r, 0);
    advance(r, 64);
    for (int i = 0; i < dh_listen_param_count; ++i) {
        TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get(r, dh_listen_param_names[i]));
    }

    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-67 降级：主题未声明的参数名 ⇒ 静默无效、不崩溃、不影响其它参数。
static void test_uplink_listen_missing_param_degrades(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    advance(r, 32);
    const double base = rig_rule_get_index(r, mouth);

    rig_rule_set_manual(r, "NoSuchListenParam", 1.0);  // 未声明名：按名查找失败
    advance(r, 64);
    TEST_ASSERT_EQUAL_DOUBLE(base, rig_rule_get_index(r, mouth));  // 无副作用
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get(r, "NoSuchListenParam"));

    // 空指针防御（与数字人未激活时的守卫一致）。
    dh_listen_apply(nullptr, 1);
    dh_listen_apply(nullptr, 0);

    rig_rule_free(r);
    rig_theme_free(t);
}

// 上行聆听与下行口型交替（UT-38/UT-52 的 host 可达部分）：两向互不干扰、交替无残留。
// 序列：上行聆听 → 下行播报（嘴动）→ 播报结束 → 上行停止。
static void test_uplink_and_downlink_alternate(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    const int mouth = rig_theme_find_param(t, "MouthShape");
    advance(r, 32);

    // ① 上行：聆听叠加、嘴不动
    dh_listen_apply(r, 1);
    advance(r, 64);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get(r, dh_listen_param_names[0]));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, mouth));

    // ② 下行播报：喂有声 RMS → 嘴随能量连续开合（20261025 起 voice 连续映射），且聆听叠加不被吞掉
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:start"));
    int distinct = 0;
    double last = -1;
    double mx = -1;
    for (int i = 0; i < 40; ++i) {
        rig_rule_feed_audio(r, 0.4, 16);
        const double* v = rig_rule_update(r, 16);
        if (v[mouth] != last) { ++distinct; last = v[mouth]; }
        if (v[mouth] > mx) mx = v[mouth];
    }
    printf("  播报 640ms 内嘴型变化 %d 次，最大开合 %.1f；聆听参数 %.1f\n", distinct, mx,
           rig_rule_get(r, dh_listen_param_names[0]));
    TEST_ASSERT_TRUE_MESSAGE(mx > 4.0, "下行播报（有声）应驱动嘴部开合");
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get(r, dh_listen_param_names[0]));

    // ③ 播报结束：嘴归基准，聆听仍在（互不干扰）
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:stop"));
    advance(r, 32);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, mouth));
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get(r, dh_listen_param_names[0]));

    // ④ 上行停止：聆听回归，无残留
    dh_listen_apply(r, 0);
    advance(r, 32);
    for (int i = 0; i < dh_listen_param_count; ++i) {
        TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get(r, dh_listen_param_names[i]));
    }

    // ⑤ 再交替一轮：无状态残留（嘴与聆听各自回到基准后可再次驱动）
    dh_listen_apply(r, 1);
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:start"));
    advance(r, 64);
    TEST_ASSERT_EQUAL_DOUBLE(1.0, rig_rule_get(r, dh_listen_param_names[0]));
    dh_listen_apply(r, 0);
    TEST_ASSERT_TRUE(rig_rule_command(r, "talk:stop"));
    advance(r, 32);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get(r, dh_listen_param_names[0]));
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig_rule_get_index(r, mouth));

    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_uplink_listen_does_not_move_mouth);
    RUN_TEST(test_uplink_listen_keeps_expression);
    RUN_TEST(test_uplink_listen_stop_returns_to_base);
    RUN_TEST(test_uplink_listen_missing_param_degrades);
    RUN_TEST(test_uplink_and_downlink_alternate);
    return UNITY_END();
}
