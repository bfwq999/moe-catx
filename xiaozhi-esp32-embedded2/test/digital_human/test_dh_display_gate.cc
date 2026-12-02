// test_dh_display_gate.cc — 显示通路可用性纯判定 UT（specs/digital-human AC-68 / REQ-26，
// 20261024_dh-realhw-render）。
//
// host 纯逻辑测试：直接包含纯判定模块 dh_display_gate.h（零依赖，无 RTOS / 框架 / 引擎）。
// 覆盖：有显示设备 → 可用；无显示设备 → 降级；判定不因「帧缓冲直取是否暴露」而变
// （修复点：moe 真机启动即降级——旧口径查 GetFramebuffer() != nullptr，V20.5 自持画布
// 原语化后失效，而 board-moe AC-12 契约恒不暴露直取）。
//
// 运行：ctest --test-dir <build> -R dh_display_gate --output-on-failure

#include "unity.h"

#include "dh_display_gate.h"

namespace {

using app::dh_display_available;

// 框架提供了显示设备 → 数字人激活（经自持画布 + BlitStrip/FlushFrameRect 落屏）。
void gate_device_present_is_available(void) {
    TEST_ASSERT_TRUE(dh_display_available(true));
}

// 框架显示设备缺失 → 降级（Start 内据此返回，日志明确、不崩）。
void gate_device_missing_is_unavailable(void) {
    TEST_ASSERT_FALSE(dh_display_available(false));
}

// 修复核心口径：判定与「帧缓冲直取通道是否暴露」无关。
// 旧口径（V20.5 前 dh_display_qemu 直写后端时代）要求 GetFramebuffer() != nullptr；
// 该后端已删、渲染改自持画布，board-moe AC-12 恒不暴露直取（RGB565 面板缓冲防越界写）。
// 本用例固化新口径：只要设备存在，无论直取暴露与否均可用（判据只此一事，防漂移回旧口径）。
void gate_framebuffer_direct_access_not_consulted(void) {
    // 直取暴露（QEMU 板）与直取恒空（MOE 板）两种板，在本判定下同为可用——
    // 函数签名不含帧缓冲参数，即口径本身的静态表达；此处以两端值固化行为。
    TEST_ASSERT_TRUE(dh_display_available(true));   // 对应直取暴露板
    TEST_ASSERT_TRUE(dh_display_available(true));   // 对应直取恒空板（moe 修复点）
    TEST_ASSERT_FALSE(dh_display_available(false)); // 无设备时两板口径一致：降级
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(gate_device_present_is_available);
    RUN_TEST(gate_device_missing_is_unavailable);
    RUN_TEST(gate_framebuffer_direct_access_not_consulted);
    return UNITY_END();
}
