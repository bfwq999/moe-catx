// test_dh_load_gate.cc — 接管水位门禁双底线纯判定 UT（specs/digital-human AC-86 /
// 20261108_dh-gate-rightsize）。
//
// host 纯逻辑测试：直接包含纯判定模块 dh_load_gate.h（零依赖，无 RTOS / 框架 / 引擎）。
// 覆盖（design §10 / AC-86）：
//   · 真机第二次接管快照（空闲=5654436 / 最大块=2228212）须放行——旧门禁此快照 FAIL
//     （仅差 ~24KB 被拒），本用例同时固化两者分歧，防门禁被改回单连续块口径；
//   · 总量低于工作集底线须拒（承载「总量不足」失效）；
//   · 最大块低于单素材展开底线须拒（承载「连续块不足」失效）；
//   · 常量自洽（连续块底线 ≥ 518400B 且 < 总量底线）。
//
// 运行：ctest --test-dir <build> -R dh_load_gate --output-on-failure

#include "unity.h"

#include "dh_load_gate.h"

namespace {

using app::dh_load_water_ok;
using app::kLoadContigFloor;
using app::kLoadTotalFloor;

// 修复核心：真机第二次接管快照须放行（旧门禁 largest_now=2228212 < 2252800 被拒）。
// 旧单连续块门禁等价于 largest_now >= 2200KB，此处一并断言其在此快照 FAIL，固化分歧。
void gate_second_takeover_snapshot_passes(void) {
    constexpr size_t kFree = 5654436u;     // 交还后总量回升
    constexpr size_t kLargest = 2228212u;  // 最大连续块塌到 2.13MB（时钟皮肤碎片）
    TEST_ASSERT_TRUE(dh_load_water_ok(kFree, kLargest));

    // 旧门禁口径（最大连续块 ≥ 整工作集 2200KB）在此快照必拒，证明新门禁正是修复点。
    TEST_ASSERT_FALSE(kLargest >= 2200u * 1024u);
}

// 总量不足（空闲 < 工作集底线）即使连续块充裕也须拒——承载 design §8「总量不足」失效。
void gate_total_shortage_rejected(void) {
    constexpr size_t kLargest = kLoadContigFloor + 1024u * 1024u;  // 连续块充裕
    TEST_ASSERT_FALSE(dh_load_water_ok(kLoadTotalFloor - 1u, kLargest));
}

// 连续块不足（最大块 < 单素材展开底线）即使总量充裕也须拒——承载「连续块不足」失效；
// 真机即便碎片仍在，流式装载仍要求单块 ≥ 518400B 才能展开单素材。
void gate_contig_shortage_rejected(void) {
    constexpr size_t kFree = kLoadTotalFloor + 1024u * 1024u;  // 总量充裕
    TEST_ASSERT_FALSE(dh_load_water_ok(kFree, kLoadContigFloor - 1u));
}

// 两道底线同时贴边满足即放行（边界值，非「小于」即拒）。
void gate_both_floors_exactly_ok(void) {
    TEST_ASSERT_TRUE(dh_load_water_ok(kLoadTotalFloor, kLoadContigFloor));
}

// 常量自洽：连续块底线 ≥ 单素材展开峰值且 < 总量底线（双底线口径不退化）。
void gate_constants_self_consistent(void) {
    TEST_ASSERT_TRUE(kLoadContigFloor >= 518400u);
    TEST_ASSERT_TRUE(kLoadContigFloor < kLoadTotalFloor);
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(gate_second_takeover_snapshot_passes);
    RUN_TEST(gate_total_shortage_rejected);
    RUN_TEST(gate_contig_shortage_rejected);
    RUN_TEST(gate_both_floors_exactly_ok);
    RUN_TEST(gate_constants_self_consistent);
    return UNITY_END();
}
