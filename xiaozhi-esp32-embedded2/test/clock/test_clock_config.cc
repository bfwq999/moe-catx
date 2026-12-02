// 时钟表盘配置纯逻辑单元测试（20261126_clock-device-config）。
//
// 覆盖：包 id 字符集校验（合法/空串/null/超长/注入字符）、24h 制式参数校验、
// FormatClock 12 小时制输出（上下午边界/零点正午/去前导零/占位串不变/缓冲不足）。

#include <string>

#include "clock_config.h"
#include "clock_text.h"
#include "unity.h"

using app::clock::ClockPackageIdValid;
using app::clock::ClockUse24hValueValid;

// —— 包 id 字符集校验 ——

void cfg01_package_id_valid(void) {
    TEST_ASSERT_TRUE(ClockPackageIdValid("cat-minimal"));
    TEST_ASSERT_TRUE(ClockPackageIdValid("cat_week_7d"));
    TEST_ASSERT_TRUE(ClockPackageIdValid("CatWeek7D"));
    TEST_ASSERT_TRUE(ClockPackageIdValid("monday"));   // 旧清单形态主题 id 同样合法
}

void cfg02_package_id_invalid(void) {
    TEST_ASSERT_FALSE(ClockPackageIdValid(nullptr));
    TEST_ASSERT_FALSE(ClockPackageIdValid(""));               // 空 = 未绑定，非合法写入值
    TEST_ASSERT_FALSE(ClockPackageIdValid("cat minimal"));    // 空格
    TEST_ASSERT_FALSE(ClockPackageIdValid("cat\";DROP"));     // 注入字符（引号/分号）
    TEST_ASSERT_FALSE(ClockPackageIdValid("主题包"));          // 非 ASCII
    TEST_ASSERT_FALSE(ClockPackageIdValid("cat\nminimal"));   // 控制字符
}

void cfg03_package_id_length_bound(void) {
    // 恰好 64 字符合法
    std::string ok64(64, 'a');
    TEST_ASSERT_TRUE(ClockPackageIdValid(ok64.c_str()));
    // 65 字符越界
    std::string too_long(65, 'a');
    TEST_ASSERT_FALSE(ClockPackageIdValid(too_long.c_str()));
}

// —— 24h 制式参数校验 ——

void cfg04_use24h_value_valid(void) {
    TEST_ASSERT_TRUE(ClockUse24hValueValid(0));
    TEST_ASSERT_TRUE(ClockUse24hValueValid(1));
    TEST_ASSERT_FALSE(ClockUse24hValueValid(2));
    TEST_ASSERT_FALSE(ClockUse24hValueValid(-1));
}

// —— FormatClock 12 小时制（20261126_clock-device-config）——

void cfg05_format_clock_24h_default(void) {
    char t[16];
    char d[16];
    // 缺省参数保持 24h（既有调用与用例零回归）
    TEST_ASSERT_TRUE(app::clock::FormatClock(13, 5, 11, 26, true, t, sizeof(t), d, sizeof(d)));
    TEST_ASSERT_EQUAL_STRING("13:05", t);
}

void cfg06_format_clock_12h_am_pm(void) {
    char t[16];
    char d[16];
    // 上午：0 点 = 12 上午；去前导零
    TEST_ASSERT_TRUE(app::clock::FormatClock(0, 5, 11, 26, true, t, sizeof(t), d, sizeof(d), false));
    TEST_ASSERT_EQUAL_STRING("上午 12:05", t);
    TEST_ASSERT_TRUE(app::clock::FormatClock(9, 7, 11, 26, true, t, sizeof(t), d, sizeof(d), false));
    TEST_ASSERT_EQUAL_STRING("上午 9:07", t);
    // 下午：12 点 = 12 下午；23 点 = 下午 11
    TEST_ASSERT_TRUE(app::clock::FormatClock(12, 0, 11, 26, true, t, sizeof(t), d, sizeof(d), false));
    TEST_ASSERT_EQUAL_STRING("下午 12:00", t);
    TEST_ASSERT_TRUE(app::clock::FormatClock(23, 59, 11, 26, true, t, sizeof(t), d, sizeof(d), false));
    TEST_ASSERT_EQUAL_STRING("下午 11:59", t);
}

void cfg07_format_clock_12h_placeholder_and_caps(void) {
    char t[16];
    char d[16];
    // 未校时占位串不受制式影响（布局不得跳动）
    TEST_ASSERT_TRUE(app::clock::FormatClock(13, 5, 11, 26, false, t, sizeof(t), d, sizeof(d), false));
    TEST_ASSERT_EQUAL_STRING("--:--", t);
    // 缓冲不足拒绝（"上午 12:34" UTF-8 需 13 字节含 NUL）
    TEST_ASSERT_FALSE(app::clock::FormatClock(0, 34, 11, 26, true, t, 12, d, sizeof(d), false));
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(cfg01_package_id_valid);
    RUN_TEST(cfg02_package_id_invalid);
    RUN_TEST(cfg03_package_id_length_bound);
    RUN_TEST(cfg04_use24h_value_valid);
    RUN_TEST(cfg05_format_clock_24h_default);
    RUN_TEST(cfg06_format_clock_12h_am_pm);
    RUN_TEST(cfg07_format_clock_12h_placeholder_and_caps);
    return UNITY_END();
}
