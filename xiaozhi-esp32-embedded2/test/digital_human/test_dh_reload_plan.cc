// test_dh_reload_plan.cc — V16 热替换决策纯逻辑 host 单测
// （specs/digital-human REQ-17.2/17.4，AC-30）。
//
// host 纯逻辑测试（PC gcc + Unity + CTest）：直接包含 dh_reload_plan.h（零 ESP 依赖）。
// 覆盖：加载失败必须回挂；恢复渲染一律 ResetBase；双失败才降级。
//
// 运行：ctest --test-dir <build> -R dh_reload_plan --output-on-failure

#include "unity.h"

#include "dh_reload_plan.h"

// ── 回挂判定 ────────────────────────────────────────────────────────
static void should_remount_only_on_load_failure(void) {
    TEST_ASSERT_FALSE(dh_reload_should_remount(true));
    TEST_ASSERT_TRUE(dh_reload_should_remount(false));
}

// ── 三分支结果决策 ──────────────────────────────────────────────────
static void after_load_new_ok_restores_and_resets(void) {
    bool degraded = true, reset = false;
    dh_reload_after_load(true, false, &degraded, &reset);  // 新主题成功：remount_ok 忽略
    TEST_ASSERT_FALSE(degraded);
    TEST_ASSERT_TRUE(reset);
}

static void after_load_new_fail_remount_ok_restores(void) {
    bool degraded = true, reset = false;
    dh_reload_after_load(false, true, &degraded, &reset);  // 失败但回挂成功：不降级
    TEST_ASSERT_FALSE(degraded);
    TEST_ASSERT_TRUE(reset);
}

static void after_load_both_fail_degrades_without_reset(void) {
    bool degraded = false, reset = true;
    dh_reload_after_load(false, false, &degraded, &reset);  // 双失败：降级
    TEST_ASSERT_TRUE(degraded);
    TEST_ASSERT_FALSE(reset);
}

static void after_load_null_out_safe(void) {
    dh_reload_after_load(false, false, nullptr, nullptr);  // 不崩
}

// Unity 生命周期桩（vanilla Unity 要求定义）。
void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(should_remount_only_on_load_failure);
    RUN_TEST(after_load_new_ok_restores_and_resets);
    RUN_TEST(after_load_new_fail_remount_ok_restores);
    RUN_TEST(after_load_both_fail_degrades_without_reset);
    RUN_TEST(after_load_null_out_safe);
    return UNITY_END();
}
