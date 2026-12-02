// test_afe_fetch_gate.cc — AFE fetch 空闲期门控 host 单测。
//
// 覆盖对象：main/audio/include/afe_fetch_gate.h 的 app::AfeFetchIdle。
// 生产侧 AfeAudioEngine::FetchTask 与本测试共用同一份判定：空闲期（会话外长时间无 feed）
// 跳过 fetch_with_delay，从源头消除 esp-sr "Ringbuffer of AFE is empty" WARN 洪泛。
// 缺陷驱动：新增 AFE/唤醒后 QEMU 启动卡在 Booting、REPL 无响应，根因即空闲期 fetch 空转
// 每 200ms 刷 WARN；本用例把"空闲/活跃"边界锁死，防止回归。

#include <cstdint>

#include <unity.h>

#include "afe_fetch_gate.h"

void setUp(void) {}
void tearDown(void) {}

// 阈值用 uint32_t tick；测试取 1000（量纲无关，生产侧 pdMS_TO_TICKS(1000)）。
static constexpr uint32_t kThreshold = 1000;

// 会话外：开机从未 feed（last=0）、当前 tick 已远超阈值 → 判为空闲（不得 fetch）。
static void test_idle_never_fed_after_boot(void) {
    TEST_ASSERT_TRUE(app::AfeFetchIdle(16000, 0, kThreshold));
}

// 会话外：上次 feed 距今超过阈值 → 判为空闲。
static void test_idle_after_long_silence(void) {
    TEST_ASSERT_TRUE(app::AfeFetchIdle(5000, 3000, kThreshold));  // 差 2000 > 1000
    TEST_ASSERT_TRUE(app::AfeFetchIdle(99000, 97999, kThreshold));
}

// 会话期：audio_input 持续 feed，距今差值在阈值内 → 判为活跃（正常 fetch）。
static void test_active_during_session(void) {
    TEST_ASSERT_FALSE(app::AfeFetchIdle(5050, 5000, kThreshold));  // 差 50
    TEST_ASSERT_FALSE(app::AfeFetchIdle(5999, 5000, kThreshold));  // 差 999 < 1000
    TEST_ASSERT_FALSE(app::AfeFetchIdle(5000, 5000, kThreshold));  // 同一 tick
}

// 边界：差值恰等于阈值不算空闲（严格大于才转空闲，避免临界抖动）。
static void test_boundary_equal_threshold_is_active(void) {
    TEST_ASSERT_FALSE(app::AfeFetchIdle(6000, 5000, kThreshold));
    TEST_ASSERT_TRUE(app::AfeFetchIdle(6001, 5000, kThreshold));
}

// tick 回绕（uint32_t 自然回绕）：差值仍按无符号减法正确判定。
static void test_tick_wraparound(void) {
    const uint32_t last = 0xFFFFFF00u;
    // now 回绕到 200（= last + 500 后回绕），差 500 < 1000 → 活跃。
    TEST_ASSERT_FALSE(app::AfeFetchIdle(200, last, kThreshold));
    // now 回绕到 744（= last + 1000），差恰等阈值 → 活跃。
    TEST_ASSERT_FALSE(app::AfeFetchIdle(744, last, kThreshold));
    // now 回绕到 745（= last + 1001），差 > 阈值 → 空闲。
    TEST_ASSERT_TRUE(app::AfeFetchIdle(745, last, kThreshold));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_idle_never_fed_after_boot);
    RUN_TEST(test_idle_after_long_silence);
    RUN_TEST(test_active_during_session);
    RUN_TEST(test_boundary_equal_threshold_is_active);
    RUN_TEST(test_tick_wraparound);
    return UNITY_END();
}
