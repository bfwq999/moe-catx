/* test_dh_takeover_owner.cc — 数字人接管归属（owner）决策纯逻辑单测（host CTest，
 * REQ-20.6 / AC-40 / AC-42 / AC-43 / AC-44 / AC-45）。
 *
 * 断言指向产出值（新归属 / 是否起交还定时器 / 是否交还），逐行覆盖 design §14.8 决策表：
 * 会话期激活不定时交还（口型可见的前提）、非会话态临时呈现按时交还、会话结束才交还、
 * 手动接管优先。禁止以过程日志当判据。 */
#include "unity.h"
#include "dh_takeover_owner.h"

void setUp(void) {}
void tearDown(void) {}

/* 决策表行 1：NONE + 非会话激活 ⇒ TEMP，且**起**固定时长交还定时器（AC-42）。 */
void activate_outside_session_arms_return_timer(void) {
    int arm = -1;
    dh_owner_t n = dh_takeover_on_activate(DH_OWNER_NONE, 0, &arm);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_TEMP, n);
    TEST_ASSERT_EQUAL_INT(1, arm);
}

/* 决策表行 2：NONE + 会话中激活 ⇒ SESSION，且**不起**交还定时器（AC-40 核心：
 * 播报全程在屏，RenderTask 持续 tick，口型才跟语音动）。 */
void activate_in_session_does_not_arm_return_timer(void) {
    int arm = -1;
    dh_owner_t n = dh_takeover_on_activate(DH_OWNER_NONE, 1, &arm);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_SESSION, n);
    TEST_ASSERT_EQUAL_INT(0, arm);
}

/* 决策表行 3：TEMP + 会话中激活 ⇒ 升为 SESSION 且不起定时器（在途定时器由调用方 stop）。 */
void temp_upgrades_to_session_when_chat_starts(void) {
    int arm = -1;
    dh_owner_t n = dh_takeover_on_activate(DH_OWNER_TEMP, 1, &arm);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_SESSION, n);
    TEST_ASSERT_EQUAL_INT(0, arm);
}

/* 决策表行 4：SESSION + 会话中再次激活 ⇒ 保持 SESSION，不起定时器（会话内情绪切换不改变
 * 在屏状态；本行正是「播报中段不被 3s 撤下」的重复激活场景）。 */
void repeated_activate_in_session_keeps_session(void) {
    int arm = -1;
    dh_owner_t n = dh_takeover_on_activate(DH_OWNER_SESSION, 1, &arm);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_SESSION, n);
    TEST_ASSERT_EQUAL_INT(0, arm);
}

/* 决策表行 5：MANUAL + 任意激活 ⇒ 保持 MANUAL，不起定时器（AC-44：手动接管不被改写）。 */
void manual_owner_not_overwritten_by_emote(void) {
    int arm_in = -1, arm_out = -1;
    dh_owner_t a = dh_takeover_on_activate(DH_OWNER_MANUAL, 1, &arm_in);
    dh_owner_t b = dh_takeover_on_activate(DH_OWNER_MANUAL, 0, &arm_out);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_MANUAL, a);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_MANUAL, b);
    TEST_ASSERT_EQUAL_INT(0, arm_in);
    TEST_ASSERT_EQUAL_INT(0, arm_out);
}

/* 决策表行 6/7：定时器到点仅 TEMP 交还；SESSION/MANUAL/NONE 均不交还（AC-40/42/44）。 */
void return_timer_only_releases_temp_owner(void) {
    TEST_ASSERT_EQUAL_INT(1, dh_takeover_on_return_timer(DH_OWNER_TEMP));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_return_timer(DH_OWNER_SESSION));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_return_timer(DH_OWNER_MANUAL));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_return_timer(DH_OWNER_NONE));
}

/* 决策表行 8/9：会话结束仅 SESSION 交还；MANUAL 保持接管（AC-43/44）。 */
void session_end_only_releases_session_owner(void) {
    TEST_ASSERT_EQUAL_INT(1, dh_takeover_on_session_end(DH_OWNER_SESSION));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_session_end(DH_OWNER_MANUAL));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_session_end(DH_OWNER_TEMP));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_session_end(DH_OWNER_NONE));
}

/* 决策表行 10/11：手动 on ⇒ MANUAL；手动 off ⇒ NONE（无条件交还、归零）。 */
void manual_on_and_off_set_owner(void) {
    TEST_ASSERT_EQUAL_INT(DH_OWNER_MANUAL, dh_takeover_on_manual_on());
    TEST_ASSERT_EQUAL_INT(DH_OWNER_NONE, dh_takeover_on_manual_off());
}

/* 边界：arm_return_timer 传 NULL 不得崩溃，且归属判定不受影响。 */
void null_arm_output_is_safe(void) {
    TEST_ASSERT_EQUAL_INT(DH_OWNER_SESSION, dh_takeover_on_activate(DH_OWNER_NONE, 1, 0));
    TEST_ASSERT_EQUAL_INT(DH_OWNER_TEMP, dh_takeover_on_activate(DH_OWNER_NONE, 0, 0));
}

/* 边界：非法 owner 值（越界枚举）须按「非 MANUAL」安全处理，不误判为手动接管而卡死画面。 */
void invalid_owner_falls_back_safely(void) {
    const dh_owner_t bogus = static_cast<dh_owner_t>(99);
    int arm = -1;
    dh_owner_t n = dh_takeover_on_activate(bogus, 1, &arm);
    TEST_ASSERT_EQUAL_INT(DH_OWNER_SESSION, n);   /* 会话中：归一为 SESSION */
    TEST_ASSERT_EQUAL_INT(0, arm);
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_return_timer(bogus));
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_session_end(bogus));
}

/* 端到端因果（AC-41 的纯逻辑侧）：会话中激活 → 播报窗口内定时器到点也不撤画面
 * → 会话结束才交还。即「播报全程在屏 ⇒ 口型事件有人消费」的因果链。 */
void session_takeover_survives_return_timer_until_session_end(void) {
    int arm = -1;
    dh_owner_t owner = DH_OWNER_NONE;
    owner = dh_takeover_on_activate(owner, 1, &arm);           /* 会话中激活 */
    TEST_ASSERT_EQUAL_INT(DH_OWNER_SESSION, owner);
    TEST_ASSERT_EQUAL_INT(0, arm);
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_return_timer(owner)); /* 播报中定时器到点：不撤 */
    TEST_ASSERT_EQUAL_INT(1, dh_takeover_on_session_end(owner));  /* 会话结束：交还 */
    owner = dh_takeover_on_manual_off();
    TEST_ASSERT_EQUAL_INT(0, dh_takeover_on_session_end(owner));  /* 归零后不再重复交还 */
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(activate_outside_session_arms_return_timer);
    RUN_TEST(activate_in_session_does_not_arm_return_timer);
    RUN_TEST(temp_upgrades_to_session_when_chat_starts);
    RUN_TEST(repeated_activate_in_session_keeps_session);
    RUN_TEST(manual_owner_not_overwritten_by_emote);
    RUN_TEST(return_timer_only_releases_temp_owner);
    RUN_TEST(session_end_only_releases_session_owner);
    RUN_TEST(manual_on_and_off_set_owner);
    RUN_TEST(null_arm_output_is_safe);
    RUN_TEST(invalid_owner_falls_back_safely);
    RUN_TEST(session_takeover_survives_return_timer_until_session_end);
    return UNITY_END();
}
