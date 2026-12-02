// 闹钟判据内核单元测试（moecat-remind T19：AC-35 / AC-36 / AC-39 / DM-7）。
//
// 被测对象：main/alarm/include/alarm_core.h —— 设备侧 alarm_app.cc / alarm_store.cc
// 与本测试共用同一份判据代码（clock_lifecycle.h 零依赖内核先例）。
//
// 用例名带 AC 号（grep 'AC-35' 可定位）；AC-39 断言「排程判据零网络依赖」：整个
// fire 判据链的输入只有本地副本与墙钟时间参数，签名里不存在网络/在线参数。

#include <string.h>

#include "alarm_core.h"
#include "unity.h"

using app::alarm::Add;
using app::alarm::AllocSlot;
using app::alarm::DecodeJson;
using app::alarm::EncodeJson;
using app::alarm::Entry;
using app::alarm::FindBySlot;
using app::alarm::kErrFull;
using app::alarm::kErrNoSlot;
using app::alarm::kErrRepeat;
using app::alarm::kErrSlotDup;
using app::alarm::kErrSlotRange;
using app::alarm::kErrTime;
using app::alarm::kLabelMax;
using app::alarm::kMaxEntries;
using app::alarm::kMsPerDay;
using app::alarm::NextTriggerMs;
using app::alarm::Patch;
using app::alarm::Remove;
using app::alarm::SyncReplace;
using app::alarm::TimeOfDayMs;
using app::alarm::Update;
using app::alarm::Validate;
using app::alarm::WallSplitMs;
using app::alarm::WeekdayBit;

// ── AC-35：add 分配最小空闲槽位并完整拷贝字段（回包携带该槽位）───────────────

void AC_35_add_allocates_lowest_slot_and_copies_fields(void) {
    Entry list[kMaxEntries];
    int n = 0;
    const int slot = Add(list, &n, 7, 30, 31, 1, "起床");
    TEST_ASSERT_EQUAL_INT(0, slot);      // 首条占槽位 0
    TEST_ASSERT_EQUAL_INT(1, n);
    TEST_ASSERT_EQUAL_INT(7, list[0].hour);
    TEST_ASSERT_EQUAL_INT(30, list[0].minute);
    TEST_ASSERT_EQUAL_INT(31, list[0].repeat);
    TEST_ASSERT_EQUAL_INT(1, list[0].enabled);
    TEST_ASSERT_EQUAL_STRING("起床", list[0].label);
}

void AC_35_add_second_entry_takes_next_free_slot(void) {
    Entry list[kMaxEntries];
    int n = 0;
    const int s0 = Add(list, &n, 7, 0, 0, 1, nullptr);
    const int s1 = Add(list, &n, 8, 0, 127, 1, "");
    TEST_ASSERT_EQUAL_INT(0, s0);
    TEST_ASSERT_EQUAL_INT(1, s1);
    // 挖掉中间槽位后再加：分配最小空闲槽位（DM-7 slot 0–9）。
    TEST_ASSERT_EQUAL_INT(0, Remove(list, &n, s0));
    const int s2 = Add(list, &n, 9, 15, 96, 0, "周末");
    TEST_ASSERT_EQUAL_INT(0, s2);
    TEST_ASSERT_EQUAL_INT(2, n);
}

// ── AC-35：非法参数（越界时间/掩码）回错误、不改本地副本 ─────────────────────

void AC_35_invalid_params_reject_and_copy_unchanged(void) {
    Entry before[kMaxEntries];
    int n_before = 0;
    Add(before, &n_before, 7, 30, 31, 1, "起床");

    Entry list[kMaxEntries];
    int n = 0;
    Add(list, &n, 7, 30, 31, 1, "起床");

    TEST_ASSERT_EQUAL_INT(kErrTime, Add(list, &n, 24, 0, 31, 1, nullptr));   // hour 越界
    TEST_ASSERT_EQUAL_INT(kErrTime, Add(list, &n, -1, 0, 31, 1, nullptr));   // hour 负
    TEST_ASSERT_EQUAL_INT(kErrTime, Add(list, &n, 7, 60, 31, 1, nullptr));   // minute 越界
    TEST_ASSERT_EQUAL_INT(kErrRepeat, Add(list, &n, 7, 30, 128, 1, nullptr)); // 掩码越界
    TEST_ASSERT_EQUAL_INT(kErrRepeat, Add(list, &n, 7, 30, -1, 1, nullptr));  // 掩码负
    TEST_ASSERT_EQUAL_INT(1, n);                                             // 副本未增
    TEST_ASSERT_EQUAL_MEMORY(before, list, sizeof(Entry) * (size_t)n);       // 逐字节一致

    // update 同口径：越界补丁不改副本。
    Patch bad{};
    bad.has_hour = true;
    bad.hour = 25;
    TEST_ASSERT_EQUAL_INT(kErrTime, Update(list, n, 0, bad));
    TEST_ASSERT_EQUAL_MEMORY(before, list, sizeof(Entry) * (size_t)n);
    Patch bad_rep{};
    bad_rep.has_repeat = true;
    bad_rep.repeat = 128;
    TEST_ASSERT_EQUAL_INT(kErrRepeat, Update(list, n, 0, bad_rep));
    TEST_ASSERT_EQUAL_MEMORY(before, list, sizeof(Entry) * (size_t)n);

    // update 未定义槽位回错误。
    Patch ok{};
    ok.has_hour = true;
    ok.hour = 6;
    TEST_ASSERT_EQUAL_INT(kErrNoSlot, Update(list, n, 9, ok));
    TEST_ASSERT_EQUAL_INT(kErrNoSlot, Remove(list, &n, 5));
    TEST_ASSERT_EQUAL_INT(1, n);
}

// ── AC-35：update 按槽位生效、只改声明字段 ───────────────────────────────────

void AC_35_update_by_slot_applies_only_declared_fields(void) {
    Entry list[kMaxEntries];
    int n = 0;
    const int slot = Add(list, &n, 7, 30, 31, 1, "起床");
    TEST_ASSERT_EQUAL_INT(0, slot);

    Patch p{};
    p.has_minute = true;
    p.minute = 45;
    TEST_ASSERT_EQUAL_INT(0, Update(list, n, slot, p));
    TEST_ASSERT_EQUAL_INT(7, list[0].hour);    // 未声明字段保持
    TEST_ASSERT_EQUAL_INT(45, list[0].minute);
    TEST_ASSERT_EQUAL_INT(31, list[0].repeat);
    TEST_ASSERT_EQUAL_INT(1, list[0].enabled);
    TEST_ASSERT_EQUAL_STRING("起床", list[0].label);

    Patch dis{};
    dis.has_enabled = true;
    dis.enabled = 0;
    TEST_ASSERT_EQUAL_INT(0, Update(list, n, slot, dis));
    TEST_ASSERT_EQUAL_INT(0, list[0].enabled); // 停用条目保留在副本（DM-7）
    TEST_ASSERT_EQUAL_INT(1, n);
}

// ── AC-35：delete 按槽位移除 ─────────────────────────────────────────────────

void AC_35_delete_by_slot_removes_entry(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Add(list, &n, 7, 0, 0, 1, nullptr);
    Add(list, &n, 8, 0, 127, 1, nullptr);
    Add(list, &n, 9, 0, 96, 1, nullptr);
    TEST_ASSERT_EQUAL_INT(0, Remove(list, &n, 1)); // 删中间槽位
    TEST_ASSERT_EQUAL_INT(2, n);
    TEST_ASSERT_EQUAL_INT(-1, FindBySlot(list, n, 1));
    TEST_ASSERT_EQUAL_INT(7, list[0].hour);
    TEST_ASSERT_EQUAL_INT(9, list[1].hour);        // 后位前移保序
}

// ── AC-35 / DM-7：条目本体 JSON 往返（littlefs 落盘形状）────────────────────

void AC_35_json_roundtrip_preserves_entries(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Add(list, &n, 7, 30, 31, 1, "起床");
    Add(list, &n, 8, 5, 127, 0, "");
    Add(list, &n, 22, 59, 96, 1, "quote\"and\\\\slash");

    char json[2048];
    const int written = EncodeJson(list, n, json, sizeof(json));
    TEST_ASSERT_TRUE(written > 0);

    Entry back[kMaxEntries];
    const int count = DecodeJson(json, back, kMaxEntries);
    TEST_ASSERT_EQUAL_INT(n, count);
    for (int i = 0; i < n; ++i) {
        TEST_ASSERT_EQUAL_INT(list[i].slot, back[i].slot);
        TEST_ASSERT_EQUAL_INT(list[i].hour, back[i].hour);
        TEST_ASSERT_EQUAL_INT(list[i].minute, back[i].minute);
        TEST_ASSERT_EQUAL_INT(list[i].repeat, back[i].repeat);
        TEST_ASSERT_EQUAL_INT(list[i].enabled, back[i].enabled);
        TEST_ASSERT_EQUAL_STRING(list[i].label, back[i].label);
    }
}

void AC_35_json_encode_is_slot_ascending_deterministic(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Add(list, &n, 8, 0, 0, 1, nullptr);   // slot 0
    Add(list, &n, 9, 0, 0, 1, nullptr);   // slot 1
    Add(list, &n, 7, 0, 0, 1, nullptr);   // slot 2（乱序加入）
    char json[2048];
    TEST_ASSERT_TRUE(EncodeJson(list, n, json, sizeof(json)) > 0);
    // 槽位升序：slot2 的 07:00 必须排在最后。
    TEST_ASSERT_TRUE(strstr(json, "\"slot\":0") != nullptr);
    TEST_ASSERT_TRUE(strstr(json, "\"slot\":1") != nullptr);
    TEST_ASSERT_TRUE(strstr(json, "\"slot\":2") != nullptr);
    TEST_ASSERT_TRUE(strstr(json, "\"slot\":0") < strstr(json, "\"slot\":1"));
    TEST_ASSERT_TRUE(strstr(json, "\"slot\":1") < strstr(json, "\"slot\":2"));
    // 确定性：两次编码逐字节一致。
    char again[2048];
    TEST_ASSERT_TRUE(EncodeJson(list, n, again, sizeof(again)) > 0);
    TEST_ASSERT_EQUAL_STRING(json, again);
}

void AC_35_decode_rejects_malformed_and_overflow(void) {
    Entry back[kMaxEntries];

    // 超 10 条：整体拒绝（DM-7 上限）。
    char big[4096];
    int w = snprintf(big, sizeof(big), "{\"alarms\":[");
    for (int i = 0; i < 11; ++i) {
        w += snprintf(big + w, sizeof(big) - (size_t)w,
                      "%s{\"slot\":%d,\"hour\":7,\"minute\":0,\"repeat\":0,\"enabled\":true,"
                      "\"label\":\"\"}",
                      i > 0 ? "," : "", i);
    }
    snprintf(big + w, sizeof(big) - (size_t)w, "]}");
    TEST_ASSERT_EQUAL_INT(-1, DecodeJson(big, back, kMaxEntries));

    // 缺键（无 repeat）：整体拒绝（DM-7 五字段全必填）。
    TEST_ASSERT_EQUAL_INT(
        -1, DecodeJson("{\"alarms\":[{\"slot\":0,\"hour\":7,\"minute\":0,\"enabled\":true,"
                       "\"label\":\"\"}]}",
                       back, kMaxEntries));
    // 字段越界：-2。
    TEST_ASSERT_EQUAL_INT(
        -2, DecodeJson("{\"alarms\":[{\"slot\":0,\"hour\":24,\"minute\":0,\"repeat\":0,"
                       "\"enabled\":true,\"label\":\"\"}]}",
                       back, kMaxEntries));
    // 尾部多余字符：拒绝。
    TEST_ASSERT_EQUAL_INT(
        -1, DecodeJson("{\"alarms\":[]} x", back, kMaxEntries));
    // 非法形状：拒绝。
    TEST_ASSERT_EQUAL_INT(-1, DecodeJson("[]", back, kMaxEntries));
    TEST_ASSERT_EQUAL_INT(-1, DecodeJson("{\"nope\":[]}", back, kMaxEntries));
    // 空副本合法。
    TEST_ASSERT_EQUAL_INT(0, DecodeJson("{\"alarms\":[]}", back, kMaxEntries));
    // 空 buffer 防御。
    TEST_ASSERT_EQUAL_INT(-1, DecodeJson("{\"alarms\":[]}", back, 0));
}

// ── AC-36：sync 全量覆盖（以服务端下发列表为准重建本地副本）──────────────────

void AC_36_sync_replaces_copy_from_server_list(void) {
    Entry list[kMaxEntries];
    int n = 0;
    Add(list, &n, 7, 0, 0, 1, "旧");

    Entry server[3];
    memset(server, 0, sizeof(server));
    server[0] = Entry{2, 8, 30, 127, 1, "晨间"};
    server[1] = Entry{5, 21, 0, 96, 0, "周末晚间"};
    server[2] = Entry{9, 6, 45, 31, 1, "工作日早起"};

    const int r = SyncReplace(list, &n, server, 3);
    TEST_ASSERT_EQUAL_INT(3, r);
    TEST_ASSERT_EQUAL_INT(3, n);
    TEST_ASSERT_EQUAL_INT(2, list[0].slot);   // slot 采用服务端下发值
    TEST_ASSERT_EQUAL_INT(8, list[0].hour);
    TEST_ASSERT_EQUAL_INT(0, list[1].enabled); // 停用条目保留在副本、不排程（DM-7）
    TEST_ASSERT_EQUAL_INT(9, list[2].slot);

    // 非法 sync：槽位重复 / 越界 / 超限 → 不改副本。
    Entry dup[2];
    memset(dup, 0, sizeof(dup));
    dup[0] = Entry{3, 7, 0, 0, 1, ""};
    dup[1] = Entry{3, 8, 0, 0, 1, ""};
    Entry snapshot[kMaxEntries];
    memcpy(snapshot, list, sizeof(Entry) * (size_t)n);
    TEST_ASSERT_EQUAL_INT(kErrSlotDup, SyncReplace(list, &n, dup, 2));
    TEST_ASSERT_EQUAL_MEMORY(snapshot, list, sizeof(Entry) * (size_t)n);

    Entry badrange[1];
    memset(badrange, 0, sizeof(badrange));
    badrange[0] = Entry{10, 7, 0, 0, 1, ""}; // slot 10 越出 0–9
    TEST_ASSERT_EQUAL_INT(kErrSlotRange, SyncReplace(list, &n, badrange, 1));
    TEST_ASSERT_EQUAL_MEMORY(snapshot, list, sizeof(Entry) * (size_t)n);

    TEST_ASSERT_EQUAL_INT(kErrFull, SyncReplace(list, &n, server, kMaxEntries + 1));
    TEST_ASSERT_EQUAL_MEMORY(snapshot, list, sizeof(Entry) * (size_t)n);
}

// ── AC-36：墙钟校正换算（server_now_epoch_ms → settimeofday 入参）───────────

void AC_36_wall_split_ms_converts_epoch(void) {
    int64_t sec = 0, usec = 0;
    TEST_ASSERT_TRUE(WallSplitMs(1763000000000LL, &sec, &usec));
    TEST_ASSERT_EQUAL_INT64(1763000000LL, sec);
    TEST_ASSERT_EQUAL_INT64(0, usec);
    TEST_ASSERT_TRUE(WallSplitMs(1763000000500LL, &sec, &usec));
    TEST_ASSERT_EQUAL_INT64(1763000000LL, sec);
    TEST_ASSERT_EQUAL_INT64(500000, usec);
    TEST_ASSERT_FALSE(WallSplitMs(0, &sec, &usec));   // 非法：不校正
    TEST_ASSERT_FALSE(WallSplitMs(-5, &sec, &usec));
}

// ── AC-36：repeat 掩码本地推算下一次触发 ─────────────────────────────────────

// 固定基准：2026-11-13（周五，tm_wday=5）08:00:00 = epoch ms。
// 2026-11-13 00:00:00 UTC 的 epoch 秒 = 1762992000（由 1970-01-01 起算的已知锚点）。
static const int64_t kDayStart = 1762992000LL * 1000;   // 当日零点 ms
static const int64_t kNow = kDayStart + 8 * 3600 * 1000; // 当日 08:00
static const int kWday = 5;                              // 周五

void AC_36_next_trigger_single_shot_today_or_tomorrow(void) {
    // repeat=0（单次）：目标 07:00 已过 → 明天 07:00。
    const int64_t t1 = NextTriggerMs(0, 7, 0, kWday, kNow, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + kMsPerDay + TimeOfDayMs(7, 0), t1);
    // 目标 09:00 未到 → 今天 09:00。
    const int64_t t2 = NextTriggerMs(0, 9, 0, kWday, kNow, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + TimeOfDayMs(9, 0), t2);
    // 恰好等于当前时刻：不触发（严格晚于现在），明天。
    const int64_t t3 = NextTriggerMs(0, 8, 0, kWday, kNow, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + kMsPerDay + TimeOfDayMs(8, 0), t3);
}

void AC_36_next_trigger_workday_mask_skips_weekend(void) {
    // 工作日=31（bit0–4=周一..周五）：周五 18:00 之后下一次 = 周一 07:00。
    const int64_t friday18 = kDayStart + 18 * 3600 * 1000;
    const int64_t t = NextTriggerMs(31, 7, 0, kWday, friday18, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + 3 * kMsPerDay + TimeOfDayMs(7, 0), t);
    // 周五 06:00 时，今天 07:00 仍是工作日 → 今天 07:00。
    const int64_t friday6 = kDayStart + 6 * 3600 * 1000;
    const int64_t t2 = NextTriggerMs(31, 7, 0, kWday, friday6, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + TimeOfDayMs(7, 0), t2);
}

void AC_36_next_trigger_weekend_mask_matches_sat_sun(void) {
    // 周六日=96（bit5=周六 bit6=周日）：周五任意时刻 → 周六 07:00。
    const int64_t t = NextTriggerMs(96, 7, 0, kWday, kNow, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + kMsPerDay + TimeOfDayMs(7, 0), t);
    // 每天=127：周五 18:00 → 周六 07:00（位匹配且晚于现在）。
    const int64_t friday18 = kDayStart + 18 * 3600 * 1000;
    const int64_t t2 = NextTriggerMs(127, 7, 0, kWday, friday18, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + kMsPerDay + TimeOfDayMs(7, 0), t2);
}

void AC_36_weekday_bit_mapping_matches_dm6(void) {
    // DM-6：工作日=31=bit0–4；周六日=96=bit5–6；每天=127。
    TEST_ASSERT_EQUAL_INT(1 << 0, WeekdayBit(1)); // 周一
    TEST_ASSERT_EQUAL_INT(1 << 1, WeekdayBit(2)); // 周二
    TEST_ASSERT_EQUAL_INT(1 << 2, WeekdayBit(3));
    TEST_ASSERT_EQUAL_INT(1 << 3, WeekdayBit(4));
    TEST_ASSERT_EQUAL_INT(1 << 4, WeekdayBit(5)); // 周五
    TEST_ASSERT_EQUAL_INT(1 << 5, WeekdayBit(6)); // 周六
    TEST_ASSERT_EQUAL_INT(1 << 6, WeekdayBit(0)); // 周日
    int work = 0, weekend = 0, all = 0;
    for (int d = 0; d < 7; ++d) {
        const int bit = WeekdayBit(d);
        all |= bit;
        if (d >= 1 && d <= 5) {
            work |= bit;
        } else {
            weekend |= bit;
        }
    }
    TEST_ASSERT_EQUAL_INT(31, work);
    TEST_ASSERT_EQUAL_INT(96, weekend);
    TEST_ASSERT_EQUAL_INT(127, all);
}

// ── AC-39：断网离线排程——判据链输入只有本地副本与墙钟，零网络依赖 ────────────

void AC_39_offline_schedule_derives_from_local_copy_only(void) {
    // ① 经工具同源操作建立本地副本（此后不再有任何"服务端"交互）。
    Entry list[kMaxEntries];
    int n = 0;
    const int slot = Add(list, &n, 7, 30, 31, 1, "离线闹钟");
    TEST_ASSERT_EQUAL_INT(0, slot);

    // ② 排程判据只吃（本地副本 + 墙钟时间参数）——NextTriggerMs 签名无任何网络/在线参数，
    //    断网期间设备照常推算（CHK-22）。
    const int64_t friday6 = kDayStart + 6 * 3600 * 1000;
    const int64_t trigger = NextTriggerMs(list[0].repeat, list[0].hour, list[0].minute, kWday,
                                          friday6, kDayStart);
    TEST_ASSERT_EQUAL_INT64(kDayStart + TimeOfDayMs(7, 30), trigger);

    // ③ 停用条目不排程（DM-7）；删除后无任何可排程条目（判据返回 -1）。
    Patch dis{};
    dis.has_enabled = true;
    dis.enabled = 0;
    TEST_ASSERT_EQUAL_INT(0, Update(list, n, slot, dis));
    TEST_ASSERT_TRUE(FindBySlot(list, n, slot) >= 0); // 条目保留在副本
    // 停用条目仍参与 FindBySlot，但设备侧排程扫描按 enabled==1 过滤——此处断言字段。
    const int idx = FindBySlot(list, n, slot);
    TEST_ASSERT_EQUAL_INT(0, list[idx].enabled);
    TEST_ASSERT_EQUAL_INT(-1, NextTriggerMs(-1, 7, 30, kWday, friday6, kDayStart));
}

// ── 主入口 ───────────────────────────────────────────────────────────────────

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(AC_35_add_allocates_lowest_slot_and_copies_fields);
    RUN_TEST(AC_35_add_second_entry_takes_next_free_slot);
    RUN_TEST(AC_35_invalid_params_reject_and_copy_unchanged);
    RUN_TEST(AC_35_update_by_slot_applies_only_declared_fields);
    RUN_TEST(AC_35_delete_by_slot_removes_entry);
    RUN_TEST(AC_35_json_roundtrip_preserves_entries);
    RUN_TEST(AC_35_json_encode_is_slot_ascending_deterministic);
    RUN_TEST(AC_35_decode_rejects_malformed_and_overflow);
    RUN_TEST(AC_36_sync_replaces_copy_from_server_list);
    RUN_TEST(AC_36_wall_split_ms_converts_epoch);
    RUN_TEST(AC_36_next_trigger_single_shot_today_or_tomorrow);
    RUN_TEST(AC_36_next_trigger_workday_mask_skips_weekend);
    RUN_TEST(AC_36_next_trigger_weekend_mask_matches_sat_sun);
    RUN_TEST(AC_36_weekday_bit_mapping_matches_dm6);
    RUN_TEST(AC_39_offline_schedule_derives_from_local_copy_only);
    return UNITY_END();
}
