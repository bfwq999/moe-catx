// test_dh_expr_resolver.cc — REPL 表情命令按当前主题动态解析（20261116_standard-emotion-set /
// T38-10 / AC-111）。
//
// 覆盖（测试名带 AC 号，grep 可定位）：
//   test_AC111_1_resolves_theme_expression_names   主题形象名直配（大小写不敏感）：
//                                                  paopao "happy"/"HAPPY"→HAPPY、"wink_left"→
//                                                  WINK_LEFT（主题特有形象，旧预设集合没有）
//   test_AC111_2_resolves_card_alias               卡名别名（rig_theme_find_card 命中→取其 expr）：
//                                                  "smile"→HAPPY、"kiss"→HEART_EYES；大小写等价沿用
//   test_AC111_3_miss_returns_miss_no_fallback     未命中→MISS 不兜底：robot 主题 "wink_left" MISS
//                                                  （paopao 特有）；theme==NULL / 空串 / 未知名均
//                                                  MISS（robot 有 HAPPY 也不落 HAPPY）
//   test_AC111_4_chinese_alias_still_works_within_theme
//                                                  既有中文别名沿用：别名→规范名后仍须命中当前主题
//                                                  （robot "开心"→HAPPY 命中；robot "哭"→规范名
//                                                  WRONGED 不在 robot → MISS 不兜底）
//   test_AC111_5_miss_keeps_current_expression     接线层口径：MISS 后不产出任何可播放名（out 清空
//                                                  → 无从调用 PlayByName）+ 回执文案「当前主题
//                                                  无此表情」单一真源（REPL 壳层同引用该常量），
//                                                  组合断言「保持当前表情不变」
//   test_AC111_6_dual_theme_parse_sets_differ      同一输入在两主题解析结果不同或一彼一 MISS
//                                                  （IT-17 ③ 的 REPL 侧支撑）
//
// 主题夹具：出厂包 paopao（15 形象 / 20 卡）+ robot（6 形象 / 6 卡，双主题口径真源）。
// 解析路径零 heap 分配（gate 族纯逻辑先例）：本文件不注入计数分配器，resolver 实现内
// 无任何分配调用（源码纪律，见 dh_expr_resolver.c）。

#define UNITY_INCLUDE_DOUBLE

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dh_expr_resolver.h"   // 被测：dh_expr_resolve / DH_EXPR_MISS_REPLY（纯逻辑，零 IDF 依赖）
#include "rig/rig_pack.h"
#include "rig/rig_types.h"

// 主题包路径：编译期绝对路径（与 test_rig_theme_cards.cc 同口径，ctest 工作目录是 build）。
#ifndef DH_THEME_BIN
#define DH_THEME_BIN "../../main/assets/xiaozhi/0/emote.bin"
#endif
#ifndef DH_ROBOT_THEME_BIN
#define DH_ROBOT_THEME_BIN "../../../xiaozhi-esp32-scripts/make_human_assets/themes/robot/emote.bin"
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

/** 装载主题包（断言成功并返回容器；失败时 Unity 已终止当前用例）。 */
static RigTheme* load_theme_bin(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    TEST_ASSERT_NOT_NULL_MESSAGE(buf, path);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    const RigErr e = rig_pack_load(buf, size, &t, err, sizeof(err));
    free(buf);
    TEST_ASSERT_EQUAL_INT_MESSAGE(RIG_OK, e, err);
    if (e != RIG_OK) return nullptr;
    return t;
}

// 命中口径：结果为 HIT 且 out 恰为期望形象名（实际命中的主题形象名）。
static void expect_hit(const RigTheme* t, const char* in, const char* want) {
    char out[DH_EXPR_NAME_MAX] = {0};
    const dh_expr_result_t r = dh_expr_resolve(t, in, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT_MESSAGE(DH_EXPR_HIT, r, in);
    TEST_ASSERT_EQUAL_STRING_MESSAGE(want, out, in);
}

// 未命中口径：结果为 MISS 且 out 被清空——不产出任何可播放名（接线层无从触发表情切换）。
static void expect_miss(const RigTheme* t, const char* in) {
    char out[DH_EXPR_NAME_MAX];
    memset(out, '#', sizeof(out));  // 哨兵：MISS 后必须为空串
    out[sizeof(out) - 1] = '\0';
    const dh_expr_result_t r =
        dh_expr_resolve(t, in, out, sizeof(out));
    TEST_ASSERT_EQUAL_INT_MESSAGE(DH_EXPR_MISS, r, in);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", out, in);
}

void setUp(void) {}
void tearDown(void) {}

// AC-111.1：主题形象名直配（解析顺序①），大小写不敏感；主题特有形象（旧预设集合没有）可直配。
static void test_AC111_1_resolves_theme_expression_names(void) {
    RigTheme* t = load_theme_bin(DH_THEME_BIN);   // paopao：15 形象 / 20 卡
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    expect_hit(t, "happy", "HAPPY");
    expect_hit(t, "HAPPY", "HAPPY");
    expect_hit(t, "HaPpY", "HAPPY");              // 既有 ASCII 大小写等价沿用
    // paopao 特有形象：旧写死预设集合（12 预设）没有，按当前主题动态可解析（AC-111 核心）。
    expect_hit(t, "wink_left", "WINK_LEFT");
    expect_hit(t, "WINK_RIGHT", "WINK_RIGHT");
    expect_hit(t, "dizzy", "DIZZY");
    rig_theme_free(t);
}

// AC-111.2：卡名别名（解析顺序②，rig_theme_find_card 命中 → 取 cards[idx].expr）；
// 大小写等价机制沿用（既有口径）。
static void test_AC111_2_resolves_card_alias(void) {
    RigTheme* t = load_theme_bin(DH_THEME_BIN);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    expect_hit(t, "smile", "HAPPY");       // 卡名 smile → expr HAPPY
    expect_hit(t, "kiss", "HEART_EYES");   // 卡名 kiss → expr HEART_EYES
    expect_hit(t, "SMILE", "HAPPY");       // 卡名别名同样大小写不敏感
    expect_hit(t, "zany", "WINK_RIGHT");   // 卡名 zany → expr WINK_RIGHT
    rig_theme_free(t);
}

// AC-111.3：未命中 → MISS，不兜底（旧 unknown→HAPPY 兜底删除）；theme==NULL / 空串不崩溃。
static void test_AC111_3_miss_returns_miss_no_fallback(void) {
    RigTheme* robot = load_theme_bin(DH_ROBOT_THEME_BIN);  // robot：6 形象（无 WINK_LEFT）
    TEST_ASSERT_NOT_NULL(robot);
    if (robot) {
        expect_miss(robot, "wink_left");   // paopao 特有形象：robot 主题无 → MISS
        // robot 有 HAPPY，未知名也不得兜底切到 HAPPY（不兜底切换）。
        expect_miss(robot, "banana");
        expect_miss(robot, "happ");        // 前缀不完整
        rig_theme_free(robot);
    }
    // theme==NULL（主题未装载）：一律 MISS，不崩溃。
    expect_miss(nullptr, "happy");
    expect_miss(nullptr, nullptr);
    // 空串：MISS。
    RigTheme* paopao = load_theme_bin(DH_THEME_BIN);
    TEST_ASSERT_NOT_NULL(paopao);
    if (paopao) {
        expect_miss(paopao, "");
        rig_theme_free(paopao);
    }
}

// AC-111.4：既有中文别名机制沿用——别名 → 规范名后仍须命中当前主题；
// 规范名不在当前主题 → MISS（不兜底）。
static void test_AC111_4_chinese_alias_still_works_within_theme(void) {
    RigTheme* robot = load_theme_bin(DH_ROBOT_THEME_BIN);
    RigTheme* paopao = load_theme_bin(DH_THEME_BIN);
    TEST_ASSERT_NOT_NULL(robot);
    TEST_ASSERT_NOT_NULL(paopao);
    if (robot) {
        expect_hit(robot, "开心", "HAPPY");   // 中文别名 → 规范名 HAPPY 在 robot 内命中
        expect_miss(robot, "哭");             // 规范名 WRONGED 不在 robot → MISS（不兜底）
        expect_miss(robot, "眨眼");           // 规范名 WINK 不在 robot → MISS
        rig_theme_free(robot);
    }
    if (paopao) {
        expect_hit(paopao, "哭", "WRONGED");    // 同一别名在 paopao 内命中（含泪就近映射）
        expect_hit(paopao, "委屈", "WRONGED");
        rig_theme_free(paopao);
    }
}

// AC-111.5：接线层口径——MISS 后不再调用 PlayByName（可观测组合断言）：
// ① MISS 不产出任何可播放名（out 清空 ⇒ 接线层无从触发表情切换，状态保持）；
// ② 回执文案「当前主题无此表情」单一真源 DH_EXPR_MISS_REPLY（digital_human_repl.cc 同引用）；
// ③ 对照同主题 HIT 路径仍产出可播放名（证明非解析器整体失效）。
// 旧实现下 "banana" 会兜底切到 HAPPY（表情状态被改写）；新实现保持当前表情不变。
static void test_AC111_5_miss_keeps_current_expression(void) {
    RigTheme* robot = load_theme_bin(DH_ROBOT_THEME_BIN);  // robot 含 HAPPY
    TEST_ASSERT_NOT_NULL(robot);
    if (!robot) return;
    expect_miss(robot, "banana");     // 旧实现 → HAPPY（兜底切换）；新实现 MISS 且不产出名
    expect_miss(robot, "wink_left");
    TEST_ASSERT_TRUE(strstr(DH_EXPR_MISS_REPLY, "当前主题无此表情") != nullptr);
    expect_hit(robot, "happy", "HAPPY");   // 对照：HIT 路径正常产出可播放名
    rig_theme_free(robot);
}

// AC-111.6：双主题解析集随主题变化——同一输入两主题结果不同或一彼一 MISS
// （IT-17 ③「host 双主题 REPL 解析」的 REPL 侧支撑）。
static void test_AC111_6_dual_theme_parse_sets_differ(void) {
    RigTheme* paopao = load_theme_bin(DH_THEME_BIN);
    RigTheme* robot = load_theme_bin(DH_ROBOT_THEME_BIN);
    TEST_ASSERT_NOT_NULL(paopao);
    TEST_ASSERT_NOT_NULL(robot);
    if (paopao && robot) {
        // 同输入 "sad"：paopao 卡名 sad→WRONGED（含泪）；robot 卡名 sad→SAD —— 结果随主题不同。
        expect_hit(paopao, "sad", "WRONGED");
        expect_hit(robot, "sad", "SAD");
        // "wink_left"：paopao 命中 / robot MISS（一彼一 MISS，解析集随主题变化）。
        expect_hit(paopao, "wink_left", "WINK_LEFT");
        expect_miss(robot, "wink_left");
        // 交集仍命中：两主题都声明 HAPPY。
        expect_hit(paopao, "happy", "HAPPY");
        expect_hit(robot, "happy", "HAPPY");
    }
    if (paopao) rig_theme_free(paopao);
    if (robot) rig_theme_free(robot);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC111_1_resolves_theme_expression_names);
    RUN_TEST(test_AC111_2_resolves_card_alias);
    RUN_TEST(test_AC111_3_miss_returns_miss_no_fallback);
    RUN_TEST(test_AC111_4_chinese_alias_still_works_within_theme);
    RUN_TEST(test_AC111_5_miss_keeps_current_expression);
    RUN_TEST(test_AC111_6_dual_theme_parse_sets_differ);
    return UNITY_END();
}
