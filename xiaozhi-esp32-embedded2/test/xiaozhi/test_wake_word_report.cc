// test/xiaozhi — 唤醒上报文本解析（main/xiaozhi/include/wake_word_display.h）。
//
// 20261203_wakeword-match-source（AC-34 / IP-31 断言⑥）：上报文本与已装载模型
// 对齐——ResolveWakeReportText 持久化值优先、缺省回退默认词文本；既有拼音映射
// （WakeWordDisplayText）退居日志展示用途，其口径用例保留（test_wake_word_display.cc）。

#include "unity.h"
#include "wake_word_display.h"

#include <string>

void setUp(void) {}
void tearDown(void) {}

// 持久化值非空：原值直用（与已装载模型对齐，非默认词场景核心路径）
static void test_ac34_persisted_preferred(void) {
    TEST_ASSERT_EQUAL_STRING("嗨喵喵", app::ResolveWakeReportText("嗨喵喵").c_str());
    TEST_ASSERT_EQUAL_STRING("你好小智", app::ResolveWakeReportText("你好小智").c_str());
}

// 持久化值缺失（出厂未 OTA / NVS 为空）：回退默认词文本（与服务端清单默认词一致）
static void test_ac34_missing_persisted_falls_back_to_default(void) {
    TEST_ASSERT_EQUAL_STRING("你好小智", app::ResolveWakeReportText("").c_str());
}

// NVS 读取失败（err != ESP_OK）时调用方传入空串：同一回退口径
static void test_ac34_read_failure_same_as_empty(void) {
    const std::string persisted = "";  // application.cc 读失败分支的等价输入
    TEST_ASSERT_EQUAL_STRING(app::DefaultWakeWordText(),
                             app::ResolveWakeReportText(persisted).c_str());
}

// 解析产物恒命中服务端匹配集合真源口径（清单词文本集合非空且含默认词）
static void test_ac34_default_text_is_server_default(void) {
    TEST_ASSERT_EQUAL_STRING("你好小智", app::DefaultWakeWordText());
}

// 既有拼音映射口径保留（日志展示用途）：出厂词名 → 中文、未知词透传
static void test_display_mapping_unchanged(void) {
    TEST_ASSERT_EQUAL_STRING("你好小智", app::WakeWordDisplayText("Ni3Hao3Xiao3Zhi4").c_str());
    TEST_ASSERT_EQUAL_STRING("HiLeXin", app::WakeWordDisplayText("HiLeXin").c_str());
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ac34_persisted_preferred);
    RUN_TEST(test_ac34_missing_persisted_falls_back_to_default);
    RUN_TEST(test_ac34_read_failure_same_as_empty);
    RUN_TEST(test_ac34_default_text_is_server_default);
    RUN_TEST(test_display_mapping_unchanged);
    return UNITY_END();
}
