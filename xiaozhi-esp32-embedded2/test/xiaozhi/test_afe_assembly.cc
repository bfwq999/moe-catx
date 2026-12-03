// AFE 装配开关 host 纯逻辑用例（20261203_disable-aec · AC-203/AC-204）。
//
// AfeAudioEngine::Init 本体依赖 esp-sr/FreeRTOS，host 无法编译；AEC/NS 的
// 装配判定收敛为 header-only 常量（afe_assembly_config.h，零 ESP 依赖），
// 本用例直编该头断言常量与接线口径——生产 .cc 以同常量接线（grep 可核：
// `cfg->aec_init = app::kAfeAecEnabled && has_reference` / `cfg->ns_init =
// app::kAfeNsEnabled`），保证"测试所断言的常量"即"生产装配所用常量"。

#include "afe_assembly_config.h"

#include <initializer_list>
#include <type_traits>

#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

// AC-203：AEC 恒关闭（不随 has_reference 变化）——kAfeAecEnabled=false。
static void TestAc203AecDisabled(void) {
    TEST_ASSERT_EQUAL(false, app::kAfeAecEnabled);
}

// AC-203：NS 恒关闭（老固件同参，显式常量承载）——kAfeNsEnabled=false。
static void TestAc203NsDisabled(void) {
    TEST_ASSERT_EQUAL(false, app::kAfeNsEnabled);
}

// AC-203：接线口径语义锁定——aec_init = kAfeAecEnabled && has_reference 在常量
// false 下对任意 has_reference 取值恒 false；ns_init = kAfeNsEnabled 恒 false。
static void TestAc203WiringSemantics(void) {
    for (bool has_reference : {false, true}) {
        TEST_ASSERT_EQUAL(false, app::kAfeAecEnabled && has_reference);
    }
    TEST_ASSERT_EQUAL(false, static_cast<bool>(app::kAfeNsEnabled));
}

// AC-204：常量为编译期常量（constexpr）——回退方式即翻常量，类型口径锁定。
static void TestAc204ConstexprSwitch(void) {
    static_assert(std::is_same_v<const bool, decltype(app::kAfeAecEnabled)>);
    static_assert(std::is_same_v<const bool, decltype(app::kAfeNsEnabled)>);
    TEST_PASS();
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(TestAc203AecDisabled);
    RUN_TEST(TestAc203NsDisabled);
    RUN_TEST(TestAc203WiringSemantics);
    RUN_TEST(TestAc204ConstexprSwitch);
    return UNITY_END();
}
