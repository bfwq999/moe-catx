// 20261202_device-info-align 第二轮（device-reset）：回报先行帧载荷纯函数 host 单测。
#include <unity.h>

#include <cstring>
#include <string>

#include "reset_report_policy.h"

void setUp(void) {}
void tearDown(void) {}

void test_accepted_and_failed_shape(void) {
    const std::string ok = app::BuildFactoryResetResult(true);
    const std::string fail = app::BuildFactoryResetResult(false, "erase");
    TEST_ASSERT_EQUAL_STRING("{\"status\":\"accepted\"}", ok.c_str());
    TEST_ASSERT_NOT_NULL(strstr(fail.c_str(), "\"status\":\"failed\""));
    TEST_ASSERT_NOT_NULL(strstr(fail.c_str(), "\"reason\":\"erase\""));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_accepted_and_failed_shape);
    return UNITY_END();
}
