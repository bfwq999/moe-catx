// test_pomodoro_core.cc — 番茄钟判据内核 host 单元测试（moecat-remind 第 5 轮 / T4）。
//
// 覆盖对象：main/alarm/include/pomodoro_core.h（零依赖判据内核，与设备侧共用同一份代码）：
//   · AC-44 —— config 校验（档位/轮次）/ JSON 编解码往返 / 损坏整体拒绝
//   · AC-45 —— start/stop 运行控制（幂等）/ 阶段切换本地推算 / 轮次推进 / 第 rounds 轮即停
//   · AC-46 —— Tick 事件产出（phase_ended 阶段提醒 / finished 完成 / remaining 倒计时）
// 用法：统一入口 test/run_all_host_tests.sh alarm（无需 IDF 环境）。

#include "pomodoro_core.h"

#include <cstring>
#include <string>

#include "unity.h"

using app::pomodoro::Config;
using app::pomodoro::DecodeJson;
using app::pomodoro::EncodeJson;
using app::pomodoro::kDone;
using app::pomodoro::kFocus;
using app::pomodoro::kIdle;
using app::pomodoro::kRest;
using app::pomodoro::RemainingSec;
using app::pomodoro::RunState;
using app::pomodoro::Start;
using app::pomodoro::Stop;
using app::pomodoro::Tick;
using app::pomodoro::Validate;

void setUp(void) {}
void tearDown(void) {}

constexpr int64_t kNow = 1763000000000LL;
constexpr int64_t kMin = 60 * 1000;

static Config MakeConfig(int focus = 25, int rest = 5, int rounds = 4) {
    Config c;
    c.focus_minutes = focus;
    c.rest_minutes = rest;
    c.rounds = rounds;
    return c;
}

// ── AC-44：config 校验与 JSON ───────────────────────────────────────────────

static void test_ac44_validate_choices(void) {
    TEST_ASSERT_TRUE(Validate(MakeConfig(15, 5, 1)));
    TEST_ASSERT_TRUE(Validate(MakeConfig(45, 10, 10)));
    // focus 仅 15/25/45。
    TEST_ASSERT_FALSE(Validate(MakeConfig(20, 5, 4)));
    TEST_ASSERT_FALSE(Validate(MakeConfig(0, 5, 4)));
    TEST_ASSERT_FALSE(Validate(MakeConfig(60, 5, 4)));
    // rest 仅 5/10。
    TEST_ASSERT_FALSE(Validate(MakeConfig(25, 3, 4)));
    TEST_ASSERT_FALSE(Validate(MakeConfig(25, 15, 4)));
    // rounds 1–10。
    TEST_ASSERT_FALSE(Validate(MakeConfig(25, 5, 0)));
    TEST_ASSERT_FALSE(Validate(MakeConfig(25, 5, 11)));
}

static void test_ac44_json_round_trip(void) {
    char buf[256];
    TEST_ASSERT_TRUE(EncodeJson(MakeConfig(45, 10, 3), buf, sizeof(buf)) > 0);
    Config out;
    TEST_ASSERT_EQUAL(0, DecodeJson(buf, &out));
    TEST_ASSERT_EQUAL(45, out.focus_minutes);
    TEST_ASSERT_EQUAL(10, out.rest_minutes);
    TEST_ASSERT_EQUAL(3, out.rounds);
}

static void test_ac44_json_rejects_broken_shapes(void) {
    Config out;
    TEST_ASSERT_EQUAL(-1, DecodeJson("not json", &out));
    // 缺键（无 rounds）。
    TEST_ASSERT_EQUAL(-1, DecodeJson("{\"focus_minutes\":25,\"rest_minutes\":5}", &out));
    // 空对象（缺键）。
    TEST_ASSERT_EQUAL(-1, DecodeJson("{}", &out));
    // 尾部多余字符。
    TEST_ASSERT_EQUAL(-1, DecodeJson("{\"focus_minutes\":25,\"rest_minutes\":5,\"rounds\":4} x", &out));
    // 字段越界（focus 20 不在档位集）。
    TEST_ASSERT_EQUAL(-2, DecodeJson("{\"focus_minutes\":20,\"rest_minutes\":5,\"rounds\":4}", &out));
    // 未知键容错。
    TEST_ASSERT_EQUAL(0, DecodeJson(
        "{\"focus_minutes\":25,\"rest_minutes\":5,\"rounds\":4,\"extra\":{\"a\":1}}", &out));
}

// ── AC-44：start/stop 运行控制（DEC-12c）────────────────────────────────────

static void test_ac44_start_from_idle_and_idempotent(void) {
    RunState s;
    TEST_ASSERT_EQUAL(1, Start(&s, MakeConfig(25, 5, 4), kNow));
    TEST_ASSERT_EQUAL(kFocus, s.phase);
    TEST_ASSERT_EQUAL(1, s.round);
    TEST_ASSERT_EQUAL(kNow + 25 * kMin, s.phase_end_ms);
    // 运行中重复 start：幂等收下（不重启、不改阶段终点）。
    TEST_ASSERT_EQUAL(0, Start(&s, MakeConfig(45, 10, 4), kNow + 1000));
    TEST_ASSERT_EQUAL(kFocus, s.phase);
    TEST_ASSERT_EQUAL(kNow + 25 * kMin, s.phase_end_ms);
    // 本地配置非法拒启。
    RunState s2;
    TEST_ASSERT_EQUAL(-1, Start(&s2, MakeConfig(20, 5, 4), kNow));
    TEST_ASSERT_EQUAL(kIdle, s2.phase);
}

static void test_ac44_stop_terminates_any_phase(void) {
    RunState s;
    Start(&s, MakeConfig(), kNow);
    Stop(&s);
    TEST_ASSERT_EQUAL(kIdle, s.phase);
    TEST_ASSERT_EQUAL(0, s.round);
    TEST_ASSERT_EQUAL(0, RemainingSec(s, kNow));
    // 空闲态重复 stop：幂等。
    Stop(&s);
    TEST_ASSERT_EQUAL(kIdle, s.phase);
}

// ── AC-45：阶段切换本地推算 / 轮次推进 / 第 rounds 轮即停 ───────────────────

static void test_ac45_tick_phase_chain_and_rounds(void) {
    RunState s;
    TEST_ASSERT_EQUAL(1, Start(&s, MakeConfig(25, 5, 4), kNow));
    // 阶段中 tick：无事件。
    app::pomodoro::TickResult ev;
    TEST_ASSERT_FALSE(Tick(&s, kNow + 10 * kMin, &ev));
    // 专注归零 → 休息（同轮），phase_end 接续 rest。
    TEST_ASSERT_TRUE(Tick(&s, kNow + 25 * kMin, &ev));
    TEST_ASSERT_TRUE(ev.phase_changed);
    TEST_ASSERT_TRUE(ev.phase_ended);
    TEST_ASSERT_FALSE(ev.finished);
    TEST_ASSERT_EQUAL(kRest, ev.to);
    TEST_ASSERT_EQUAL(kNow + 30 * kMin, s.phase_end_ms);
    // 休息归零（round<rounds）→ 下一轮专注、轮次 +1（AC-18）。
    TEST_ASSERT_TRUE(Tick(&s, kNow + 30 * kMin, &ev));
    TEST_ASSERT_EQUAL(kFocus, ev.to);
    TEST_ASSERT_EQUAL(2, s.round);
    TEST_ASSERT_EQUAL(kNow + 55 * kMin, s.phase_end_ms);
}

static void test_ac45_last_rest_end_finishes_and_keeps_round(void) {
    RunState s;
    Start(&s, MakeConfig(25, 5, 2), kNow);
    // 第 1 轮专注 → 休息。
    app::pomodoro::TickResult ev;
    TEST_ASSERT_TRUE(Tick(&s, kNow + 25 * kMin, &ev));
    // 第 1 轮休息归零 → 第 2 轮专注。
    TEST_ASSERT_TRUE(Tick(&s, kNow + 30 * kMin, &ev));
    TEST_ASSERT_EQUAL(2, s.round);
    // 第 2 轮专注归零 → 休息。
    TEST_ASSERT_TRUE(Tick(&s, kNow + 55 * kMin, &ev));
    TEST_ASSERT_EQUAL(kRest, s.phase);
    // 第 2 轮休息归零 → kDone：finished 事件、计时停止、轮次保持（AC-18）。
    TEST_ASSERT_TRUE(Tick(&s, kNow + 60 * kMin, &ev));
    TEST_ASSERT_TRUE(ev.finished);
    TEST_ASSERT_EQUAL(kDone, s.phase);
    TEST_ASSERT_EQUAL(2, s.round);
    TEST_ASSERT_EQUAL(0, RemainingSec(s, kNow + 61 * kMin));
    // kDone 再 tick：无事件。
    TEST_ASSERT_FALSE(Tick(&s, kNow + 90 * kMin, &ev));
}

static void test_ac46_remaining_counts_up_ceil(void) {
    RunState s;
    Start(&s, MakeConfig(25, 5, 4), kNow);
    // 恰 start：剩余 25:00。
    TEST_ASSERT_EQUAL(25 * 60, RemainingSec(s, kNow));
    // 25 分减 1.5s：显示 00:02（向上取整）。
    TEST_ASSERT_EQUAL(2, RemainingSec(s, kNow + 25 * kMin - 1500));
    // 归零后：0。
    TEST_ASSERT_EQUAL(0, RemainingSec(s, kNow + 25 * kMin));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ac44_validate_choices);
    RUN_TEST(test_ac44_json_round_trip);
    RUN_TEST(test_ac44_json_rejects_broken_shapes);
    RUN_TEST(test_ac44_start_from_idle_and_idempotent);
    RUN_TEST(test_ac44_stop_terminates_any_phase);
    RUN_TEST(test_ac45_tick_phase_chain_and_rounds);
    RUN_TEST(test_ac45_last_rest_end_finishes_and_keeps_round);
    RUN_TEST(test_ac46_remaining_counts_up_ceil);
    return UNITY_END();
}
