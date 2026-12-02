// test_theme_slot.cc — V15 主题双槽纯逻辑 host 单测（specs/digital-human REQ-13/14/15，AC-26）。
//
// host 纯逻辑测试（PC gcc + Unity + CTest，秒级反馈、无需 QEMU）：直接包含 theme_slot.h
// （无 RTOS / 无显示依赖）。覆盖槽值合法/归一/备份槽互反/路径生成（含截断）/更新
// 状态机迁移与终态。对应 specs/digital-human REQ-13.1 / REQ-14.3 / REQ-15.4、design §15.2。
//
// 运行：ctest --test-dir <build> -R theme_slot --output-on-failure

#include "unity.h"

#include <cstring>

#include "theme_slot.h"

// ── 槽值合法性与归一 ────────────────────────────────────────────────
static void slot_valid_accepts_only_0_and_1(void) {
    TEST_ASSERT_TRUE(dh_slot_valid(0));
    TEST_ASSERT_TRUE(dh_slot_valid(1));
    TEST_ASSERT_FALSE(dh_slot_valid(-1));
    TEST_ASSERT_FALSE(dh_slot_valid(2));
    TEST_ASSERT_FALSE(dh_slot_valid(0x7fffffff));
}

static void slot_normalize_falls_back_to_factory_slot_0(void) {
    TEST_ASSERT_EQUAL_INT(0, dh_slot_normalize(0));
    TEST_ASSERT_EQUAL_INT(1, dh_slot_normalize(1));
    TEST_ASSERT_EQUAL_INT(0, dh_slot_normalize(-1));  // NVS 被踩野值
    TEST_ASSERT_EQUAL_INT(0, dh_slot_normalize(2));
    TEST_ASSERT_EQUAL_INT(0, dh_slot_normalize(0x7fffffff));
}

static void slot_standby_is_complement_and_wildcard_safe(void) {
    TEST_ASSERT_EQUAL_INT(1, dh_slot_standby(0));
    TEST_ASSERT_EQUAL_INT(0, dh_slot_standby(1));
    // 野值：先归一为出厂槽 0，再取反 → 备份槽 1（不得把野值直接当成合法活动槽）。
    TEST_ASSERT_EQUAL_INT(1, dh_slot_standby(7));
    TEST_ASSERT_EQUAL_INT(1, dh_slot_standby(-3));
    // 互反：连续两次取反回到原槽。
    TEST_ASSERT_EQUAL_INT(0, dh_slot_standby(dh_slot_standby(0)));
    TEST_ASSERT_EQUAL_INT(1, dh_slot_standby(dh_slot_standby(1)));
}

// ── 路径生成 ────────────────────────────────────────────────────────
static void slot_path_builds_expected_paths(void) {
    char p[128] = {0};
    dh_slot_path(0, p, sizeof(p));
    TEST_ASSERT_EQUAL_STRING("/assets/xiaozhi/0/emote.bin", p);
    dh_slot_path(1, p, sizeof(p));
    TEST_ASSERT_EQUAL_STRING("/assets/xiaozhi/1/emote.bin", p);
    dh_slot_path(9, p, sizeof(p));  // 非法槽归一为 0
    TEST_ASSERT_EQUAL_STRING("/assets/xiaozhi/0/emote.bin", p);
}

static void slot_path_truncates_safely_with_small_buffer(void) {
    char tiny[20] = {0};
    dh_slot_path(0, tiny, sizeof(tiny));
    // 要求：截断但必须 NUL 结尾且不越界（std snprintf 语义：写入 n-1 字符 + '\0'）。
    TEST_ASSERT_EQUAL_INT(19, (int)strlen(tiny));
    TEST_ASSERT_EQUAL_STRING("/assets/xiaozhi/0/e", tiny);
    dh_slot_path(0, nullptr, 16);  // nullptr 不崩
    char zero[8] = {0};
    dh_slot_path(0, zero, 0);      // n=0 不写
    TEST_ASSERT_EQUAL_INT(0, (int)strlen(zero));
}

// ── 更新状态机（design §15.4）────────────────────────────────────────
static void update_state_happy_path_reaches_done(void) {
    DhUpdateState s = DH_UPD_IDLE;
    s = dh_update_next_state(s, DH_UPD_EV_START);
    TEST_ASSERT_EQUAL_INT(DH_UPD_DOWNLOADING, s);
    s = dh_update_next_state(s, DH_UPD_EV_DOWNLOADED);
    TEST_ASSERT_EQUAL_INT(DH_UPD_VERIFYING, s);
    s = dh_update_next_state(s, DH_UPD_EV_VERIFIED);
    TEST_ASSERT_EQUAL_INT(DH_UPD_COMMITTING, s);
    s = dh_update_next_state(s, DH_UPD_EV_COMMITTED);
    TEST_ASSERT_EQUAL_INT(DH_UPD_DONE, s);
}

static void update_state_fail_event_from_any_stage_reaches_failed(void) {
    const DhUpdateState stages[] = {
        DH_UPD_IDLE, DH_UPD_DOWNLOADING, DH_UPD_VERIFYING, DH_UPD_COMMITTING,
    };
    for (DhUpdateState st : stages) {
        TEST_ASSERT_EQUAL_INT(DH_UPD_FAILED, dh_update_next_state(st, DH_UPD_EV_FAIL));
    }
}

static void update_state_final_states_ignore_further_events(void) {
    const DhUpdateState finals[] = {DH_UPD_DONE, DH_UPD_FAILED};
    const DhUpdateEvent events[] = {
        DH_UPD_EV_START, DH_UPD_EV_DOWNLOADED, DH_UPD_EV_VERIFIED,
        DH_UPD_EV_COMMITTED, DH_UPD_EV_FAIL,
    };
    for (DhUpdateState fin : finals) {
        for (DhUpdateEvent ev : events) {
            TEST_ASSERT_EQUAL_INT(fin, dh_update_next_state(fin, ev));
        }
    }
}

static void update_state_out_of_order_events_do_not_advance(void) {
    TEST_ASSERT_EQUAL_INT(DH_UPD_IDLE, dh_update_next_state(DH_UPD_IDLE, DH_UPD_EV_VERIFIED));
    TEST_ASSERT_EQUAL_INT(DH_UPD_DOWNLOADING,
                          dh_update_next_state(DH_UPD_DOWNLOADING, DH_UPD_EV_START));
    TEST_ASSERT_EQUAL_INT(DH_UPD_DOWNLOADING,
                          dh_update_next_state(DH_UPD_DOWNLOADING, DH_UPD_EV_COMMITTED));
}

// Unity 生命周期桩（vanilla Unity 要求定义）。
void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(slot_valid_accepts_only_0_and_1);
    RUN_TEST(slot_normalize_falls_back_to_factory_slot_0);
    RUN_TEST(slot_standby_is_complement_and_wildcard_safe);
    RUN_TEST(slot_path_builds_expected_paths);
    RUN_TEST(slot_path_truncates_safely_with_small_buffer);
    RUN_TEST(update_state_happy_path_reaches_done);
    RUN_TEST(update_state_fail_event_from_any_stage_reaches_failed);
    RUN_TEST(update_state_final_states_ignore_further_events);
    RUN_TEST(update_state_out_of_order_events_do_not_advance);
    return UNITY_END();
}
