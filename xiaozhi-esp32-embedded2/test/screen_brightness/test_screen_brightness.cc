// test_screen_brightness.cc — screen-brightness host 单测（20261106_split-device-settings，T-1）。
// 覆盖对象：main/screen_brightness/ 纯逻辑（零 ESP 依赖）。
// 装配同构：生产装配点与 IP-1 集成测试复用同一份 BrightnessSetting / IsValidBrightness。

#include <unity.h>
#include "screen_brightness.h"

void setUp(void) {}
void tearDown(void) {}

static void test_AC1_apply_legal_and_reject_out_of_range() {
    screen_brightness::BrightnessSetting s;
    TEST_ASSERT_TRUE(s.is_default());
    TEST_ASSERT_TRUE(s.Apply(30));
    TEST_ASSERT_EQUAL_INT32(30, s.value());
    TEST_ASSERT_FALSE(s.is_default());
    // 越界拒绝且旧值不变。
    TEST_ASSERT_FALSE(s.Apply(-1));
    TEST_ASSERT_FALSE(s.Apply(101));
    TEST_ASSERT_EQUAL_INT32(30, s.value());
}

static void test_AC2_default_and_fallback_on_missing_key() {
    screen_brightness::BrightnessSetting s;
    // 未写过任何值 → 默认 100（非 0 冒充），并显式标注默认态。
    TEST_ASSERT_EQUAL_INT32(100, s.value());
    TEST_ASSERT_TRUE(s.is_default());
    // 键缺失恢复 → 回落默认且保持默认态。
    s.Restore(0, false);
    TEST_ASSERT_EQUAL_INT32(100, s.value());
    TEST_ASSERT_TRUE(s.is_default());
    // 合法存储值 → 原样恢复，退出默认态。
    s.Restore(42, true);
    TEST_ASSERT_EQUAL_INT32(42, s.value());
    TEST_ASSERT_FALSE(s.is_default());
}

static void test_AC3_restore_after_reboot_and_key_unique() {
    screen_brightness::BrightnessSetting s;
    TEST_ASSERT_TRUE(s.Apply(80));
    screen_brightness::BrightnessSetting s2;   // 模拟重启后新装配
    s2.Restore(80, true);
    TEST_ASSERT_EQUAL_INT32(80, s2.value());
    // 本组件键唯一：screen_brightness。
    TEST_ASSERT_EQUAL_STRING("brightness", screen_brightness::kBrightnessKey);
}

static void test_AC3_invalid_stored_value_falls_back_default() {
    screen_brightness::BrightnessSetting s;
    s.Restore(250, true);   // 存储值非法 → 回落默认、不产生越界真值
    TEST_ASSERT_EQUAL_INT32(100, s.value());
    TEST_ASSERT_TRUE(s.is_default());
}

static void test_AC4_last_write_wins_no_intermediate() {
    screen_brightness::BrightnessSetting s;
    TEST_ASSERT_TRUE(s.Apply(30));
    TEST_ASSERT_TRUE(s.Apply(80));
    TEST_ASSERT_EQUAL_INT32(80, s.value());
    // 失败写入后紧接成功写入 ⇒ 只保留成功值。
    TEST_ASSERT_FALSE(s.Apply(999));
    TEST_ASSERT_TRUE(s.Apply(55));
    TEST_ASSERT_EQUAL_INT32(55, s.value());
}

static void test_AC5_value_chain_independent_of_hardware() {
    // 板级百分比背光本期不做（AC-5 部分不做）：数值链路不依赖任何硬件对象即可完整读写。
    screen_brightness::BrightnessSetting s;
    TEST_ASSERT_TRUE(s.Apply(77));
    TEST_ASSERT_EQUAL_INT32(77, s.value());
    TEST_ASSERT_EQUAL_INT32(0, screen_brightness::kMinBrightness);
    TEST_ASSERT_EQUAL_INT32(100, screen_brightness::kMaxBrightness);
}

static void test_AC6_single_key_no_unified_settings() {
    // 键集合唯一：本模块只暴露一个专属键常量，不引入统一设置对象。
    TEST_ASSERT_EQUAL_STRING("brightness", screen_brightness::kBrightnessKey);
    TEST_ASSERT_TRUE(screen_brightness::IsValidBrightness(0));
    TEST_ASSERT_TRUE(screen_brightness::IsValidBrightness(100));
    TEST_ASSERT_FALSE(screen_brightness::IsValidBrightness(-1));
    TEST_ASSERT_FALSE(screen_brightness::IsValidBrightness(101));
}

static void test_AC7_boundary_values_accepted() {
    screen_brightness::BrightnessSetting s;
    TEST_ASSERT_TRUE(s.Apply(0));
    TEST_ASSERT_EQUAL_INT32(0, s.value());
    TEST_ASSERT_TRUE(s.Apply(100));
    TEST_ASSERT_EQUAL_INT32(100, s.value());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_AC1_apply_legal_and_reject_out_of_range);
    RUN_TEST(test_AC2_default_and_fallback_on_missing_key);
    RUN_TEST(test_AC3_restore_after_reboot_and_key_unique);
    RUN_TEST(test_AC3_invalid_stored_value_falls_back_default);
    RUN_TEST(test_AC4_last_write_wins_no_intermediate);
    RUN_TEST(test_AC5_value_chain_independent_of_hardware);
    RUN_TEST(test_AC6_single_key_no_unified_settings);
    RUN_TEST(test_AC7_boundary_values_accepted);
    return UNITY_END();
}
