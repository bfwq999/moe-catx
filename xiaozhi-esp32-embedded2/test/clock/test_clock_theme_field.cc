// 更新动作判定单元测试（20261027_rebuild-clock-theme，T-6：UT-26~UT-28）

#include "clock_theme_field.h"
#include "unity.h"

using app::clock::ClockThemeActionIsUpdate;
using app::clock::kClockThemeAction;

// UT-26：约定的更新动作名 ⇒ true
void ut26_update_action(void) {
    TEST_ASSERT_TRUE(ClockThemeActionIsUpdate(kClockThemeAction));
}

// UT-27：大小写变体 ⇒ true；空串 ⇒ false（归属既有数字人通道，避免双触发）
void ut27_case_insensitive(void) {
    TEST_ASSERT_TRUE(ClockThemeActionIsUpdate("UPDATE_CLOCK_THEME"));
    TEST_ASSERT_TRUE(ClockThemeActionIsUpdate("Update_Clock_Theme"));
    TEST_ASSERT_FALSE(ClockThemeActionIsUpdate(""));
}

// UT-28：非本组件动作名 ⇒ false（未知动作忽略）
void ut28_unknown_action(void) {
    TEST_ASSERT_FALSE(ClockThemeActionIsUpdate("update_emote"));
    TEST_ASSERT_FALSE(ClockThemeActionIsUpdate("update_xiaozhi"));
    TEST_ASSERT_FALSE(ClockThemeActionIsUpdate("update_clock_theme2"));
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut26_update_action);
    RUN_TEST(ut27_case_insensitive);
    RUN_TEST(ut28_unknown_action);
    return UNITY_END();
}
