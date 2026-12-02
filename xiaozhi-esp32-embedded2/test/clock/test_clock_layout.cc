// 布局解析单元测试（20261027_rebuild-clock-theme，T-2：UT-8~UT-10；T-16：UT-49、UT-50）
//
// DEC-9：布局退化为顶层单对象（time / date / weekday / tint），不再有 days[7] 数组。

#include <stdio.h>
#include <string>

#include "clock_layout.h"
#include "clock_text.h"
#include "unity.h"

using app::clock::DayLayout;
using app::clock::ParseLayout;

namespace {

// 生成顶层布局 JSON（与打包器 build_layout_json 的产物形态一致）；
// with_grid=false 省略 tint.grid，with_weekday=false 省略 weekday 盒。
std::string MakeLayout(bool with_grid, bool with_weekday = true) {
    static const char* kGrid =
        ",\"grid\":[[[0,0,0],[51,0,0],[102,0,0],[153,0,0],[204,0,0],[255,0,0]],"
        "[[0,0,0],[51,0,0],[102,0,0],[153,0,0],[204,0,0],[255,0,0]],"
        "[[0,0,0],[51,0,0],[102,0,0],[153,0,0],[204,0,0],[255,0,0]],"
        "[[0,0,0],[51,0,0],[102,0,0],[153,0,0],[204,0,0],[255,0,0]]]";
    std::string s = "{\"version\":1,\"design\":360,"
                    "\"time\":{\"x\":20,\"y\":40,\"w\":200,\"h\":80,\"size\":64,\"adv\":40,"
                    "\"adv_colon\":22,\"color\":[10,20,30]},"
                    "\"date\":{\"x\":30,\"y\":140,\"w\":160,\"h\":40,\"size\":32,\"adv\":20,"
                    "\"adv_colon\":12,\"color\":[11,21,31]},";
    if (with_weekday) {
        s += "\"weekday\":{\"x\":30,\"y\":190,\"w\":160,\"h\":40,\"size\":32,\"adv\":20,"
             "\"adv_colon\":12,\"color\":[12,22,32]},";
    }
    s += "\"tint\":{\"x0\":0,\"y0\":0,\"x1\":200,\"y1\":80";
    s += with_grid ? kGrid : "";
    s += "}}";
    return s;
}

}  // namespace

// UT-8：解析顶层三区，坐标 / 字号 / 步进与夹具一致
void ut8_parse_day(void) {
    const std::string json = MakeLayout(true);
    DayLayout lay;
    TEST_ASSERT_TRUE(ParseLayout(json.c_str(), &lay));
    TEST_ASSERT_EQUAL_INT(20, lay.time.x);
    TEST_ASSERT_EQUAL_INT(40, lay.time.y);
    TEST_ASSERT_EQUAL_INT(64, lay.time.size);
    TEST_ASSERT_EQUAL_INT(22, lay.time.adv_colon);
    TEST_ASSERT_EQUAL_INT(30, lay.date.x);
    TEST_ASSERT_EQUAL_INT(140, lay.date.y);
    TEST_ASSERT_EQUAL_INT(12, lay.date.adv_colon);
    TEST_ASSERT_TRUE(lay.time.tint.has_grid);
}

// UT-9：缺必需键 `time` ⇒ 判失败（容器不可用）
void ut9_missing_time(void) {
    const std::string json = "{\"version\":1,\"design\":360,\"date\":{\"x\":0,\"y\":0,\"w\":1,"
                             "\"h\":1,\"size\":8,\"adv\":4,\"adv_colon\":2,\"color\":[1,1,1]}}";
    DayLayout lay;
    TEST_ASSERT_FALSE(ParseLayout(json.c_str(), &lay));
}

// UT-10：缺取样表 ⇒ 不判失败，回退兜底纯色（has_grid=false）
void ut10_no_grid_fallback(void) {
    const std::string json = MakeLayout(false);
    DayLayout lay;
    TEST_ASSERT_TRUE(ParseLayout(json.c_str(), &lay));
    TEST_ASSERT_FALSE(lay.time.tint.has_grid);
    TEST_ASSERT_EQUAL_INT(10, lay.time.color[0]);   // 兜底纯色仍在
}

// UT-49：weekday 盒存在 ⇒ 按给定坐标解析，不落到日期行下方
void ut49_weekday_box(void) {
    const std::string json = MakeLayout(true, true);
    DayLayout lay;
    TEST_ASSERT_TRUE(ParseLayout(json.c_str(), &lay));
    TEST_ASSERT_EQUAL_INT(190, lay.weekday.y);
    TEST_ASSERT_EQUAL_INT(160, lay.weekday.w);
    TEST_ASSERT_EQUAL_INT(12, lay.weekday.color[0]);
    TEST_ASSERT_TRUE(lay.weekday.tint.has_grid);   // 渐变取样区三区共用
}

// UT-50：缺 weekday 盒 ⇒ 不判失败，落到日期行正下方且同宽同字号
void ut50_weekday_fallback(void) {
    const std::string json = MakeLayout(true, false);
    DayLayout lay;
    TEST_ASSERT_TRUE(ParseLayout(json.c_str(), &lay));
    TEST_ASSERT_EQUAL_INT(lay.date.x, lay.weekday.x);
    TEST_ASSERT_EQUAL_INT(lay.date.y + lay.date.h, lay.weekday.y);
    TEST_ASSERT_EQUAL_INT(lay.date.w, lay.weekday.w);
    TEST_ASSERT_EQUAL_INT(lay.date.size, lay.weekday.size);
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut8_parse_day);
    RUN_TEST(ut9_missing_time);
    RUN_TEST(ut10_no_grid_fallback);
    RUN_TEST(ut49_weekday_box);
    RUN_TEST(ut50_weekday_fallback);
    return UNITY_END();
}
