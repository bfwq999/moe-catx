// test_alarm_loop.cc — 闹钟在线循环叫床判据内核 host 单测（moecat-remind 第 7 轮 / AC-47）。
//
// 被测：main/alarm/include/alarm_loop.h（零依赖内核，设备侧与 host 测试共用同一份代码）。
// 判停口径（design §3.5 / DEC-15 用户裁定）：15s 重发节奏、5 分钟上限、唤醒词/触摸判停、
// 同一时刻单活跃循环。

#include <cstdint>

#include "alarm_loop.h"
#include "unity.h"

using app::alarm::kLoopEpisodeMs;
using app::alarm::kLoopResendMs;
using app::alarm::LoopAction;
using app::alarm::LoopOnTick;
using app::alarm::LoopOnUserRespond;
using app::alarm::LoopSession;
using app::alarm::LoopStart;
using app::alarm::LoopStop;

void setUp(void) {}
void tearDown(void) {}

// ── 参数常量（AC-47 用户裁定：15 秒 / 5 分钟）────────────────────────────────

void AC_47_loop_constants_match_user_decision(void) {
    TEST_ASSERT_EQUAL_INT64(15000, kLoopResendMs);   // 重发间隔 15 秒
    TEST_ASSERT_EQUAL_INT64(300000, kLoopEpisodeMs); // 上限 5 分钟
}

// ── 起循环（首叫计一次发送）────────────────────────────────────────────────

void AC_47_loop_start_marks_active_and_counts_first_send(void) {
    LoopSession s;
    TEST_ASSERT_FALSE(s.active);
    LoopStart(&s, 1000000);
    TEST_ASSERT_TRUE(s.active);
    TEST_ASSERT_EQUAL_INT(1, s.sends);            // 首叫即第 1 次发送
    TEST_ASSERT_EQUAL_INT64(1000000, s.start_ms);
    TEST_ASSERT_EQUAL_INT64(1000000, s.last_send_ms);
}

// ── 周期步进判停（节奏 / 上限）─────────────────────────────────────────────

void AC_47_tick_before_15s_is_silent_wait(void) {
    LoopSession s;
    LoopStart(&s, 0);
    // 距上次发送 14.999s：未到 15s 节奏，不重发（也不停）。
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, 14999));
    TEST_ASSERT_TRUE(s.active);
}

void AC_47_tick_at_15s_resends(void) {
    LoopSession s;
    LoopStart(&s, 0);
    TEST_ASSERT_EQUAL(LoopAction::kResend, LoopOnTick(s, 15000));   // 恰 15s：重发
    TEST_ASSERT_EQUAL(LoopAction::kResend, LoopOnTick(s, 30000));   // 累计两拍仍重发
    TEST_ASSERT_TRUE(s.active);
}

void AC_47_tick_at_5min_cap_stops(void) {
    LoopSession s;
    LoopStart(&s, 0);
    // 到 5 分钟上限：判停（调用方据此静默收尾、不进响铃态）。
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, kLoopEpisodeMs));
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, kLoopEpisodeMs + 1)); // 越上限同理
}

void AC_47_resend_within_cap_before_deadline(void) {
    LoopSession s;
    LoopStart(&s, 0);
    // 上限前（< 5 分钟）仍应重发。
    TEST_ASSERT_EQUAL(LoopAction::kResend, LoopOnTick(s, kLoopEpisodeMs - 1));
}

// ── 重发后节奏基准刷新 ────────────────────────────────────────────────────

void AC_47_mark_sent_refreshes_cadence_and_counts(void) {
    LoopSession s;
    LoopStart(&s, 0);
    LoopMarkSent(&s, 15000);  // 第 2 次发送
    TEST_ASSERT_EQUAL(2, s.sends);
    TEST_ASSERT_EQUAL_INT64(15000, s.last_send_ms);
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, 15000 + 14999)); // 新基准 14.999s 内不重发
    TEST_ASSERT_EQUAL(LoopAction::kResend, LoopOnTick(s, 15000 + 15000));
}

// ── 用户回应判停（唤醒词 / 触摸）──────────────────────────────────────────

void AC_47_user_response_stops_loop(void) {
    LoopSession s;
    LoopStart(&s, 0);
    TEST_ASSERT_TRUE(LoopOnUserRespond(&s));   // 有活跃循环 → 停并返回 true
    TEST_ASSERT_FALSE(s.active);
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, 600000)); // 停后步进恒静默
    TEST_ASSERT_FALSE(LoopOnUserRespond(&s));  // 再回应：无活跃循环 → false
}

// ── 非活跃会话步进恒停（判停后残余步进防御）────────────────────────────────

void AC_47_inactive_session_tick_always_stops(void) {
    LoopSession s;  // 从未启动
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, 0));
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, 600000));
    LoopStop(&s);
    TEST_ASSERT_EQUAL(LoopAction::kStop, LoopOnTick(s, 600000));
}

// ── 单活跃循环（停旧起新：重置即覆盖旧会话）────────────────────────────────

void AC_47_restart_replaces_previous_session(void) {
    LoopSession s;
    LoopStart(&s, 0);
    LoopStop(&s);
    LoopStart(&s, 500000);  // 新到点停旧起新：状态整体重置
    TEST_ASSERT_TRUE(s.active);
    TEST_ASSERT_EQUAL_INT64(500000, s.start_ms);
    TEST_ASSERT_EQUAL_INT(1, s.sends);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(AC_47_loop_constants_match_user_decision);
    RUN_TEST(AC_47_loop_start_marks_active_and_counts_first_send);
    RUN_TEST(AC_47_tick_before_15s_is_silent_wait);
    RUN_TEST(AC_47_tick_at_15s_resends);
    RUN_TEST(AC_47_tick_at_5min_cap_stops);
    RUN_TEST(AC_47_resend_within_cap_before_deadline);
    RUN_TEST(AC_47_mark_sent_refreshes_cadence_and_counts);
    RUN_TEST(AC_47_user_response_stops_loop);
    RUN_TEST(AC_47_inactive_session_tick_always_stops);
    RUN_TEST(AC_47_restart_replaces_previous_session);
    return UNITY_END();
}
