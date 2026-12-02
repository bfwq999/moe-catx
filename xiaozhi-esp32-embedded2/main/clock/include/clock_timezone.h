// 设备时区设置纯逻辑（clock-theme 20261114_device-timezone，T56 / embedded2-api.md §1.13）。
//
// 服务端经 xiaozhi 通道下发 {"type":"xiaozhi","action":"self.device.set_timezone",
// "timezone_offset":<分钟,东为正>}（无 url——非下载类动作），本组件据偏移构造 newlib
// TZ 串（POSIX TZ 的偏移是「本地 = UTC − offset」取反语义：+480 ⇒ "UTC-8"、
// -300 ⇒ "UTC+5"、+330 ⇒ "UTC-5:30"）并 setenv + tzset（实现落 clock_timezone.cc）。
// 零 tzdata 依赖、不支持夏令时（用户裁定，design.md 取舍 7）。
//
// 本头零 IDF 依赖（仅 libc），host 单元测试直接覆盖（test/clock/test_clock_timezone.cc）。
// 越界/非法 offset ⇒ 校验函数返回 false，调用方忽略并维持既有 TZ（AC-33：不得崩溃、不得写 NVS）。

#ifndef APP_CLOCK_CLOCK_TIMEZONE_H_
#define APP_CLOCK_CLOCK_TIMEZONE_H_

#include <cstdio>
#include <cstring>

#include "clock_theme_field.h"   // 复用忽略大小写比较（同域单点）

namespace app {
namespace clock {

// 下发动作名（与服务端 set_device_timezone.py 的 DEVICE_SET_TIMEZONE_ACTION 对齐）
constexpr const char* kDeviceSetTimezoneAction = "self.device.set_timezone";

// timezone_offset 合法范围（分钟，东为正）；与迁移 CHECK / 服务端校验同口径
constexpr int kTimezoneOffsetMin = -86400;
constexpr int kTimezoneOffsetMax = 86400;
// 出厂默认：UTC+8（对齐 OTA 既有 timezone_offset=8，CHK-3）
constexpr int kTimezoneOffsetDefault = 480;
// NVS 持久化键（int32 分钟；启动装载与下发写入同键，data-model.md §5.3.4）
constexpr const char* kNvsTimezoneKey = "timezone_offset";

// 是否为本组件的时区设置动作：仅当**显式**等于约定动作名（忽略大小写）⇒ true。
// 不认空串（空 action 归属既有数字人通道，同 clock_theme_field.h 兼容性纪律），
// 与 self.clock.update_and_reload / update_sleep_theme 互不误判。
inline bool ClockTimezoneActionIsSet(const char* action) {
    if (action == nullptr || action[0] == '\0') {
        return false;
    }
    return ClockThemeEqIgnoreAsciiCase(action, kDeviceSetTimezoneAction);
}

// 范围校验：[-86400, 86400] 内的分钟数 ⇒ true
inline bool ClockTimezoneOffsetIsValid(int offset) {
    return offset >= kTimezoneOffsetMin && offset <= kTimezoneOffsetMax;
}

// 由 timezone_offset 构造 newlib TZ 串（写入 out，含 NUL ≤ cap 返回 true）。
//   符号取反：offset ≥ 0（东半球）⇒ TZ 用 '-'；offset < 0 ⇒ '+'。
//   abs 分钟拆 hh[:mm]：+480 ⇒ "UTC-8"、-300 ⇒ "UTC+5"、+330 ⇒ "UTC-5:30"、0 ⇒ "UTC0"。
//   越界/非法 offset ⇒ false（调用方忽略并维持既有 TZ，AC-33）。
inline bool ClockTimezoneBuildTzString(int offset, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return false;
    }
    if (!ClockTimezoneOffsetIsValid(offset)) {
        return false;
    }
    const char sign = offset >= 0 ? '-' : '+';
    const int abs_min = offset >= 0 ? offset : -offset;
    const int hh = abs_min / 60;
    const int mm = abs_min % 60;
    int n;
    if (hh == 0 && mm == 0) {
        n = std::snprintf(out, cap, "UTC0");            // 零偏移规范形（无符号）
    } else if (mm == 0) {
        n = std::snprintf(out, cap, "UTC%c%d", sign, hh);
    } else {
        n = std::snprintf(out, cap, "UTC%c%d:%d", sign, hh, mm);
    }
    return n > 0 && static_cast<size_t>(n) < cap;
}

// 从下行 xiaozhi 帧提取 "timezone_offset" 整数值（容忍 "key":value 与 "key": value 空格变体，
// 同 xiaozhi_theme_field.h 口径；键名带引号整串匹配，天然防键前缀误命中）。
// 字段缺失 / 冒号缺失 / 非整数 / 溢出一律返回 false（调用方安全跳过）。
inline bool ClockTimezoneOffsetFieldExtract(const char* json, int* offset_out) {
    if (json == nullptr || offset_out == nullptr) {
        return false;
    }
    static constexpr char kKey[] = "\"timezone_offset\"";
    const char* p = json;
    while ((p = std::strstr(p, kKey)) != nullptr) {
        const char* q = p + sizeof(kKey) - 1;   // 跳过带引号键名
        while (*q == ' ' || *q == '\t') {
            ++q;
        }
        if (*q != ':') {
            p += sizeof(kKey) - 1;              // 非 "timezone_offset" 键（防御性续找）
            continue;
        }
        ++q;
        while (*q == ' ' || *q == '\t') {
            ++q;
        }
        // 解析可选负号 + 数字串（遇非数字终止；无数字 ⇒ 非法）
        bool negative = false;
        if (*q == '-' || *q == '+') {
            negative = (*q == '-');
            ++q;
        }
        if (*q < '0' || *q > '9') {
            p += sizeof(kKey) - 1;
            continue;
        }
        long value = 0;
        while (*q >= '0' && *q <= '9') {
            value = value * 10 + (*q - '0');
            if (value > 100000000L) {           // 溢出护栏（范围上限 86400，超界截断为非法）
                value = 100000000L;
                break;
            }
            ++q;
        }
        *offset_out = negative ? static_cast<int>(-value) : static_cast<int>(value);
        return true;
    }
    return false;
}

// ── IDF 侧实现声明（实现在 clock_timezone.cc；签名零 IDF 类型，host 侧不可链接）──

// 应用时区（AC-30）：校验 → 构造 TZ 串 → setenv("TZ") + tzset() → NVS 持久化
// （键 kNvsTimezoneKey，int32，与启动读取同键）。越界/非法 ⇒ 忽略并维持既有 TZ、
// 不写 NVS（AC-33），返回 false；NVS 写失败 ⇒ 本次 TZ 仍内存生效并告警一次，返回 true。
bool ClockTimezoneApply(int offset);

// 启动装载（AC-31）：读 NVS kNvsTimezoneKey（int32），无键/损坏 ⇒ 应用默认
// kTimezoneOffsetDefault（UTC-8）再分解本地时间；返回实际应用的偏移。
int ClockTimezoneLoadFromNvs();

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_TIMEZONE_H_
