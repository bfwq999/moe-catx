// 响铃状态机判据内核单元测试（moecat-remind T20：AC-37 / AC-38 / AC-39）。
//
// 被测对象：main/alarm/include/alarm_ring.h —— 设备侧响铃编排（alarm_app.cc）与
// 本测试共用同一份判据（clock_lifecycle.h 零依赖内核先例）。

#include <stdlib.h>

#include "alarm_ring.h"
#include "unity.h"

using app::alarm::Entry;
using app::alarm::kMaxEntries;
using app::alarm::kSnoozeMs;
using app::alarm::kToneBird;
using app::alarm::kToneBeep;
using app::alarm::kToneMeow;
using app::alarm::kToneRate;
using app::alarm::PreemptKind;
using app::alarm::RingPhase;
using app::alarm::RingSession;
using app::alarm::SessionBegin;
using app::alarm::SessionCloseByTouch;
using app::alarm::SessionEpisodeTimeout;
using app::alarm::SessionInit;
using app::alarm::SessionShouldRestore;
using app::alarm::ShouldPreempt;
using app::alarm::ShouldRescheduleEntry;
using app::alarm::ToneKindBySound;
using app::alarm::ToneRender;
using app::alarm::ToneSampleCount;

// ── AC-37：到点抢占受理与状态机互斥（睡眠/时钟/充电等既有语义不被破坏）────────

void AC_37_preempt_from_running_and_screen_off_only(void) {
    // 运行二级业务态（钟表 / 会话 / 睡眠 / 音乐 / 空闲）→ 受理。
    TEST_ASSERT_EQUAL_INT(1, ShouldPreempt(PreemptKind::kRunning));
    // 熄屏一级态 → 受理（到点须亮屏响铃）。
    TEST_ASSERT_EQUAL_INT(1, ShouldPreempt(PreemptKind::kScreenOff));
    // 非运行停留态（配网 / 绑定 / 启动 / OTA / 关机 / 低电量 / 故障）→ 不受理。
    TEST_ASSERT_EQUAL_INT(0, ShouldPreempt(PreemptKind::kNo));
}

void AC_37_session_begin_saves_preempted_state(void) {
    RingSession s;
    SessionInit(&s);
    // 受理：进入 RINGING，保存抢占前状态（恢复依据）。
    TEST_ASSERT_EQUAL_INT(1, SessionBegin(&s, PreemptKind::kRunning, 0x102));
    TEST_ASSERT_TRUE(s.phase == RingPhase::kRinging);
    TEST_ASSERT_EQUAL_INT(0, s.snooze_used);
    TEST_ASSERT_EQUAL_INT64(0x102, s.saved_state);
    TEST_ASSERT_TRUE(s.saved_valid);
    TEST_ASSERT_TRUE(SessionShouldRestore(s));

    // 不受理（非运行停留态）：状态机不动、不保存抢占态。
    RingSession s2;
    SessionInit(&s2);
    TEST_ASSERT_EQUAL_INT(0, SessionBegin(&s2, PreemptKind::kNo, 0x102));
    TEST_ASSERT_TRUE(s2.phase == RingPhase::kIdle);
    TEST_ASSERT_FALSE(s2.saved_valid);
    TEST_ASSERT_FALSE(SessionShouldRestore(s2));
}

// ── AC-37：meow/bird 渲染可用性（DEC-13 后转 sound 扩展位，本期不驱动到点提示音）──

void AC_37_tone_meow_bird_render_offline(void) {
    const size_t cap = static_cast<size_t>(kToneRate) * 2;
    auto* buf = static_cast<int16_t*>(malloc(cap * sizeof(int16_t)));
    auto* again = static_cast<int16_t*>(malloc(cap * sizeof(int16_t)));
    TEST_ASSERT_NOT_NULL(buf);
    TEST_ASSERT_NOT_NULL(again);

    // meow：非空、长度符合口径、非全零（内置资源真实发声）、幅度有界。
    const size_t n_meow = ToneRender(kToneMeow, buf, cap);
    TEST_ASSERT_EQUAL_INT((int)ToneSampleCount(kToneMeow), (int)n_meow);
    long peak_meow = 0;
    for (size_t i = 0; i < n_meow; ++i) {
        const long v = abs(static_cast<long>(buf[i]));
        if (v > peak_meow) {
            peak_meow = v;
        }
    }
    TEST_ASSERT_TRUE(peak_meow > 1000);              // 真实发声
    TEST_ASSERT_TRUE(peak_meow < 32767 * 60 / 100);  // 轻柔（≤40% 包络峰 + 波形峰裕量）

    // 确定性：同一 kind 两次渲染逐样本一致（循环播放往返一致）。
    TEST_ASSERT_EQUAL_INT((int)n_meow, (int)ToneRender(kToneMeow, again, cap));
    TEST_ASSERT_EQUAL_MEMORY(buf, again, n_meow * sizeof(int16_t));

    // bird：与 meow 可区分（长度不同 + 峰值不同）。
    const size_t n_bird = ToneRender(kToneBird, again, cap);
    TEST_ASSERT_EQUAL_INT((int)ToneSampleCount(kToneBird), (int)n_bird);
    long peak_bird = 0;
    for (size_t i = 0; i < n_bird; ++i) {
        const long v = abs(static_cast<long>(again[i]));
        if (v > peak_bird) {
            peak_bird = v;
        }
    }
    TEST_ASSERT_TRUE(peak_bird > 1000);
    TEST_ASSERT_TRUE(n_meow != n_bird);
    TEST_ASSERT_TRUE(peak_bird != peak_meow);

    // 未知 kind：回 0（设备侧按错误处理，不发声）。
    TEST_ASSERT_EQUAL_INT(0, (int)ToneRender(7, again, cap));

    // 空 buffer / 零容量防御。
    TEST_ASSERT_EQUAL_INT(0, (int)ToneRender(kToneMeow, nullptr, cap));
    TEST_ASSERT_EQUAL_INT(0, (int)ToneRender(kToneMeow, again, 0));

    // beep（DEC-13 嘀嘀嘀统一到点提示音）：样本数 1.44s、三短音真实发声、确定性、幅度界。
    const size_t n_beep = ToneRender(kToneBeep, again, cap);
    TEST_ASSERT_EQUAL_INT((int)ToneSampleCount(kToneBeep), (int)n_beep);
    TEST_ASSERT_EQUAL_INT((int)(kToneRate * 144 / 100), (int)n_beep);
    long peak_beep = 0;
    size_t nonzero_beep = 0;
    for (size_t i = 0; i < n_beep; ++i) {
        const long v = abs(static_cast<long>(again[i]));
        if (v > peak_beep) {
            peak_beep = v;
        }
        if (v > 0) {
            ++nonzero_beep;
        }
    }
    TEST_ASSERT_TRUE(peak_beep > 1000);              // 真实发声
    TEST_ASSERT_TRUE(peak_beep < 32767 * 60 / 100);  // ≤40% 包络峰 + 波形峰裕量
    // 「嘀嘀嘀」占空结构：非零样本占比 ≈ 50%（3 短音 120ms / 周期 240ms），全零或全非零均错。
    TEST_ASSERT_TRUE(nonzero_beep * 2 > n_beep / 4 && nonzero_beep * 4 < n_beep * 3);
    TEST_ASSERT_EQUAL_INT((int)n_beep, (int)ToneRender(kToneBeep, buf, cap));
    TEST_ASSERT_EQUAL_MEMORY(buf, again, n_beep * sizeof(int16_t));  // 确定性

    // 铃声枚举映射（DM-6：meow 默认 / bird；未知回错误）。
    TEST_ASSERT_EQUAL_INT(kToneMeow, ToneKindBySound("meow"));
    TEST_ASSERT_EQUAL_INT(kToneBird, ToneKindBySound("bird"));
    TEST_ASSERT_EQUAL_INT(kToneMeow, ToneKindBySound(nullptr));
    TEST_ASSERT_EQUAL_INT(kToneMeow, ToneKindBySound(""));
    TEST_ASSERT_EQUAL_INT(-1, ToneKindBySound("rain"));

    free(buf);
    free(again);
}

// ── AC-38：触摸关闭恢复抢占前状态 ────────────────────────────────────────────

void AC_38_touch_close_restores_preempted_state(void) {
    RingSession s;
    SessionInit(&s);
    TEST_ASSERT_EQUAL_INT(1, SessionBegin(&s, PreemptKind::kScreenOff, 0x108));
    // 触摸关闭：结束本轮并指示恢复抢占前状态（kAlarmExit）。
    TEST_ASSERT_EQUAL_INT(1, SessionCloseByTouch(&s));
    TEST_ASSERT_TRUE(s.phase == RingPhase::kIdle);
    TEST_ASSERT_TRUE(SessionShouldRestore(s));       // 抢占前状态已保存 → 恢复
    TEST_ASSERT_EQUAL_INT64(0x108, s.saved_state);
    // 幂等：无响铃轮次再关闭 = 空操作。
    TEST_ASSERT_EQUAL_INT(0, SessionCloseByTouch(&s));
}

// ── AC-38：未关闭 5 分钟重响一次（贪睡恰 1 次），再未关闭本轮结束 ─────────────

void AC_38_snooze_exactly_once_then_round_ends(void) {
    RingSession s;
    SessionInit(&s);
    TEST_ASSERT_EQUAL_INT(1, SessionBegin(&s, PreemptKind::kRunning, 0x100));

    // 第一次 5 分钟未关 → 重响一次（贪睡）。
    TEST_ASSERT_EQUAL_INT(1, SessionEpisodeTimeout(&s));
    TEST_ASSERT_TRUE(s.phase == RingPhase::kSnoozeRinging);
    TEST_ASSERT_EQUAL_INT(1, s.snooze_used);
    TEST_ASSERT_TRUE(SessionShouldRestore(s)); // 仍持有抢占态

    // 第二次 5 分钟仍未关 → 本轮结束（贪睡恰 1 次，不再重响）。
    TEST_ASSERT_EQUAL_INT(0, SessionEpisodeTimeout(&s));
    TEST_ASSERT_TRUE(s.phase == RingPhase::kIdle);

    // 空闲态再超时 = 状态异常（负值）。
    TEST_ASSERT_TRUE(SessionEpisodeTimeout(&s) < 0);

    // 贪睡间隔恰为 5 分钟。
    TEST_ASSERT_EQUAL_INT64(((int64_t)5) * 60 * 1000, kSnoozeMs);
}

void AC_38_touch_after_snooze_still_closes_round(void) {
    RingSession s;
    SessionInit(&s);
    TEST_ASSERT_EQUAL_INT(1, SessionBegin(&s, PreemptKind::kRunning, 0x101));
    TEST_ASSERT_EQUAL_INT(1, SessionEpisodeTimeout(&s)); // 进入贪睡重响
    // 贪睡重响期间触摸关闭：同样结束本轮并恢复。
    TEST_ASSERT_EQUAL_INT(1, SessionCloseByTouch(&s));
    TEST_ASSERT_TRUE(SessionShouldRestore(s));
}

// ── AC-38 / AC-36：轮次结束后的重排程判定 ────────────────────────────────────

void AC_38_reschedule_repeat_entry_only_after_round(void) {
    Entry e{};
    e.slot = 0;
    e.hour = 7;
    e.minute = 30;
    e.repeat = 31;
    e.enabled = 1;
    // repeat 条目：响过一轮后本地重算下一次触发。
    TEST_ASSERT_TRUE(ShouldRescheduleEntry(e, true));
    // 单次条目：响过即止（design §3.1：仅对 repeat 条目重算）。
    e.repeat = 0;
    TEST_ASSERT_FALSE(ShouldRescheduleEntry(e, true));
    TEST_ASSERT_TRUE(ShouldRescheduleEntry(e, false));
    // 停用条目：不排程（DM-7）。
    e.repeat = 127;
    e.enabled = 0;
    TEST_ASSERT_FALSE(ShouldRescheduleEntry(e, false));
}

void setUp(void) {}
void tearDown(void) {}

// AC-27 / AC-37 / AC-42 / AC-45（DEC-13）：嘀嘀嘀 kToneBeep 合成判据——
// 三类提醒离线到点统一提示音；闹钟 sound 字段转扩展位，不驱动设备到点铃声。
static void AC_27_37_42_45_tone_beep_render_offline(void) {
    constexpr size_t kCap = static_cast<size_t>(kToneRate) * 2;
    static int16_t buf[kCap];
    static int16_t again[kCap];
    const size_t n_beep = ToneRender(kToneBeep, buf, kCap);
    TEST_ASSERT_EQUAL_INT((int)ToneSampleCount(kToneBeep), (int)n_beep);
    TEST_ASSERT_EQUAL_INT((int)(kToneRate * 144 / 100), (int)n_beep);
    long peak_beep = 0;
    size_t nonzero_beep = 0;
    for (size_t i = 0; i < n_beep; ++i) {
        const long v = abs(static_cast<long>(buf[i]));
        if (v > peak_beep) {
            peak_beep = v;
        }
        if (v > 0) {
            ++nonzero_beep;
        }
    }
    TEST_ASSERT_TRUE(peak_beep > 1000);
    TEST_ASSERT_TRUE(peak_beep < 32767 * 60 / 100);
    TEST_ASSERT_TRUE(nonzero_beep * 2 > n_beep / 4 && nonzero_beep * 4 < n_beep * 3);
    TEST_ASSERT_EQUAL_INT((int)n_beep, (int)ToneRender(kToneBeep, again, kCap));
    TEST_ASSERT_EQUAL_MEMORY(buf, again, n_beep * sizeof(int16_t));
    // 与 meow/bird 可区分（长度不同）。
    TEST_ASSERT_TRUE(n_beep != ToneSampleCount(kToneMeow));
    TEST_ASSERT_TRUE(n_beep != ToneSampleCount(kToneBird));
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(AC_37_preempt_from_running_and_screen_off_only);
    RUN_TEST(AC_37_session_begin_saves_preempted_state);
    RUN_TEST(AC_37_tone_meow_bird_render_offline);
    RUN_TEST(AC_27_37_42_45_tone_beep_render_offline);
    RUN_TEST(AC_38_touch_close_restores_preempted_state);
    RUN_TEST(AC_38_snooze_exactly_once_then_round_ends);
    RUN_TEST(AC_38_touch_after_snooze_still_closes_round);
    RUN_TEST(AC_38_reschedule_repeat_entry_only_after_round);
    return UNITY_END();
}
