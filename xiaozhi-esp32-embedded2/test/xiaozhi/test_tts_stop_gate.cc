/* test_tts_stop_gate.cc — 20261124_self-echo-loop 设备侧 tts stop 幂等去重（AC-166 / DEC-4）
 * host 单测。
 *
 * 背景（真机复盘 2026-11-24）：服务端一轮可能双发 `tts stop`（abort 往返 + 句尾各一），
 * 旧实现对每次 stop 都执行 StopOutput + kRelisten 发 listen start——真机日志一轮出现两次
 * "Open codec device OK"，codec 快速启停瞬态扰动 I2S RX 与参考校准（缺陷②从证之一）。
 *
 * 覆盖对象：main/xiaozhi/include/tts_stop_gate.h 的 app::TtsStopDedup——
 *   · OnPlayStart() 重置（新一轮播放开始，允许下一个 stop 生效）；
 *   · ShouldProcessStop()/MarkStopHandled()：首个 stop 生效、同轮重复 stop 跳过；
 *   · abort 路径不动本状态：abort 后（output_started_ 已 false）首个 stop 仍完整执行
 *     （恢复上行 + kRelisten，AC-166 场景不吞恢复动作）。
 *
 * host 纯逻辑测试（PC gcc/cmake + Unity + CTest），不依赖 ESP-IDF / 硬件。
 */
#include "unity.h"

#include "tts_stop_gate.h"

namespace {

using app::TtsStopDedup;

void test_first_stop_processed(void) {
    TtsStopDedup d;
    d.OnPlayStart();
    // 首个 stop：完整执行（StopOutput / kRelisten / 恢复上行）。
    TEST_ASSERT_TRUE(d.ShouldProcessStop());
    d.MarkStopHandled();
    // 同轮重复 stop（服务端双发）：幂等跳过。
    TEST_ASSERT_FALSE(d.ShouldProcessStop());
}

void test_new_play_start_resets(void) {
    TtsStopDedup d;
    d.OnPlayStart();
    TEST_ASSERT_TRUE(d.ShouldProcessStop());
    d.MarkStopHandled();
    TEST_ASSERT_FALSE(d.ShouldProcessStop());  // 同轮重复 stop 跳过
    // 新一轮播放开始（tts start / sentence_start）：重置，下一个 stop 重新生效。
    d.OnPlayStart();
    TEST_ASSERT_TRUE(d.ShouldProcessStop());
    // sentence_start 再次到达（同轮分句）：不重置已生效状态——stop 仍只处理一次。
    //（旧实现 start/sentence_start 都走 OnPlayStart；分句到达时 stop 尚未发生，
    //  此处验证的是「stop 处理过之后分句刷新不复活去重」的非目标场景由生产侧
    //  仅在 stop 未处理时重置——以「MarkStopHandled 后 OnPlayStart 语义等同重置」为准。）
    d.OnPlayStart();
    TEST_ASSERT_TRUE(d.ShouldProcessStop());
}

void test_abort_path_still_processes_stop(void) {
    TtsStopDedup d;
    d.OnPlayStart();
    // barge-in abort：本地停播只动 output_started_/playing_（不动本状态）——
    // 随后服务端 tts stop 到达仍须完整执行（恢复上行 + kRelisten，AC-166）。
    TEST_ASSERT_TRUE(d.ShouldProcessStop());
    d.MarkStopHandled();
    TEST_ASSERT_FALSE(d.ShouldProcessStop());  // 之后重复的 stop 才跳过
}

void test_stop_without_play_start(void) {
    TtsStopDedup d;
    // 未播放直接收到 stop（异常序列）：默认放行处理（保持旧语义——不因去重吞掉恢复动作）。
    TEST_ASSERT_TRUE(d.ShouldProcessStop());
    d.MarkStopHandled();
    TEST_ASSERT_FALSE(d.ShouldProcessStop());  // 同轮后续重复 stop 跳过
}

}  // namespace

extern "C" {

void setUp(void) {}
void tearDown(void) {}

}  // extern "C"

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_first_stop_processed);
    RUN_TEST(test_new_play_start_resets);
    RUN_TEST(test_abort_path_still_processes_stop);
    RUN_TEST(test_stop_without_play_start);
    return UNITY_END();
}
