// test_interaction_memory.cc — 交互记忆纯逻辑 host 单元测试（IT-9 / AC-58~AC-63）。
//
// 覆盖对象：main/xiaozhi/include/interaction_memory.h 零依赖纯函数——
//   ① BuildReportFragment（AC-60 上报=旧值；无有效值字段不出现，AC-63 兼容）
//   ② ShouldRecordOnSuccess（AC-61：成功返回 + 已校时才写；未校时不写）
//   ③ ShouldWriteMood（AC-59 空值/未知名不写；AC-62 值变化才写、重复不写）
//   ④ 键长静态断言（NVS ≤15 硬约束，编译期已锁，此处再作运行时兜底断言）
// 次序纪律（AC-60）：「读旧 → 上报 → 成功后才写」由三函数的组合口径共同锁死；
// 存储读写（Load/Record）走真实 NVS，属目标端读回断言职责（QEMU/真机，embedded2-api §1.23）。
//
// 跑法：ctest --test-dir <build>（无需 IDF 环境，Unity 取 IDF 自带源码）。

#include "interaction_memory.h"

#include <climits>
#include <cstring>
#include <string>

#include "unity.h"

using app::xiaozhi::interaction_memory::BuildReportFragment;
using app::xiaozhi::interaction_memory::IsReportableValue;
using app::xiaozhi::interaction_memory::kKeyLastAct;
using app::xiaozhi::interaction_memory::kKeyLastMood;
using app::xiaozhi::interaction_memory::kMinValidEpochSec;
using app::xiaozhi::interaction_memory::ShouldRecordOnSuccess;
using app::xiaozhi::interaction_memory::ShouldWriteMood;

// AC-60①：构造已知旧值时，上报片段携带旧值本身（上报值 = 唤醒前读到的旧值，非当前时刻）
void test_ac60_fragment_carries_old_value(void) {
    const std::string frag = BuildReportFragment(true, 1700000000LL);
    TEST_ASSERT_EQUAL_STRING(",\"last_interaction\":1700000000", frag.c_str());
}

// AC-60②：无旧值 ⇒ 片段为空、字段不出现（DM-2 缺失语义：首次使用不带时间字段）
void test_ac60_no_value_omits_field(void) {
    TEST_ASSERT_EQUAL_STRING("", BuildReportFragment(false, 0).c_str());
}

// AC-61③：历史坏时间戳（低于可校准门槛）不上报（未校时期间写入的值不可信）
void test_ac61_below_threshold_not_reported(void) {
    TEST_ASSERT_FALSE(IsReportableValue(0));
    TEST_ASSERT_FALSE(IsReportableValue(kMinValidEpochSec - 1));
    TEST_ASSERT_EQUAL_STRING("", BuildReportFragment(true, kMinValidEpochSec - 1).c_str());
    TEST_ASSERT_TRUE(IsReportableValue(kMinValidEpochSec));
    TEST_ASSERT_TRUE(IsReportableValue(kMinValidEpochSec + 1));
}

// AC-61④：成功返回 + 已校时 ⇒ 允许写；未校时 ⇒ 不写
void test_ac61_record_gate_on_success(void) {
    TEST_ASSERT_FALSE(ShouldRecordOnSuccess(0));
    TEST_ASSERT_FALSE(ShouldRecordOnSuccess(kMinValidEpochSec - 1));
    TEST_ASSERT_TRUE(ShouldRecordOnSuccess(kMinValidEpochSec));
    TEST_ASSERT_TRUE(ShouldRecordOnSuccess(1700000000LL));
}

// AC-59⑤：空值 / 空串不写（不得覆盖已有有效值）
void test_ac59_empty_mood_not_written(void) {
    TEST_ASSERT_FALSE(ShouldWriteMood(nullptr, "smile"));
    TEST_ASSERT_FALSE(ShouldWriteMood("", "smile"));
    TEST_ASSERT_FALSE(ShouldWriteMood("", ""));
}

// AC-62⑥：同一心情值重复下发不产生额外写入；值变化才写
void test_ac62_mood_write_only_on_change(void) {
    TEST_ASSERT_FALSE(ShouldWriteMood("smile", "smile"));    // 重复 ⇒ 不写
    TEST_ASSERT_TRUE(ShouldWriteMood("happy", "smile"));     // 变化 ⇒ 写
    TEST_ASSERT_TRUE(ShouldWriteMood("happy", ""));          // 无当前值 ⇒ 写
    TEST_ASSERT_TRUE(ShouldWriteMood("happy", nullptr));     // 无当前值（空指针）⇒ 写
}

// AC-58⑦：键长静态约束兜底（static_assert 编译期已锁，此处运行时再断一层）
void test_ac58_key_lengths_within_nvs_limit(void) {
    TEST_ASSERT_TRUE(strlen(kKeyLastAct) <= 15);
    TEST_ASSERT_TRUE(strlen(kKeyLastMood) <= 15);
    TEST_ASSERT_EQUAL_INT(8, (int)strlen(kKeyLastAct));    // data-model §1.2 键长口径
    TEST_ASSERT_EQUAL_INT(9, (int)strlen(kKeyLastMood));   // data-model §1.3 键长口径
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ac60_fragment_carries_old_value);
    RUN_TEST(test_ac60_no_value_omits_field);
    RUN_TEST(test_ac61_below_threshold_not_reported);
    RUN_TEST(test_ac61_record_gate_on_success);
    RUN_TEST(test_ac59_empty_mood_not_written);
    RUN_TEST(test_ac62_mood_write_only_on_change);
    RUN_TEST(test_ac58_key_lengths_within_nvs_limit);
    return UNITY_END();
}
