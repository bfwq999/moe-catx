// 统一任务创建门面：放置域决策纯函数 host 单测（AC-76 / IP-7）。
// 仅依赖 task_decision.h（无 FreeRTOS 依赖），可在 host 侧编译运行。
#include "task_decision.h"

#include "unity.h"  // IDF 自带 Unity（vanilla API：RUN_TEST + 自定义 main）

using framework::task::DecidePlacement;
using framework::task::Placement;
using framework::task::TaskDomain;

// ① 片内充足 → 选片内（kInternalFirst）
static void test_internal_first_internal_ok(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Placement::kInternal),
        static_cast<int>(DecidePlacement(TaskDomain::kInternalFirst, 40960, 100000, 200000)));
}

// ② 片内不足、PSRAM 充足 → 回退 PSRAM（kInternalFirst）
static void test_internal_first_fallback_psram(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Placement::kPsram),
        static_cast<int>(DecidePlacement(TaskDomain::kInternalFirst, 40960, 4000, 200000)));
}

// ③ 双域均不足 → 失败（kInternalFirst）
static void test_internal_first_both_exhausted(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Placement::kFail),
        static_cast<int>(DecidePlacement(TaskDomain::kInternalFirst, 40960, 4000, 4000)));
}

// ④ kPsramOnly：片内充足但 PSRAM 不足 → 不回退片内，仍失败（AC-76「kPsram 不回退」）
static void test_psram_only_no_fallback(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Placement::kFail),
        static_cast<int>(DecidePlacement(TaskDomain::kPsramOnly, 40960, 100000, 4000)));
}

// 附加：kPsramFirst（fw_ws_conn 语义）——PSRAM 不足、片内充足 → 回退片内
static void test_psram_first_fallback_internal(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Placement::kInternal),
        static_cast<int>(DecidePlacement(TaskDomain::kPsramFirst, 40960, 100000, 4000)));
}

// 附加：kPsramOnly PSRAM 充足 → 选 PSRAM
static void test_psram_only_ok(void) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Placement::kPsram),
        static_cast<int>(DecidePlacement(TaskDomain::kPsramOnly, 40960, 100000, 200000)));
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_internal_first_internal_ok);
    RUN_TEST(test_internal_first_fallback_psram);
    RUN_TEST(test_internal_first_both_exhausted);
    RUN_TEST(test_psram_only_no_fallback);
    RUN_TEST(test_psram_first_fallback_internal);
    RUN_TEST(test_psram_only_ok);
    return UNITY_END();
}
