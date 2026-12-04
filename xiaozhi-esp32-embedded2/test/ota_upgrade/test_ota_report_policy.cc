// 20261202_device-info-align 第二轮（ota F-7）：维护帧载荷纯函数 host 单测。
#include <unity.h>

#include <string>
#include <cstring>

#include "ota_report_policy.h"

void setUp(void) {}
void tearDown(void) {}

void test_trigger_result_shape(void) {
    const std::string ok = app::BuildOtaTriggerResult(true);
    const std::string busy = app::BuildOtaTriggerResult(false, "busy");
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"accepted\"}", ok.c_str());
    TEST_ASSERT_NOT_NULL(strstr(busy.c_str(), "\"status\":\"rejected\""));
    TEST_ASSERT_NOT_NULL(strstr(busy.c_str(), "\"reason\":\"busy\""));
}

void test_progress_guards(void) {
    TEST_ASSERT_EQUAL_STRING("{\"stage\":\"downloading\",\"progress\":40}",
                             app::BuildOtaProgress("downloading", 40).c_str());
    TEST_ASSERT_TRUE(app::BuildOtaProgress("bad", 40).empty());
    TEST_ASSERT_TRUE(app::BuildOtaProgress("writing", 101).empty());
}

void test_result_and_version(void) {
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"no_update\"}", app::BuildOtaResult("no_update").c_str());
    TEST_ASSERT_TRUE(app::BuildOtaResult("bad").empty());
    TEST_ASSERT_TRUE(app::IsHigherVersion("1.2.0", "1.1.9"));
    TEST_ASSERT_FALSE(app::IsHigherVersion("1.1.9", "1.2.0"));
    TEST_ASSERT_FALSE(app::IsHigherVersion("1.2.0", "1.2.0"));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_trigger_result_shape);
    RUN_TEST(test_progress_guards);
    RUN_TEST(test_result_and_version);
    return UNITY_END();
}
