// test/xiaozhi — 唤醒词词名 → 上报文本映射（main/xiaozhi/include/wake_word_display.h）。
//
// 2026-11-27 真机回归：esp-sr get_word_name() 返回拼音词名 Ni3Hao3Xiao3Zhi4，
// 原样上报导致服务端 wakeup_words（"你好小智"）匹配失败、把唤醒词当用户话语送大模型。
// 本用例锁定映射表口径与「未知词原样透传」的兜底语义。

#include "unity.h"
#include "wake_word_display.h"

#include <string>

void setUp(void) {}
void tearDown(void) {}

// 出厂 wn9 模型词名（带末尾声调数字）→ 中文
static void test_known_word_with_tone_suffix(void) {
    TEST_ASSERT_EQUAL_STRING("你好小智", app::WakeWordDisplayText("Ni3Hao3Xiao3Zhi4").c_str());
}

// 部分 esp-sr 版本省略末尾声调数字
static void test_known_word_without_tone_suffix(void) {
    TEST_ASSERT_EQUAL_STRING("你好小智", app::WakeWordDisplayText("Ni3Hao3Xiao3Zhi").c_str());
}

// 已是中文：幂等，不重复加工
static void test_chinese_is_idempotent(void) {
    TEST_ASSERT_EQUAL_STRING("你好小智", app::WakeWordDisplayText("你好小智").c_str());
}

// 未知词名（如后续热更新模型）：原样透传，不臆造中文
static void test_unknown_passthrough(void) {
    TEST_ASSERT_EQUAL_STRING("HiLeXin", app::WakeWordDisplayText("HiLeXin").c_str());
    TEST_ASSERT_EQUAL_STRING("hi", app::WakeWordDisplayText("hi").c_str());
}

// 空串不崩、返回空串（app 层对空词有单独回退，此处只保证纯函数安全）
static void test_empty_safe(void) {
    TEST_ASSERT_EQUAL_STRING("", app::WakeWordDisplayText("").c_str());
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_known_word_with_tone_suffix);
    RUN_TEST(test_known_word_without_tone_suffix);
    RUN_TEST(test_chinese_is_idempotent);
    RUN_TEST(test_unknown_passthrough);
    RUN_TEST(test_empty_safe);
    return UNITY_END();
}
