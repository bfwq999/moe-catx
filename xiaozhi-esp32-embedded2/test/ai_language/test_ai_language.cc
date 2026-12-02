// 聊天输出语言纯逻辑 host 单测（20261121_ai-settings-relocate，T54；套 sound_volume 同构）。
//
// 覆盖：IsValidLanguage 清单两值校验（含大小写/空串/前后空白拒绝）、
// ResolveStoredLanguage 键缺失/非法回默认 zh（embedded2-api §1.25 启动恢复段）。
#include "ai_language.h"

#include <string>

#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

// ── IsValidLanguage：仅 zh/en 合法（AC-12 设备端段） ──
static void test_valid_language_accepts_zh_en(void) {
    TEST_ASSERT_TRUE(ai_language::IsValidLanguage("zh"));
    TEST_ASSERT_TRUE(ai_language::IsValidLanguage("en"));
}

static void test_valid_language_rejects_others(void) {
    TEST_ASSERT_FALSE(ai_language::IsValidLanguage(""));           // 空串
    TEST_ASSERT_FALSE(ai_language::IsValidLanguage("ZH"));         // 大写不归一
    TEST_ASSERT_FALSE(ai_language::IsValidLanguage("zh "));        // 带空白
    TEST_ASSERT_FALSE(ai_language::IsValidLanguage("fr"));         // 清单外
    TEST_ASSERT_FALSE(ai_language::IsValidLanguage("cantonese"));  // 方言值不合法
}

// ── ResolveStoredLanguage：缺/非法回默认 zh（AC-140 兼容口径） ──
static void test_resolve_stored_valid(void) {
    std::string actual;
    TEST_ASSERT_TRUE(ai_language::ResolveStoredLanguage("en", true, &actual));
    TEST_ASSERT_EQUAL_STRING("en", actual.c_str());
}

static void test_resolve_missing_falls_back_default(void) {
    std::string actual;
    TEST_ASSERT_FALSE(ai_language::ResolveStoredLanguage("", false, &actual));
    TEST_ASSERT_EQUAL_STRING("zh", actual.c_str());
}

static void test_resolve_invalid_falls_back_default(void) {
    std::string actual;
    TEST_ASSERT_FALSE(ai_language::ResolveStoredLanguage("korean", true, &actual));
    TEST_ASSERT_EQUAL_STRING("zh", actual.c_str());
}

static void test_resolve_null_out_rejected(void) {
    TEST_ASSERT_FALSE(ai_language::ResolveStoredLanguage("zh", true, nullptr));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_valid_language_accepts_zh_en);
    RUN_TEST(test_valid_language_rejects_others);
    RUN_TEST(test_resolve_stored_valid);
    RUN_TEST(test_resolve_missing_falls_back_default);
    RUN_TEST(test_resolve_invalid_falls_back_default);
    RUN_TEST(test_resolve_null_out_rejected);
    return UNITY_END();
}
