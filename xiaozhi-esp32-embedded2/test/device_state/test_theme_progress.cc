// test_theme_progress.cc — 主题包下载进度上报纯逻辑单测（20261106_dh-expr-pack-ui · AC-93）。
//
// 覆盖（embedded2-api §1.3.x / server-api §1.9 / integration-test.md IT-11 装配同构声明）：
//   - 载荷精确形状（与 server 受理逐字同构）：{"theme_id":"x","progress":N}；失败终态附
//     "status":"failed"；progress 越界钳制 [0,100]；theme_id 为空/NULL → 空串（不出帧）。
//   - ThemeIdFromUrl：URL basename 剥 .bin → theme_id；非 .bin 结尾/空串 → 空串（不出帧）。
//   - ThemeProgressThrottle：首条即发；10% 步进或 ≥1s 先到者为准；终态 100 恒发；
//     窗口内不发；1% 步进 <10% 且 <1s 不发。
//
// 运行：bash test/run_all_host_tests.sh theme_progress

#include <cstdio>
#include <cstring>
#include <string>

#include "device_report_policy.h"

#include <unity.h>

using app::BuildThemeProgressPayload;
using app::ThemeIdFromUrl;
using app::ThemeProgressThrottle;

namespace {

// Unity vanilla API 钩子（本套件无 per-test 夹具；C 链接，同 test_device_state 口径）
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

// ── AC-93：载荷精确形状（与 server 受理 / 清单消费同构）────────────────────────

void payload_progress_shape(void) {
    TEST_ASSERT_EQUAL_STRING(R"({"theme_id":"paopao","progress":30})",
                             BuildThemeProgressPayload("paopao", 30, false).c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"theme_id":"paopao","progress":100})",
                             BuildThemeProgressPayload("paopao", 100, false).c_str());
    // 失败终态载荷：status=failed（progress 占位 0）
    TEST_ASSERT_EQUAL_STRING(R"({"theme_id":"paopao","progress":0,"status":"failed"})",
                             BuildThemeProgressPayload("paopao", 55, true).c_str());
}

void payload_progress_clamps_and_rejects(void) {
    // 越界钳制 [0,100]（发送侧单点）
    TEST_ASSERT_EQUAL_STRING(R"({"theme_id":"x","progress":0})",
                             BuildThemeProgressPayload("x", -3, false).c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"theme_id":"x","progress":100})",
                             BuildThemeProgressPayload("x", 128, false).c_str());
    // theme_id 非法 → 空串（调用方据此不出帧）
    TEST_ASSERT_EQUAL_STRING("", BuildThemeProgressPayload(nullptr, 30, false).c_str());
    TEST_ASSERT_EQUAL_STRING("", BuildThemeProgressPayload("", 30, false).c_str());
}

// ── AC-93：URL → theme_id 推导 ────────────────────────────────────────────────

void theme_id_from_url(void) {
    char buf[96];
    TEST_ASSERT_EQUAL_STRING("robot",
                             ThemeIdFromUrl("http://10.0.2.2:8003/xiaozhi/xiaozhi/download/robot.bin", buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("emote",
                             ThemeIdFromUrl("http://host/emote.bin", buf, sizeof(buf)));
    // 非 .bin 结尾 / 空 URL / 纯 basename 无后缀 → 空串（零上报）
    TEST_ASSERT_EQUAL_STRING("", ThemeIdFromUrl("http://host/xiaozhi", buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("", ThemeIdFromUrl("", buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("", ThemeIdFromUrl(nullptr, buf, sizeof(buf)));
}

// ── AC-93：节流（10% 步进或 ≥1s 先到者为准；终态恒发）─────────────────────────

void throttle_first_and_step(void) {
    ThemeProgressThrottle t;
    TEST_ASSERT_TRUE(t.Allow(0, 1000));    // 首条即发
    TEST_ASSERT_FALSE(t.Allow(5, 1500));   // 5% < 10% 且 <1s：不发
    TEST_ASSERT_TRUE(t.Allow(10, 1800));   // 步进 ≥10%：发（先到）
    TEST_ASSERT_FALSE(t.Allow(12, 2000));  // 步进 <10% 且 <1s：不发
    TEST_ASSERT_FALSE(t.Allow(12, 2100));  // 距上次仅 300ms：仍不发
    TEST_ASSERT_TRUE(t.Allow(12, 2800));   // 距上次 ≥1s：发（先到）
}

void throttle_terminal_always(void) {
    ThemeProgressThrottle t;
    TEST_ASSERT_TRUE(t.Allow(0, 1000));
    TEST_ASSERT_FALSE(t.Allow(2, 1100));   // 窗口内
    TEST_ASSERT_TRUE(t.Allow(100, 1150));  // 终态 100 恒发（成功补发不受节流限制）
    TEST_ASSERT_TRUE(t.Allow(100, 1160));  // 终态重复仍恒发（幂等补发）
}

void throttle_clamps_percent(void) {
    ThemeProgressThrottle t;
    TEST_ASSERT_TRUE(t.Allow(-5, 1000));   // 钳 0 → 首条
    TEST_ASSERT_TRUE(t.Allow(150, 1200));  // 钳 100 → 终态恒发
}

void run_tests(void) {
    RUN_TEST(payload_progress_shape);
    RUN_TEST(payload_progress_clamps_and_rejects);
    RUN_TEST(theme_id_from_url);
    RUN_TEST(throttle_first_and_step);
    RUN_TEST(throttle_terminal_always);
    RUN_TEST(throttle_clamps_percent);
}

}  // namespace

int main(void) {
    UNITY_BEGIN();
    run_tests();
    return UNITY_END();
}
