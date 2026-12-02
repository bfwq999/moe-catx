// test_dh_lifecycle_gate.cc — 渲染资源生命周期门禁纯判定回归锁
// （20261109_dh-render-uaf / AC-95、AC-96）。
//
// 缺陷现象（2026-11-09 QEMU 日志）：同一主题被完整装载两次，`theme_unload()` 在渲染任务
// 仍处呈现态时释放主题，`rig_render_clip` 解引用悬空 `t->parts` → LoadProhibited 重启。
//
// 本测试锁死的判定口径（design §11）：
//   ① 只有「停呈现 + 渲染空闲 + 无交还 + 无重建在途」才允许卸载/重建；
//   ② 等待必须有上限，超时拒绝而非静默放行；
//   ③ 「判忙+置忙」互斥，两个并发接管只允许一次重量级装载。

#include "unity.h"

#include <cstdint>

#include "dh_lifecycle_gate.h"

using app::LifecycleDecision;
using app::LifecycleState;

namespace {

LifecycleState state(bool presenting, bool render_idle, bool unloading,
                     bool rebuild_busy, uint32_t waited_ms, uint32_t wait_limit_ms) {
    return LifecycleState{presenting, render_idle, unloading, rebuild_busy,
                          waited_ms, wait_limit_ms};
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// AC-95：两个并发接管只允许一个拿到装载权，重复接管不得触发第二次装载。
static void test_AC95_concurrent_takeover_claims_exclusively(void) {
    bool busy = false;
    TEST_ASSERT_TRUE_MESSAGE(app::dh_lifecycle_try_claim(&busy),
                             "首个接管者必须拿到装载权");
    TEST_ASSERT_FALSE_MESSAGE(app::dh_lifecycle_try_claim(&busy),
                              "第二个并发接管者不得同时进入装载（否则重复 theme_load_file）");

    busy = false;  // 释放装载权（对应固件侧 EnsureLoaded 结束）
    TEST_ASSERT_TRUE(app::dh_lifecycle_should_load(false, busy));
    TEST_ASSERT_FALSE_MESSAGE(app::dh_lifecycle_should_load(true, busy),
                              "已装载时幂等早退，不得重复装载");
    TEST_ASSERT_FALSE(app::dh_lifecycle_should_load(false, true));
    TEST_ASSERT_FALSE(app::dh_lifecycle_should_load(true, true));
}

// AC-96：呈现态或渲染未空闲时一律 WAIT；四条同时成立才 ALLOW。
static void test_AC96_allow_only_after_render_idle(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kWait),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(true, false, false, false, 0, 1000))));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kWait),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(false, false, false, false, 10, 1000))));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kAllow),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(false, true, false, false, 10, 1000))));
}

// AC-96：交还/重建在途与等待超时都必须 REJECT，绝不静默放行。
static void test_AC96_reject_on_busy_or_timeout(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kReject),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(false, true, true, false, 0, 1000))));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kReject),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(false, true, false, true, 0, 1000))));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kReject),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(false, false, false, false, 1000, 1000))));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kReject),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(true, false, false, false, 2000, 1000))));
    // 超时后即便渲染终于空闲，仍须以本次判定为准（调用方重新起一轮等待）。
    TEST_ASSERT_EQUAL_INT(static_cast<int>(LifecycleDecision::kReject),
                          static_cast<int>(app::dh_lifecycle_decide(
                              state(false, true, false, false, 1000, 1000))));
    TEST_ASSERT_FALSE(app::dh_lifecycle_try_claim(nullptr));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC95_concurrent_takeover_claims_exclusively);
    RUN_TEST(test_AC96_allow_only_after_render_idle);
    RUN_TEST(test_AC96_reject_on_busy_or_timeout);
    return UNITY_END();
}
