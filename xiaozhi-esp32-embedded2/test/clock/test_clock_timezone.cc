// 设备时区设置纯逻辑单元测试（20261114_device-timezone，T56：AC-30/AC-33 TZ 构造段）。
//
// 覆盖：动作判定（大小写/空串/未知）、范围校验边界、TZ 串构造全例
// （+480⇒UTC-8、-300⇒UTC+5、+330⇒UTC-5:30、0⇒UTC0、±86400 边界、含分钟非整除）、
// 下行帧 offset 整数提取（空格变体/负值/缺字段/非整数/键前缀防误命中）。

#include "clock_timezone.h"
#include "unity.h"

using app::clock::ClockTimezoneActionIsSet;
using app::clock::ClockTimezoneBuildTzString;
using app::clock::ClockTimezoneOffsetFieldExtract;
using app::clock::ClockTimezoneOffsetIsValid;
using app::clock::kDeviceSetTimezoneAction;

// —— 动作判定 ——

void ac30_tz01_action_match(void) {
    TEST_ASSERT_TRUE(ClockTimezoneActionIsSet(kDeviceSetTimezoneAction));
    TEST_ASSERT_TRUE(ClockTimezoneActionIsSet("SELF.DEVICE.SET_TIMEZONE"));
}

void ac30_tz02_action_reject(void) {
    TEST_ASSERT_FALSE(ClockTimezoneActionIsSet(nullptr));
    TEST_ASSERT_FALSE(ClockTimezoneActionIsSet(""));                    // 空 action 归数字人通道
    TEST_ASSERT_FALSE(ClockTimezoneActionIsSet("update_clock_theme"));  // 与时钟主题互不误判
    TEST_ASSERT_FALSE(ClockTimezoneActionIsSet("update_sleep_theme"));
    TEST_ASSERT_FALSE(ClockTimezoneActionIsSet("self.device.set_timezone2"));
}

// —— 范围校验 ——

void ac33_tz03_offset_valid(void) {
    TEST_ASSERT_TRUE(ClockTimezoneOffsetIsValid(480));
    TEST_ASSERT_TRUE(ClockTimezoneOffsetIsValid(-300));
    TEST_ASSERT_TRUE(ClockTimezoneOffsetIsValid(0));
    TEST_ASSERT_TRUE(ClockTimezoneOffsetIsValid(86400));    // 上边界
    TEST_ASSERT_TRUE(ClockTimezoneOffsetIsValid(-86400));   // 下边界
}

void ac33_tz04_offset_invalid(void) {
    TEST_ASSERT_FALSE(ClockTimezoneOffsetIsValid(86401));
    TEST_ASSERT_FALSE(ClockTimezoneOffsetIsValid(-86401));
    TEST_ASSERT_FALSE(ClockTimezoneOffsetIsValid(90000));
}

// —— TZ 串构造（AC-30 映射全例）——

void ac30_tz05_tz_string_positive(void) {
    char buf[16];
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(480, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC-8", buf);       // +480 ⇒ UTC-8（POSIX 取反）
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(330, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC-5:30", buf);    // +330 ⇒ UTC-5:30（分钟非整除）
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(60, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC-1", buf);
}

void ac30_tz06_tz_string_negative(void) {
    char buf[16];
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(-300, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC+5", buf);       // -300 ⇒ UTC+5
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(-480, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC+8", buf);
}

void ac30_tz07_tz_string_zero_and_bounds(void) {
    char buf[16];
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(0, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC0", buf);
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(86400, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC-1440", buf);    // 上边界（1440 分钟 = 整天）
    TEST_ASSERT_TRUE(ClockTimezoneBuildTzString(-86400, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("UTC+1440", buf);
}

void ac33_tz08_tz_string_rejects_invalid(void) {
    char buf[16];
    TEST_ASSERT_FALSE(ClockTimezoneBuildTzString(86401, buf, sizeof(buf)));   // 越界 ⇒ 拒绝（AC-33）
    TEST_ASSERT_FALSE(ClockTimezoneBuildTzString(-90000, buf, sizeof(buf)));
    TEST_ASSERT_FALSE(ClockTimezoneBuildTzString(480, nullptr, sizeof(buf))); // 空输出缓冲
    TEST_ASSERT_FALSE(ClockTimezoneBuildTzString(480, buf, 0));
}

// —— 下行帧整数提取 ——

void ac30_tz09_field_extract_basic(void) {
    int offset = 0;
    // 服务端 json.dumps 默认输出带空格（"key": value），须容忍（xiaozhi_theme_field.h 教训）
    TEST_ASSERT_TRUE(ClockTimezoneOffsetFieldExtract("{\"type\": \"xiaozhi\", \"action\": \"self.device.set_timezone\", \"timezone_offset\": 480}", &offset));
    TEST_ASSERT_EQUAL_INT(480, offset);
    TEST_ASSERT_TRUE(ClockTimezoneOffsetFieldExtract("{\"timezone_offset\":-300}", &offset));
    TEST_ASSERT_EQUAL_INT(-300, offset);
    TEST_ASSERT_TRUE(ClockTimezoneOffsetFieldExtract("{\"timezone_offset\" : 0}", &offset));
    TEST_ASSERT_EQUAL_INT(0, offset);
}

void ac33_tz10_field_extract_reject(void) {
    int offset = 0;
    TEST_ASSERT_FALSE(ClockTimezoneOffsetFieldExtract("{\"type\":\"xiaozhi\"}", &offset));            // 缺字段
    TEST_ASSERT_FALSE(ClockTimezoneOffsetFieldExtract("{\"timezone_offset\": \"480\"}", &offset));    // 非整数字面量
    TEST_ASSERT_FALSE(ClockTimezoneOffsetFieldExtract("{\"timezone_offset\":}", &offset));            // 冒号后无值
    TEST_ASSERT_FALSE(ClockTimezoneOffsetFieldExtract(nullptr, &offset));
}

void ac30_tz11_field_extract_prefix_guard(void) {
    int offset = 0;
    // 键前缀误命中防护：更长的键名不应命中（带引号整串匹配）
    TEST_ASSERT_FALSE(ClockTimezoneOffsetFieldExtract("{\"mytimezone_offset\": 480}", &offset));
    TEST_ASSERT_FALSE(ClockTimezoneOffsetFieldExtract("{\"timezone_offset_extra\": 480}", &offset));
    // 两个键都存在时取第一个（服务端帧形状固定，防御性取值）
    TEST_ASSERT_TRUE(ClockTimezoneOffsetFieldExtract("{\"timezone_offset\": 60, \"other\": 1}", &offset));
    TEST_ASSERT_EQUAL_INT(60, offset);
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ac30_tz01_action_match);
    RUN_TEST(ac30_tz02_action_reject);
    RUN_TEST(ac33_tz03_offset_valid);
    RUN_TEST(ac33_tz04_offset_invalid);
    RUN_TEST(ac30_tz05_tz_string_positive);
    RUN_TEST(ac30_tz06_tz_string_negative);
    RUN_TEST(ac30_tz07_tz_string_zero_and_bounds);
    RUN_TEST(ac33_tz08_tz_string_rejects_invalid);
    RUN_TEST(ac30_tz09_field_extract_basic);
    RUN_TEST(ac33_tz10_field_extract_reject);
    RUN_TEST(ac30_tz11_field_extract_prefix_guard);
    return UNITY_END();
}
