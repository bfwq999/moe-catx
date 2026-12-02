// 接收任务栈落域决策单元测试（缺陷驱动，2026-11-02 崩溃复盘）。
// 锁死红线：接收任务若在其同步回调里可能读 NVS/Flash，其栈必须落片内 DRAM——
// 关 cache 期间 PSRAM 不可访问，PSRAM 栈会命中 esp_task_stack_is_sane_cache_disabled()
// 断言并整机复位。

#include "receive_task_caps.h"
#include "unity.h"

// 编译期锁：flash-touching=true 必为片内（生产 tcp_receive 以同一判定做 static_assert）
static_assert(decide_receive_task_stack_domain(true) == ReceiveTaskStackDomain::kInternal,
              "同步读 flash 的接收任务栈必须片内");

// UT-1：会读 flash 的接收任务 → 片内（本次崩溃的直接根因，回归锁）
void ut1_flash_touching_receive_task_requires_internal(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReceiveTaskStackDomain::kInternal),
                          static_cast<int>(decide_receive_task_stack_domain(true)));
}

// UT-2：不读 flash 的接收任务 → 允许 SPIRAM（省片内取向不被误伤，保留既有能力）
void ut2_non_flash_receive_task_may_use_spiram(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReceiveTaskStackDomain::kSpiram),
                          static_cast<int>(decide_receive_task_stack_domain(false)));
}

// UT-3：判定对布尔输入完备且互斥——flash/非 flash 两路结果不同且只落在两种合法落域
void ut3_decision_exhaustive(void) {
    const ReceiveTaskStackDomain d_flash = decide_receive_task_stack_domain(true);
    const ReceiveTaskStackDomain d_noflash = decide_receive_task_stack_domain(false);
    TEST_ASSERT_TRUE(d_flash != d_noflash);
    TEST_ASSERT_TRUE(d_flash == ReceiveTaskStackDomain::kInternal ||
                     d_flash == ReceiveTaskStackDomain::kSpiram);
    TEST_ASSERT_TRUE(d_noflash == ReceiveTaskStackDomain::kInternal ||
                     d_noflash == ReceiveTaskStackDomain::kSpiram);
}

// 编译期锁：WithCaps 创建的接收任务必为 caps 版删除（生产 tcp/ssl 以同一判定做 static_assert）
static_assert(decide_receive_task_delete_api(true) == ReceiveTaskDeleteApi::kVTaskDeleteWithCaps,
              "WithCaps 任务必须 vTaskDeleteWithCaps");

// UT-4：WithCaps 创建的接收任务 → 必须 caps 版删除（2026-11-07 泄漏缺陷回归锁）
void ut4_withcaps_task_requires_caps_delete(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReceiveTaskDeleteApi::kVTaskDeleteWithCaps),
                          static_cast<int>(decide_receive_task_delete_api(true)));
}

// UT-5：普通动态创建的接收任务 → 普通删除（不误伤其它任务路径）
void ut5_plain_task_uses_plain_delete(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ReceiveTaskDeleteApi::kVTaskDelete),
                          static_cast<int>(decide_receive_task_delete_api(false)));
}

// UT-6：删除 API 决策对布尔输入完备且互斥
void ut6_delete_api_decision_exhaustive(void) {
    const ReceiveTaskDeleteApi a = decide_receive_task_delete_api(true);
    const ReceiveTaskDeleteApi b = decide_receive_task_delete_api(false);
    TEST_ASSERT_TRUE(a != b);
    TEST_ASSERT_TRUE(a == ReceiveTaskDeleteApi::kVTaskDelete ||
                     a == ReceiveTaskDeleteApi::kVTaskDeleteWithCaps);
    TEST_ASSERT_TRUE(b == ReceiveTaskDeleteApi::kVTaskDelete ||
                     b == ReceiveTaskDeleteApi::kVTaskDeleteWithCaps);
}

// 编译期锁：decide 函数返回值与常量同源（不写死数值，避免降栈/调栈时断言漂移；
// 生产 esp_tcp/esp_ssl 亦以同一函数取值，改头文件一处即可全链路生效）
static_assert(decide_receive_task_stack_depth(false) == kReceiveTaskStackNormal,
              "常态接收栈必须取 kReceiveTaskStackNormal");
static_assert(decide_receive_task_stack_depth(true) == kReceiveTaskStackFallback,
              "降级接收栈必须取 kReceiveTaskStackFallback");

// UT-7：栈深决策按 degraded 布尔完备且互斥
void ut7_stack_depth_decision_exhaustive(void) {
    const uint32_t normal = decide_receive_task_stack_depth(false);
    const uint32_t degraded = decide_receive_task_stack_depth(true);
    TEST_ASSERT_EQUAL_UINT32(kReceiveTaskStackNormal, normal);
    TEST_ASSERT_EQUAL_UINT32(kReceiveTaskStackFallback, degraded);
    TEST_ASSERT_TRUE(normal > degraded);
    TEST_ASSERT_TRUE(degraded >= kReceiveStackFloor);
}

// UT-8：降级栈与安全下限同源，防止有人只改其中一个造成判定漂移
void ut8_fallback_equals_floor(void) {
    TEST_ASSERT_EQUAL_UINT32(kReceiveStackFloor, kReceiveTaskStackFallback);
    TEST_ASSERT_EQUAL_UINT32(0u, kReceiveTaskStackFallback % 1024u);
}

// UT-9：HWM 安全判据的边界（余量恰好不够时判不安全）
void ut9_hwm_safe_boundary(void) {
    TEST_ASSERT_TRUE(receive_stack_hwm_safe(12288u, 10240u, kReceiveStackMargin));
    TEST_ASSERT_FALSE(receive_stack_hwm_safe(12288u, 12288u, kReceiveStackMargin));
    TEST_ASSERT_FALSE(receive_stack_hwm_safe(12288u, 16384u, kReceiveStackMargin));
    TEST_ASSERT_FALSE(receive_stack_hwm_safe(12288u, 11265u, kReceiveStackMargin));
}

// UT-10：降级栈必须容纳已回填的实测峰值用量 + 余量（真机 HWM 回填后自动生效）
void ut10_fallback_covers_measured_peak(void) {
    TEST_ASSERT_TRUE(receive_stack_hwm_safe(kReceiveTaskStackFallback,
                                            kMeasuredPeakUsage, kReceiveStackMargin));
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut1_flash_touching_receive_task_requires_internal);
    RUN_TEST(ut2_non_flash_receive_task_may_use_spiram);
    RUN_TEST(ut3_decision_exhaustive);
    RUN_TEST(ut4_withcaps_task_requires_caps_delete);
    RUN_TEST(ut5_plain_task_uses_plain_delete);
    RUN_TEST(ut6_delete_api_decision_exhaustive);
    RUN_TEST(ut7_stack_depth_decision_exhaustive);
    RUN_TEST(ut8_fallback_equals_floor);
    RUN_TEST(ut9_hwm_safe_boundary);
    RUN_TEST(ut10_fallback_covers_measured_peak);
    return UNITY_END();
}
