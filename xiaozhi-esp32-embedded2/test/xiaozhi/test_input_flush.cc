/* test_input_flush.cc — 采集残留排空预算的 host 单测（2026-11-10 首响盲区缺陷驱动）。
 *
 * 旧实现：while (dropped < 16000*4) 配 1024 样本阻塞满读 ⇒ 真机持续约 4 秒、
 *         丢 64512 样本，把 tts stop 后用户刚开口的语音整段吞掉。
 * 新实现：样本预算封顶（≤1920 样本 ≈120ms）+ 短读 codec 空 FIFO 立即退出。
 *
 * 用例同时证明「旧实现为何出错、新实现为何正确」：用同一循环分别模拟旧口径与
 * 新口径在阻塞满读 codec 下的丢弃量，并覆盖短读 codec 与预算边界。
 */

#include "unity.h"
#include "audio_input_flush.h"

void setUp(void) {}
void tearDown(void) {}

// 模拟真机阻塞满读 codec：无论 REC 是否真有积压，都会等新样本凑满 want 后返回 want。
// use_budget=false 复现旧口径（固定 1024 样本，丢满 4 秒才停）；
// use_budget=true 走新纯函数（预算封顶）。
static int SimulateBlockingFlush(bool use_budget) {
    int dropped = 0;
    int available = app::kFlushChunkSamples;
    for (int loops = 0; loops < 10000; ++loops) {
        const int want = use_budget
                             ? app::NextFlushReadSamples(dropped, available)
                             : 1024;
        if (want <= 0) {
            break;
        }
        if (!use_budget && dropped >= 16000 * 4) {
            break;
        }
        dropped += want;
        available = app::kFlushChunkSamples;
    }
    return dropped;
}

// 模拟 QEMU 短读 codec：只返回 REC FIFO 中现有样本，空了返回 0。
static int SimulateShortReadFlush(int backlog) {
    int dropped = 0;
    int available = app::kFlushChunkSamples;
    int left = backlog;
    for (int loops = 0; loops < 10000; ++loops) {
        const int want = app::NextFlushReadSamples(dropped, available);
        if (want <= 0) {
            break;
        }
        const int got = left < want ? left : want;
        if (got <= 0) {
            break;
        }
        left -= got;
        dropped += got;
        available = got;
    }
    return dropped;
}

// 旧口径在真机日志中实测丢弃 64512 样本（63×1024），等价于吞掉 4 秒新语音。
static void test_old_impl_drops_four_seconds_of_fresh_voice(void) {
    const int old_dropped = SimulateBlockingFlush(false);
    TEST_ASSERT_EQUAL_INT(64512, old_dropped);
    TEST_ASSERT_GREATER_THAN(16000 * 4, old_dropped);
}

// 新口径：阻塞满读下也只丢预算内的样本，不再持续 4 秒实时时间。
static void test_new_impl_caps_flush_at_budget(void) {
    const int new_dropped = SimulateBlockingFlush(true);
    TEST_ASSERT_EQUAL_INT(app::kFlushBudgetSamples, new_dropped);
    // 最多损失约 120ms 首音，远小于一句语音的时长。
    TEST_ASSERT_TRUE(new_dropped <= 16000 * 120 / 1000);
    TEST_ASSERT_TRUE(new_dropped < SimulateBlockingFlush(false) / 30);
}

// 短读 codec：FIFO 空立即退出，有积压时只丢实际积压量，不超过预算。
static void test_short_read_codec_flushes_only_real_backlog(void) {
    TEST_ASSERT_EQUAL_INT(0, SimulateShortReadFlush(0));
    TEST_ASSERT_EQUAL_INT(500, SimulateShortReadFlush(500));
    TEST_ASSERT_EQUAL_INT(app::kFlushBudgetSamples, SimulateShortReadFlush(100000));
}

// 纯函数边界：空输入、负 dropped、预算耗尽、不足一块、单次不超块大小。
static void test_budget_boundaries(void) {
    TEST_ASSERT_EQUAL_INT(0, app::NextFlushReadSamples(0, 0));
    TEST_ASSERT_EQUAL_INT(0, app::NextFlushReadSamples(-1, 320));
    TEST_ASSERT_EQUAL_INT(0, app::NextFlushReadSamples(app::kFlushBudgetSamples, 320));
    TEST_ASSERT_EQUAL_INT(app::kFlushChunkSamples,
                          app::NextFlushReadSamples(0, app::kFlushChunkSamples));
    TEST_ASSERT_EQUAL_INT(120, app::NextFlushReadSamples(0, 120));
    TEST_ASSERT_EQUAL_INT(20, app::NextFlushReadSamples(app::kFlushBudgetSamples - 20, 320));
}

// 生产常量护栏：预算必须为正且小于 1 秒音频，杜绝再次退化成 4 秒盲区。
static void test_budget_is_bounded_and_positive(void) {
    TEST_ASSERT_GREATER_THAN(0, app::kFlushBudgetSamples);
    TEST_ASSERT_TRUE(app::kFlushBudgetSamples < 16000);
    TEST_ASSERT_EQUAL_INT(app::kFlushChunkSamples * app::kFlushMaxChunks,
                          app::kFlushBudgetSamples);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_old_impl_drops_four_seconds_of_fresh_voice);
    RUN_TEST(test_new_impl_caps_flush_at_budget);
    RUN_TEST(test_short_read_codec_flushes_only_real_backlog);
    RUN_TEST(test_budget_boundaries);
    RUN_TEST(test_budget_is_bounded_and_positive);
    return UNITY_END();
}
