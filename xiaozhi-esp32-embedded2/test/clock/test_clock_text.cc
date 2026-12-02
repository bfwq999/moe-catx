// 文本格式与渐变取色单元测试（20261027_rebuild-clock-theme，T-4：UT-14~UT-18）

#include <stdio.h>
#include <string.h>

#include "clock_text.h"
#include "unity.h"

using app::clock::FormatClock;
using app::clock::kPlaceholderDate;
using app::clock::kPlaceholderTime;
using app::clock::Tint;
using app::clock::TintColor;

// UT-14：已校时 ⇒ 24 小时制时分 + 月日
void ut14_format(void) {
    char t[16] = {0};
    char d[16] = {0};
    TEST_ASSERT_TRUE(FormatClock(14, 5, 10, 27, true, t, sizeof(t), d, sizeof(d)));
    TEST_ASSERT_EQUAL_STRING("14:05", t);
    TEST_ASSERT_EQUAL_STRING("10/27", d);
}

// UT-15：未校时 ⇒ 占位串，且与真实串等宽（布局不跳动）
void ut15_placeholder(void) {
    char tp[16] = {0};
    char dp[16] = {0};
    TEST_ASSERT_TRUE(FormatClock(0, 0, 0, 0, false, tp, sizeof(tp), dp, sizeof(dp)));
    TEST_ASSERT_EQUAL_STRING(kPlaceholderTime, tp);
    TEST_ASSERT_EQUAL_STRING(kPlaceholderDate, dp);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(strlen("14:05")), static_cast<int>(strlen(tp)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(strlen("10/27")), static_cast<int>(strlen(dp)));
}

// UT-16：跨日边界不出现 24:00
void ut16_rollover(void) {
    char t1[16] = {0};
    char d1[16] = {0};
    char t2[16] = {0};
    char d2[16] = {0};
    TEST_ASSERT_TRUE(FormatClock(23, 59, 12, 31, true, t1, sizeof(t1), d1, sizeof(d1)));
    TEST_ASSERT_TRUE(FormatClock(0, 0, 1, 1, true, t2, sizeof(t2), d2, sizeof(d2)));
    TEST_ASSERT_EQUAL_STRING("23:59", t1);
    TEST_ASSERT_EQUAL_STRING("00:00", t2);
}

// UT-17：渐变两端取到取样表两端值
void ut17_endpoints(void) {
    Tint tint;
    tint.x0 = 0;
    tint.y0 = 0;
    tint.x1 = 100;
    tint.y1 = 100;
    tint.has_grid = true;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 6; ++c) {
            tint.grid[r][c][0] = 0;
            tint.grid[r][c][1] = 0;
            tint.grid[r][c][2] = 0;
        }
    }
    tint.grid[3][5][0] = 255;   // 右下角（最后一行最后一列）为白色
    tint.grid[3][5][1] = 255;
    tint.grid[3][5][2] = 255;

    uint8_t c0[3] = {1, 1, 1};
    TintColor(tint, 0, 0, c0);
    TEST_ASSERT_EQUAL_INT(0, c0[0]);
    TEST_ASSERT_EQUAL_INT(0, c0[2]);

    uint8_t c1[3] = {0, 0, 0};
    TintColor(tint, 100, 100, c1);
    TEST_ASSERT_EQUAL_INT(255, c1[0]);
    TEST_ASSERT_EQUAL_INT(255, c1[2]);
}

// UT-18：中点落在两端之间，且相邻像素色差不超过取样表相邻取样点色差（无断层）
void ut18_no_banding(void) {
    Tint tint;
    tint.x0 = 0;
    tint.y0 = 0;
    tint.x1 = 120;
    tint.y1 = 60;
    tint.has_grid = true;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 6; ++c) {
            tint.grid[r][c][0] = static_cast<uint8_t>(c * 51);   // 0,51,102,153,204,255
            tint.grid[r][c][1] = 0;
            tint.grid[r][c][2] = 0;
        }
    }
    uint8_t a[3] = {0, 0, 0};
    uint8_t b[3] = {0, 0, 0};
    TintColor(tint, 60, 30, a);
    TintColor(tint, 61, 30, b);
    TEST_ASSERT_TRUE(a[0] > 80 && a[0] < 175);          // 中点落在两端之间
    const int diff = b[0] > a[0] ? (b[0] - a[0]) : (a[0] - b[0]);
    TEST_ASSERT_TRUE(diff <= 51);                       // 不超过相邻取样点色差
}

// UT-19：时间行盒内居中落笔（缺陷驱动：旧实现按盒左缘落笔，矢量字实排宽 < 设计盒宽
// 导致「13:28」整体左偏 ~30px——saturday 主题盒 [52,258]、实测宽 ~190 ⇒ 应落 86 而非 52）
void ut19_centered_origin(void) {
    // 窄文本在设计盒内居中：52 + (258-190)/2 = 86（旧实现错误地返回 52）
    TEST_ASSERT_EQUAL_INT(86, app::clock::CenteredOriginX(52, 258, 190));
    // 盒贴画布左缘：0 + (100-40)/2 = 30
    TEST_ASSERT_EQUAL_INT(30, app::clock::CenteredOriginX(0, 100, 40));
    // 文本宽未知（字体未就绪传 -1）⇒ 退回盒左缘（与旧行为一致，不臆测宽度）
    TEST_ASSERT_EQUAL_INT(52, app::clock::CenteredOriginX(52, 258, -1));
    // 盒宽非法 ⇒ 退回盒左缘
    TEST_ASSERT_EQUAL_INT(52, app::clock::CenteredOriginX(52, 0, 190));
    // 文本比盒宽：起点钳到 0，不出现负坐标
    TEST_ASSERT_EQUAL_INT(0, app::clock::CenteredOriginX(5, 4, 30));
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut14_format);
    RUN_TEST(ut15_placeholder);
    RUN_TEST(ut16_rollover);
    RUN_TEST(ut17_endpoints);
    RUN_TEST(ut18_no_banding);
    RUN_TEST(ut19_centered_origin);
    return UNITY_END();
}
