// 星期文本推导与视口偏移单元测试
// （20261027_rebuild-clock-theme，T-3：UT-11~UT-13、UT-35、UT-36；
//  20261027_clock-theme-day-independent，T-16：UT-11~UT-13 改为星期**文本**推导）

#include <string.h>

#include "clock_text.h"
#include "clock_viewport.h"
#include "unity.h"

using app::clock::DayIndex;
using app::clock::DayIndexFromWday;
using app::clock::FormatWeekday;
using app::clock::kMinValidTime;
using app::clock::TimeSynced;
using app::clock::ViewportOffset;
using app::clock::ViewportSpan;
using app::clock::CircleEffectiveOf;

namespace {

// UTF-8 字符数（非连续字节即一个新字符），用于断言占位串与真实串**等宽**
size_t Utf8Chars(const char* s) {
    size_t n = 0;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p != '\0'; ++p) {
        if ((*p & 0xC0) != 0x80) {
            ++n;
        }
    }
    return n;
}

}  // namespace

// UT-11：周三（tm_wday=3）⇒ 星期文本「周三」
void ut11_wed(void) {
    char buf[16] = {0};
    TEST_ASSERT_TRUE(FormatWeekday(3, true, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("周三", buf);
}

// UT-11b：周三（tm_wday=3）⇒ 星期下标 2（周一=0 序）
void ut11b_wed_index(void) {
    TEST_ASSERT_EQUAL_INT(2, DayIndexFromWday(3));
}

// UT-12：周日（tm_wday=0）⇒ 星期文本「周日」
void ut12_sunday(void) {
    char buf[16] = {0};
    TEST_ASSERT_TRUE(FormatWeekday(0, true, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING("周日", buf);
}

// UT-12b：周日（tm_wday=0）⇒ 星期下标 6
void ut12b_sunday_index(void) {
    TEST_ASSERT_EQUAL_INT(6, DayIndexFromWday(0));
}

// UT-13：未校时 ⇒ 星期行取等宽占位串（不臆造星期，布局不跳动）
void ut13_unsynced(void) {
    char real[16] = {0};
    char ph[16] = {0};
    TEST_ASSERT_FALSE(TimeSynced(kMinValidTime - 1));
    TEST_ASSERT_TRUE(FormatWeekday(3, true, real, sizeof(real)));
    TEST_ASSERT_TRUE(FormatWeekday(3, false, ph, sizeof(ph)));
    TEST_ASSERT_EQUAL_STRING("--", ph);
    TEST_ASSERT_EQUAL_size_t(Utf8Chars(real), Utf8Chars(ph));   // 等宽
    TEST_ASSERT_EQUAL_INT(0, DayIndex(3, kMinValidTime - 1));   // 未校时不按星期取板
    TEST_ASSERT_EQUAL_INT(2, DayIndex(3, kMinValidTime));
}

// UT-35：面板等于基准 ⇒ 偏移 0
void ut35_same_size(void) {
    TEST_ASSERT_EQUAL_INT(0, ViewportOffset(360, 360));
    TEST_ASSERT_EQUAL_INT(360, ViewportSpan(360, 360));
}

// UT-36：面板大于基准 ⇒ 居中留边；缩放恒为 1（不拉伸）
void ut36_letterbox(void) {
    TEST_ASSERT_EQUAL_INT(53, ViewportOffset(466, 360));
    TEST_ASSERT_EQUAL_INT(360, ViewportSpan(466, 360));   // 取基准全长 ⇒ 不缩放
}

// UT-37（AC-19 / D-CHA-01）：设计基准 360 ⇒ 圆形有效区内接圆 中心(180,180) 半径 180
void ut37_circle_effective_360(void) {
    const auto c = CircleEffectiveOf(360);
    TEST_ASSERT_EQUAL_INT(180, c.cx);
    TEST_ASSERT_EQUAL_INT(180, c.cy);
    TEST_ASSERT_EQUAL_INT(180, c.r);
}

// UT-38：设计基准 720 ⇒ 内接圆缩放翻倍；圆心对齐面板中心
void ut38_circle_effective_720(void) {
    const auto c = CircleEffectiveOf(720);
    TEST_ASSERT_EQUAL_INT(360, c.cx);
    TEST_ASSERT_EQUAL_INT(360, c.cy);
    TEST_ASSERT_EQUAL_INT(360, c.r);
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut11_wed);
    RUN_TEST(ut11b_wed_index);
    RUN_TEST(ut12_sunday);
    RUN_TEST(ut12b_sunday_index);
    RUN_TEST(ut13_unsynced);
    RUN_TEST(ut35_same_size);
    RUN_TEST(ut36_letterbox);
    RUN_TEST(ut37_circle_effective_360);
    RUN_TEST(ut38_circle_effective_720);
    return UNITY_END();
}
