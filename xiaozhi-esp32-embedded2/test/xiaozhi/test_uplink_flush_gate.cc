/* test_uplink_flush_gate.cc — tts stop 上行排空门控 host 单测（AC-161 / IT-23④）。
 *
 * 20261123_interrupt-audio-continuity：AEC 板 tts stop 零排空（上行流全程连续，
 * 排空只吞用户实时帧）；非 AEC 板维持既有排空（防抑制期回声残留）。
 */

#include "unity.h"
#include "uplink_flush_gate.h"

void setUp(void) {}
void tearDown(void) {}

void test_aec_capable_board_no_flush_on_tts_stop(void) {
    // AC-161：AEC 板（真机 AEC 板 / QEMU 具参考通道）tts stop 零排空
    TEST_ASSERT_FALSE(app::ShouldFlushUplinkOnTtsStop(true));
}

void test_non_aec_board_keeps_flush_on_tts_stop(void) {
    // AC-161：非 AEC 板维持既有排空（防抑制期回声残留上行）
    TEST_ASSERT_TRUE(app::ShouldFlushUplinkOnTtsStop(false));
}

void test_gate_is_pure_and_stable(void) {
    // 同输入同输出（纯函数、无隐状态）
    for (int i = 0; i < 3; ++i) {
        TEST_ASSERT_EQUAL(app::ShouldFlushUplinkOnTtsStop(true),
                          app::ShouldFlushUplinkOnTtsStop(true));
        TEST_ASSERT_EQUAL(app::ShouldFlushUplinkOnTtsStop(false),
                          app::ShouldFlushUplinkOnTtsStop(false));
    }
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_aec_capable_board_no_flush_on_tts_stop);
    RUN_TEST(test_non_aec_board_keeps_flush_on_tts_stop);
    RUN_TEST(test_gate_is_pure_and_stable);
    return UNITY_END();
}
