// test_reminder_core.cc — 自定义提醒判据内核 host 单元测试（moecat-remind 第 5 轮 / T3）。
//
// 覆盖对象：main/alarm/include/reminder_core.h（零依赖判据内核，与设备侧共用同一份代码）：
//   · AC-41 —— add/update/delete 槽位分配与非法参数拒改副本 / ≤10 上限 / C-9 字段校验
//   · AC-42 —— interval+生效时间段+重复日本地推算 / 到点网格匹配 / sync 全量覆盖
//   · AC-43 —— reminders.json 编解码往返 / 损坏整体拒绝 / DM-7.1 形状
// 用法：统一入口 test/run_all_host_tests.sh alarm（无需 IDF 环境）。

#include "reminder_core.h"

#include <cstring>
#include <string>

#include "unity.h"

using app::reminder::Add;
using app::reminder::AllocSlot;
using app::reminder::DecodeJson;
using app::reminder::EncodeJson;
using app::reminder::Entry;
using app::reminder::FindBySlot;
using app::reminder::FormatHHMM;
using app::reminder::kContentMax;
using app::reminder::kErrDays;
using app::reminder::kErrEnabled;
using app::reminder::kErrFull;
using app::reminder::kErrInterval;
using app::reminder::kErrNoSlot;
using app::reminder::kErrSlotDup;
using app::reminder::kErrSlotRange;
using app::reminder::kErrWindow;
using app::reminder::kIntervalMax;
using app::reminder::kIntervalMin;
using app::reminder::kMaxEntries;
using app::reminder::MatchesNow;
using app::reminder::NextTriggerMs;
using app::reminder::ParseHHMM;
using app::reminder::Patch;
using app::reminder::Remove;
using app::reminder::SyncReplace;
using app::reminder::Update;
using app::reminder::Validate;

void setUp(void) {}
void tearDown(void) {}

// 合法缺省条目（每天、08:00-20:00、间隔 60）。
static Entry MakeEntry(int slot, int interval = 60, int sh = 8, int sm = 0, int eh = 20,
                       int em = 0, int days = 0) {
    Entry e;
    e.slot = slot;
    e.interval_minutes = interval;
    e.start_hour = sh;
    e.start_minute = sm;
    e.end_hour = eh;
    e.end_minute = em;
    e.days = days;
    snprintf(e.content, sizeof(e.content), "内容%d", slot);
    return e;
}

static void Fill(Entry* list, int* n, int count) {
    for (int i = 0; i < count; ++i) {
        list[i] = MakeEntry(i);
    }
    *n = count;
}

// ── AC-41：校验与增删改 ─────────────────────────────────────────────────────

static void test_ac41_validate_bounds(void) {
    // 间隔边界：1 / 1440 合法；0 / 1441 拒绝。
    TEST_ASSERT_EQUAL(0, Validate(1, 8, 0, 20, 0, 0, 1));
    TEST_ASSERT_EQUAL(0, Validate(kIntervalMax, 8, 0, 20, 0, 0, 1));
    TEST_ASSERT_EQUAL(kErrInterval, Validate(0, 8, 0, 20, 0, 0, 1));
    TEST_ASSERT_EQUAL(kErrInterval, Validate(kIntervalMax + 1, 8, 0, 20, 0, 0, 1));
    // 生效时间段：start==end 与 start>end 均拒绝（AC-24「不早于」口径）。
    TEST_ASSERT_EQUAL(kErrWindow, Validate(60, 8, 0, 8, 0, 0, 1));
    TEST_ASSERT_EQUAL(kErrWindow, Validate(60, 20, 0, 8, 0, 0, 1));
    // 掩码边界：0（每天）与 127 合法；-1 / 128 拒绝。
    TEST_ASSERT_EQUAL(0, Validate(60, 8, 0, 20, 0, 0, 1));
    TEST_ASSERT_EQUAL(0, Validate(60, 8, 0, 20, 0, 127, 1));
    TEST_ASSERT_EQUAL(kErrDays, Validate(60, 8, 0, 20, 0, -1, 1));
    TEST_ASSERT_EQUAL(kErrDays, Validate(60, 8, 0, 20, 0, 128, 1));
    // enabled 非 0/1。
    TEST_ASSERT_EQUAL(kErrEnabled, Validate(60, 8, 0, 20, 0, 0, 2));
}

static void test_ac41_add_allocates_min_slot_and_rejects_on_full(void) {
    Entry list[kMaxEntries];
    int n = 0;
    const int s0 = Add(list, &n, 30, 8, 0, 20, 0, 0, 1, "喝水", "该喝水啦");
    TEST_ASSERT_EQUAL(0, s0);
    TEST_ASSERT_EQUAL(1, n);
    TEST_ASSERT_EQUAL_STRING("喝水", list[0].title);
    TEST_ASSERT_EQUAL_STRING("该喝水啦", list[0].content);
    const int s1 = Add(list, &n, 45, 9, 0, 18, 0, 31, 0, nullptr, nullptr);
    TEST_ASSERT_EQUAL(1, s1);  // 最小空闲槽位
    // 占满 10 条后拒加（DEC-12b 上限）。
    while (n < kMaxEntries) {
        TEST_ASSERT_TRUE(Add(list, &n, 60, 8, 0, 20, 0, 0, 1, nullptr, nullptr) >= 0);
    }
    TEST_ASSERT_EQUAL(kErrFull, Add(list, &n, 60, 8, 0, 20, 0, 0, 1, nullptr, nullptr));
    TEST_ASSERT_EQUAL(kMaxEntries, n);
    // 非法参数不改副本（条数与既有条目不变）。
    TEST_ASSERT_EQUAL(kErrInterval, Add(list, &n, 0, 8, 0, 20, 0, 0, 1, nullptr, nullptr));
    TEST_ASSERT_EQUAL(kErrWindow, Add(list, &n, 60, 20, 0, 8, 0, 0, 1, nullptr, nullptr));
    TEST_ASSERT_EQUAL(kErrDays, Add(list, &n, 60, 8, 0, 20, 0, 128, 1, nullptr, nullptr));
    TEST_ASSERT_EQUAL(kMaxEntries, n);
}

static void test_ac41_add_truncates_long_text(void) {
    Entry list[kMaxEntries];
    int n = 0;
    const std::string long_title(64, 't');
    const std::string long_content(200, 'c');
    TEST_ASSERT_TRUE(Add(list, &n, 60, 8, 0, 20, 0, 1, 1, long_title.c_str(),
                         long_content.c_str()) >= 0);
    TEST_ASSERT_EQUAL(strlen(list[0].title), app::reminder::kTitleMax - 1);
    TEST_ASSERT_EQUAL(strlen(list[0].content), kContentMax - 1);
}

static void test_ac41_update_merges_patch_and_rejects_invalid(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Fill(list, &n, 2);
    // 仅改间隔：窗口/掩码保持。
    Patch p;
    p.has_interval = true;
    p.interval_minutes = 90;
    TEST_ASSERT_EQUAL(0, Update(list, n, 1, p));
    TEST_ASSERT_EQUAL(90, list[1].interval_minutes);
    TEST_ASSERT_EQUAL(8, list[1].start_hour);
    // 合成校验失败：改 end < start 拒绝且不改副本。
    Patch bad;
    bad.has_end = true;
    bad.end_hour = 7;
    bad.end_minute = 0;
    const Entry before = list[1];
    TEST_ASSERT_EQUAL(kErrWindow, Update(list, n, 1, bad));
    TEST_ASSERT_TRUE(memcmp(&before, &list[1], sizeof(Entry)) == 0);
    // 槽位不存在。
    TEST_ASSERT_EQUAL(kErrNoSlot, Update(list, n, 9, p));
    // 文本覆盖（非空才改）。
    Patch text;
    text.title = "新标题";
    text.content = "新内容";
    TEST_ASSERT_EQUAL(0, Update(list, n, 0, text));
    TEST_ASSERT_EQUAL_STRING("新标题", list[0].title);
    TEST_ASSERT_EQUAL_STRING("新内容", list[0].content);
}

static void test_ac41_delete_by_slot(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Fill(list, &n, 3);  // slot 0/1/2
    TEST_ASSERT_EQUAL(0, Remove(list, &n, 1));
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL(2, list[1].slot);  // 后位前移保序
    TEST_ASSERT_EQUAL(kErrNoSlot, Remove(list, &n, 1));
}

// ── AC-42：sync 全量覆盖 ────────────────────────────────────────────────────

static void test_ac42_sync_replaces_and_uses_server_slots(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Fill(list, &n, 3);
    Entry in[2] = {MakeEntry(7), MakeEntry(2)};
    in[0].interval_minutes = 15;
    const int r = SyncReplace(list, &n, in, 2);
    TEST_ASSERT_EQUAL(2, r);
    TEST_ASSERT_EQUAL(2, n);
    TEST_ASSERT_EQUAL(7, list[0].slot);  // slot 采用服务端下发值（不重排）
    TEST_ASSERT_EQUAL(15, list[0].interval_minutes);
}

static void test_ac42_sync_rejects_invalid_and_keeps_copy(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Fill(list, &n, 2);
    const Entry before[2] = {list[0], list[1]};
    // 槽位重复。
    Entry dup[2] = {MakeEntry(3), MakeEntry(3)};
    TEST_ASSERT_EQUAL(kErrSlotDup, SyncReplace(list, &n, dup, 2));
    // slot 越界。
    Entry range[1] = {MakeEntry(10)};
    TEST_ASSERT_EQUAL(kErrSlotRange, SyncReplace(list, &n, range, 1));
    // 字段非法。
    Entry bad[1] = {MakeEntry(1, 0)};  // interval 0
    TEST_ASSERT_EQUAL(kErrInterval, SyncReplace(list, &n, bad, 1));
    // 超 10 条。
    Entry many[kMaxEntries + 1];
    for (int i = 0; i <= kMaxEntries; ++i) {
        many[i] = MakeEntry(i % 10);
    }
    TEST_ASSERT_EQUAL(kErrFull, SyncReplace(list, &n, many, kMaxEntries + 1));
    // 全部失败后副本不变。
    TEST_ASSERT_TRUE(memcmp(before, list, sizeof(before)) == 0);
    TEST_ASSERT_EQUAL(2, n);
}

// ── AC-42：间隔网格推算与到点匹配 ───────────────────────────────────────────

// 2026-11-14 是周六（tm_wday=6）；当日零点取整定为基准。
constexpr int64_t kDay0 = 1763000000000LL;  // 任意对齐值均可（判据只用相对差）

static void test_ac42_next_trigger_grid_within_window(void) {
    Entry e = MakeEntry(0, 30, 8, 0, 9, 0, 0);  // 每 30 分钟，08:00-09:00，每天
    // 现在 08:10 → 下一档 08:30。
    const int64_t now = kDay0 + (8LL * 60 + 10) * 60 * 1000;
    TEST_ASSERT_EQUAL(kDay0 + (8LL * 60 + 30) * 60 * 1000,
                      NextTriggerMs(e, 6, now, kDay0));
    // 现在 08:30（恰在网格点，须严格晚于现在）→ 09:00（end 闭区间可触发）。
    const int64_t now2 = kDay0 + (8LL * 60 + 30) * 60 * 1000;
    TEST_ASSERT_EQUAL(kDay0 + (9LL * 60) * 60 * 1000, NextTriggerMs(e, 6, now2, kDay0));
    // 现在 09:00（=end，已触发档）→ 次日 08:00（days=0 每天）。
    const int64_t now3 = kDay0 + (9LL * 60) * 60 * 1000;
    TEST_ASSERT_EQUAL(kDay0 + 86400000LL + (8LL * 60) * 60 * 1000,
                      NextTriggerMs(e, 6, now3, kDay0));
}

static void test_ac42_next_trigger_respects_days_mask(void) {
    Entry e = MakeEntry(0, 60, 8, 0, 20, 0, 31);  // 工作日（bit0-4=周一~周五）
    const int64_t now = kDay0 + (7LL * 60) * 60 * 1000;  // 周六 07:00（wday=6）
    // 周六日不可触发 → 下一个是周一（d=2）08:00。
    TEST_ASSERT_EQUAL(kDay0 + 2 * 86400000LL + (8LL * 60) * 60 * 1000,
                      NextTriggerMs(e, 6, now, kDay0));
    // days=0 每天：周六当天即可触发。
    Entry daily = MakeEntry(0, 60, 8, 0, 20, 0, 0);
    TEST_ASSERT_EQUAL(kDay0 + (8LL * 60) * 60 * 1000, NextTriggerMs(daily, 6, now, kDay0));
}

static void test_ac42_next_trigger_daily_single_fire(void) {
    // 间隔 1440 + 全天窗口（00:00-23:59）：每天恰一档（00:00）。
    Entry e = MakeEntry(0, 1440, 0, 0, 23, 59, 0);
    const int64_t now = kDay0 + (10LL * 60) * 60 * 1000;
    TEST_ASSERT_EQUAL(kDay0 + 86400000LL, NextTriggerMs(e, 6, now, kDay0));
}

static void test_ac42_next_trigger_rejects_invalid(void) {
    Entry e = MakeEntry(0, 0);  // interval 0 非法
    TEST_ASSERT_EQUAL(-1, NextTriggerMs(e, 6, kDay0, kDay0));
    Entry w = MakeEntry(0, 60, 20, 0, 8, 0, 0);  // 窗口非法
    TEST_ASSERT_EQUAL(-1, NextTriggerMs(w, 6, kDay0, kDay0));
}

static void test_ac42_matches_now_tolerance_band(void) {
    Entry e = MakeEntry(0, 30, 8, 0, 9, 0, 0);
    // 恰在网格点（08:30）→ 命中。
    TEST_ASSERT_TRUE(MatchesNow(e, 6, kDay0 + (8LL * 60 + 30) * 60 * 1000, kDay0));
    // 网格点后 20s（容差 30s 内）→ 命中（漂移护栏）。
    TEST_ASSERT_TRUE(MatchesNow(e, 6, kDay0 + (8LL * 60 + 30) * 60 * 1000 + 20000LL, kDay0));
    // 网格点后 40s → 不命中。
    TEST_ASSERT_FALSE(MatchesNow(e, 6, kDay0 + (8LL * 60 + 30) * 60 * 1000 + 40000LL, kDay0));
    // 窗口外（10:00）→ 不命中。
    TEST_ASSERT_FALSE(MatchesNow(e, 6, kDay0 + (10LL * 60) * 60 * 1000, kDay0));
    // 停用条目不命中。
    Entry off = MakeEntry(0, 30, 8, 0, 9, 0, 0);
    off.enabled = 0;
    TEST_ASSERT_FALSE(MatchesNow(off, 6, kDay0 + (8LL * 60 + 30) * 60 * 1000, kDay0));
    // 重复日不匹配（工作日条目在周日）。
    Entry wd = MakeEntry(0, 30, 8, 0, 9, 0, 31);
    TEST_ASSERT_FALSE(MatchesNow(wd, 0, kDay0 + (8LL * 60 + 30) * 60 * 1000, kDay0));
}

// ── AC-43：本体 JSON 编解码 ─────────────────────────────────────────────────

static void test_ac43_json_round_trip(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Add(list, &n, 30, 8, 5, 20, 30, 31, 1, "喝水", "该\"喝水\"啦\\测试");
    Add(list, &n, 1440, 0, 0, 23, 59, 0, 0, "", "站起来走走");
    char buf[2048];
    TEST_ASSERT_TRUE(EncodeJson(list, n, buf, sizeof(buf)) > 0);
    Entry out[kMaxEntries];
    const int m = DecodeJson(buf, out, kMaxEntries);
    TEST_ASSERT_EQUAL(2, m);
    // 槽位升序：slot 0 原样、slot 1 原样（add 分配即升序）。
    TEST_ASSERT_EQUAL(30, out[0].interval_minutes);
    TEST_ASSERT_EQUAL(31, out[0].days);
    TEST_ASSERT_EQUAL(8, out[0].start_hour);
    TEST_ASSERT_EQUAL(5, out[0].start_minute);
    TEST_ASSERT_EQUAL(20, out[0].end_hour);
    TEST_ASSERT_EQUAL(30, out[0].end_minute);
    TEST_ASSERT_EQUAL_STRING("喝水", out[0].title);
    TEST_ASSERT_EQUAL_STRING("该\"喝水\"啦\\测试", out[0].content);
    TEST_ASSERT_EQUAL(1440, out[1].interval_minutes);
    TEST_ASSERT_EQUAL(0, out[1].days);
    TEST_ASSERT_EQUAL_STRING("站起来走走", out[1].content);
    TEST_ASSERT_EQUAL(0, out[1].enabled);
}

static void test_ac43_json_empty_copy(void) {
    char buf[64];
    TEST_ASSERT_TRUE(EncodeJson(nullptr, 0, buf, sizeof(buf)) > 0);
    Entry out[kMaxEntries];
    TEST_ASSERT_EQUAL(0, DecodeJson(buf, out, kMaxEntries));
}

static void test_ac43_json_rejects_broken_shapes(void) {
    Entry out[kMaxEntries];
    TEST_ASSERT_EQUAL(-1, DecodeJson("not json", out, kMaxEntries));
    // 空数组是合法空副本（返回 0），错键 / 无数组才是形状非法。
    TEST_ASSERT_EQUAL(0, DecodeJson("{\"reminders\":[]}", out, kMaxEntries));
    TEST_ASSERT_EQUAL(-1, DecodeJson("{\"alarms\":[]}", out, kMaxEntries));  // 键名错（闹钟形状）
    TEST_ASSERT_EQUAL(-1, DecodeJson("{\"reminders\":", out, kMaxEntries));  // 缺数组
    // 缺必填键（无 interval_minutes）。
    TEST_ASSERT_EQUAL(-1, DecodeJson(
        "{\"reminders\":[{\"slot\":0,\"enabled\":true,\"start_time\":\"08:00\","
        "\"end_time\":\"20:00\",\"days\":0,\"title\":\"\",\"content\":\"x\"}]}", out, kMaxEntries));
    // 字段越界（interval 0）。
    TEST_ASSERT_EQUAL(-2, DecodeJson(
        "{\"reminders\":[{\"slot\":0,\"enabled\":true,\"interval_minutes\":0,"
        "\"start_time\":\"08:00\",\"end_time\":\"20:00\",\"days\":0,\"title\":\"\","
        "\"content\":\"x\"}]}", out, kMaxEntries));
    // start >= end。
    TEST_ASSERT_EQUAL(-2, DecodeJson(
        "{\"reminders\":[{\"slot\":0,\"enabled\":true,\"interval_minutes\":30,"
        "\"start_time\":\"20:00\",\"end_time\":\"08:00\",\"days\":0,\"title\":\"\","
        "\"content\":\"x\"}]}", out, kMaxEntries));
    // 超过 10 条：整体拒绝。
    std::string many = "{\"reminders\":[";
    for (int i = 0; i <= kMaxEntries; ++i) {
        char one[192];
        snprintf(one, sizeof(one),
                 "%s{\"slot\":%d,\"enabled\":true,\"interval_minutes\":30,"
                 "\"start_time\":\"08:00\",\"end_time\":\"20:00\",\"days\":0,"
                 "\"title\":\"t\",\"content\":\"c\"}", i > 0 ? "," : "", i);
        many += one;
    }
    many += "]}";
    TEST_ASSERT_EQUAL(-1, DecodeJson(many.c_str(), out, kMaxEntries));
    // HH:MM 非法。
    TEST_ASSERT_EQUAL(-1, DecodeJson(
        "{\"reminders\":[{\"slot\":0,\"enabled\":true,\"interval_minutes\":30,"
        "\"start_time\":\"8:00\",\"end_time\":\"20:00\",\"days\":0,\"title\":\"\","
        "\"content\":\"x\"}]}", out, kMaxEntries));
}

// ── HH:MM 工具 ──────────────────────────────────────────────────────────────

static void test_hhmm_parse_format(void) {
    int h = 0, m = 0;
    TEST_ASSERT_TRUE(ParseHHMM("08:05", &h, &m));
    TEST_ASSERT_EQUAL(8, h);
    TEST_ASSERT_EQUAL(5, m);
    TEST_ASSERT_TRUE(ParseHHMM("23:59", &h, &m));
    TEST_ASSERT_FALSE(ParseHHMM("8:00", &h, &m));
    TEST_ASSERT_FALSE(ParseHHMM("24:00", &h, &m));
    TEST_ASSERT_FALSE(ParseHHMM("08:60", &h, &m));
    char buf[8];
    FormatHHMM(7, 15, buf, sizeof(buf));
    TEST_ASSERT_EQUAL_STRING("07:15", buf);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_ac41_validate_bounds);
    RUN_TEST(test_ac41_add_allocates_min_slot_and_rejects_on_full);
    RUN_TEST(test_ac41_add_truncates_long_text);
    RUN_TEST(test_ac41_update_merges_patch_and_rejects_invalid);
    RUN_TEST(test_ac41_delete_by_slot);
    RUN_TEST(test_ac42_sync_replaces_and_uses_server_slots);
    RUN_TEST(test_ac42_sync_rejects_invalid_and_keeps_copy);
    RUN_TEST(test_ac42_next_trigger_grid_within_window);
    RUN_TEST(test_ac42_next_trigger_respects_days_mask);
    RUN_TEST(test_ac42_next_trigger_daily_single_fire);
    RUN_TEST(test_ac42_next_trigger_rejects_invalid);
    RUN_TEST(test_ac42_matches_now_tolerance_band);
    RUN_TEST(test_ac43_json_round_trip);
    RUN_TEST(test_ac43_json_empty_copy);
    RUN_TEST(test_ac43_json_rejects_broken_shapes);
    RUN_TEST(test_hhmm_parse_format);
    return UNITY_END();
}
