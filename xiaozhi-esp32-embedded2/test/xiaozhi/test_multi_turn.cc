// 20261108_multi-turn-chat（AC-53/55/56）：会话内连续多轮聆听——轮次决策表 host 单测。
// 被测对象：main/xiaozhi/include/turn_gate.h（零依赖 inline 决策函数）。
// 契约：specify/xiaozhi-esp32-embedded2-api.md §1.22、design.md §3.1；
// DEC-1 auto 判句归服务端、DEC-2 续听就地触发、DEC-3 告别走既有收尾。
#include <unity.h>
#include "turn_gate.h"

using app::DecideAfterTtsStop;
using app::TurnAction;

void setUp(void) {}
void tearDown(void) {}

static void assert_action(TurnAction expect, TurnAction actual) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expect), static_cast<int>(actual));
}

// AC-53/55：一轮播报结束（无告别挂起）⇒ 重开一轮聆听；连续多轮成立（每轮同口径）。
void test_ac53_ac55_tts_stop_relisten(void) {
    assert_action(TurnAction::kRelisten, DecideAfterTtsStop(true, false));
}

// AC-55/DEC-3：服务端已请求结束会话（告别语播完）⇒ 走既有收尾，不续听。
void test_ac55_server_end_after_tts_stop_ends_session(void) {
    assert_action(TurnAction::kEndSession, DecideAfterTtsStop(true, true));
}

// AC-56：会话未在运行态 ⇒ 不动作（既不续听也不结束，无播报轮次亦然）。
void test_ac56_not_running_is_ignore(void) {
    assert_action(TurnAction::kIgnore, DecideAfterTtsStop(false, false));
    assert_action(TurnAction::kIgnore, DecideAfterTtsStop(false, true));
}

// AC-53：决策表穷尽且互斥——relisten 与 end_session 不可能同时成立。
void test_ac53_decision_table_exclusive(void) {
    TEST_ASSERT_TRUE(static_cast<int>(TurnAction::kRelisten) !=
                     static_cast<int>(TurnAction::kEndSession));
    TEST_ASSERT_TRUE(static_cast<int>(TurnAction::kRelisten) !=
                     static_cast<int>(TurnAction::kIgnore));
    TEST_ASSERT_TRUE(static_cast<int>(TurnAction::kEndSession) !=
                     static_cast<int>(TurnAction::kIgnore));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ac53_ac55_tts_stop_relisten);
    RUN_TEST(test_ac55_server_end_after_tts_stop_ends_session);
    RUN_TEST(test_ac56_not_running_is_ignore);
    RUN_TEST(test_ac53_decision_table_exclusive);
    return UNITY_END();
}
