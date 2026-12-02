/* test_audio_backlog.cc — 下行待解码队列积压护栏的 host 单测。
 *
 * 锁死口径：未达上限不丢、达到上限丢最旧、超过上限持续丢（防"只丢一次后仍无界"）、
 * max=0 时不启用护栏。生产值 kDecodeQueueMaxPackets 必须为正，否则护栏失效。
 */

#include <cstddef>

#include "unity.h"
#include "audio_backlog.h"

void setUp(void) {}
void tearDown(void) {}

static void test_empty_queue_never_evicts(void) {
    TEST_ASSERT_FALSE(decode_queue_should_evict_oldest(0, kDecodeQueueMaxPackets));
}

static void test_below_limit_never_evicts(void) {
    TEST_ASSERT_FALSE(decode_queue_should_evict_oldest(kDecodeQueueMaxPackets - 1,
                                                       kDecodeQueueMaxPackets));
    TEST_ASSERT_FALSE(decode_queue_should_evict_oldest(1, 2));
}

static void test_at_limit_evicts_oldest(void) {
    TEST_ASSERT_TRUE(decode_queue_should_evict_oldest(kDecodeQueueMaxPackets,
                                                      kDecodeQueueMaxPackets));
    TEST_ASSERT_TRUE(decode_queue_should_evict_oldest(2, 2));
}

static void test_above_limit_keeps_evicting(void) {
    /* 模拟"生产快于消费"：积压持续超过上限时每次入队都必须继续丢，否则仍会无界增长。 */
    for (size_t queued = kDecodeQueueMaxPackets; queued < kDecodeQueueMaxPackets + 50; ++queued) {
        TEST_ASSERT_TRUE(decode_queue_should_evict_oldest(queued, kDecodeQueueMaxPackets));
    }
}

static void test_zero_limit_disables_guard(void) {
    TEST_ASSERT_FALSE(decode_queue_should_evict_oldest(0, 0));
    TEST_ASSERT_FALSE(decode_queue_should_evict_oldest(1000, 0));
}

static void test_production_limit_is_positive(void) {
    TEST_ASSERT_GREATER_THAN(0u, kDecodeQueueMaxPackets);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_empty_queue_never_evicts);
    RUN_TEST(test_below_limit_never_evicts);
    RUN_TEST(test_at_limit_evicts_oldest);
    RUN_TEST(test_above_limit_keeps_evicting);
    RUN_TEST(test_zero_limit_disables_guard);
    RUN_TEST(test_production_limit_is_positive);
    return UNITY_END();
}