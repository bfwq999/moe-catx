// reminder_core.h — 自定义提醒执行能力的**判据内核**（moecat-remind 第 5 轮 / F-7 / AC-41~43 / DM-7.1）。
//
// 与 alarm_core.h 同例的零依赖判据头：AC-41（工具落盘与槽位回包 / 非法参数拒改副本）、
// AC-42（墙钟校正 / interval+生效时间段+重复日本地推算）、AC-43（条目本体形状 / ≤10 条
// 上限 / 断网照常触发——判据零网络依赖）的判定全是纯数据与纯逻辑。设备侧实现与 host
// 测试共用同一份代码（测试断言的就是真正生效的那份判据）。
//
// 零平台依赖（只用 stddef/stdint/string/cstdio）；周位掩码/墙钟拆分等公共判据直接复用
// alarm_core.h（同命名空间 app::alarm，闹钟/自定义提醒共用 DM-6 掩码语义与 CHK-20 口径）。

#ifndef APP_ALARM_REMINDER_CORE_H_
#define APP_ALARM_REMINDER_CORE_H_

#include <cstdio>
#include <cstdint>
#include <cstring>

#include "alarm_core.h"  // WeekdayBit / alarm::kMsPerDay / WallSplitMs（同族公共判据）

namespace app {
namespace reminder {

// ── 常量口径（DM-7.1 / AC-24 / C-9，字段约束原文）────────────────────────────

// 本地副本条目上限：≤10 条（DEC-12b，与闹钟同口径但命名空间独立）。
constexpr int kMaxEntries = 10;

// 槽位范围：设备本地槽位 id 0–9（DM-7.1；服务端回填 custom 行 device_slot）。
constexpr int kSlotMin = 0;
constexpr int kSlotMax = 9;

// 字段约束：间隔 1–1440 分钟（API-4 / C-9）、days 掩码 0–127（0=每天，DM-6 语义——
// 注意与闹钟 repeat 0=单次不同，两套语义不得串用）、生效时间段 start<end（严格早于）。
constexpr int kIntervalMin = 1;
constexpr int kIntervalMax = 1440;
constexpr int kDaysMax = 127;

// title / content 存储缓冲上限（超长截断不拒绝——均非执行要素，仅展示/上行用）。
constexpr int kTitleMax = 32;
constexpr int kContentMax = 96;

// 到点匹配容差（esp_timer 毫秒级触发与墙钟推算之间的漂移护栏；闹钟按整分钟匹配，
// 提醒按 interval 网格匹配，容差取 30s）。
constexpr int64_t kTriggerToleranceMs = 30 * 1000;

// 错误码（负值；调用方据此回错误且不改副本，AC-41）。
constexpr int kErrInterval = -1;    // interval_minutes 越界（1–1440）
constexpr int kErrWindow = -2;      // 生效时间段非法（须 start<end）
constexpr int kErrDays = -3;        // days 掩码越界（0–127）
constexpr int kErrEnabled = -4;     // enabled 非 0/1
constexpr int kErrFull = -5;        // 已达 10 条上限 / sync 条数越界
constexpr int kErrNoSlot = -6;      // update/delete/sync 寻址的 slot 不存在
constexpr int kErrSlotRange = -7;   // slot 越出 0–9
constexpr int kErrSlotDup = -8;     // sync 下发槽位重复

// ── 条目本体（DM-7.1 littlefs `/reminder/reminders.json` 条目形状，C-9 工具参数）──

struct Entry {
    int slot = 0;                  // 设备本地槽位 id 0–9；add 由固件分配并回包
    int enabled = 1;               // 0/1；停用条目保留在副本、不排程（DM-7.1）
    int interval_minutes = 60;     // 1–1440 触发间隔（分钟）
    int start_hour = 8;            // 生效时间段 start<end（严格）
    int start_minute = 0;
    int end_hour = 20;
    int end_minute = 0;
    int days = 31;                 // 0–127 周位掩码；**0=每天**（DM-6，与闹钟 0=单次不同）
    char title[kTitleMax] = {0};   // 可空
    char content[kContentMax] = {0};  // 播报内容（在线上行文本 / 离线屏显文字）
};

// "HH:MM" → (hour, minute)；非法返回 false（固定宽度 HH:MM，与 REST/API-4 同口径）。
inline bool ParseHHMM(const char* s, int* hour, int* minute) {
    if (s == nullptr || strlen(s) != 5 || s[2] != ':') {
        return false;
    }
    for (int i = 0; i < 5; ++i) {
        if (i == 2) {
            continue;
        }
        if (s[i] < '0' || s[i] > '9') {
            return false;
        }
    }
    const int h = (s[0] - '0') * 10 + (s[1] - '0');
    const int m = (s[3] - '0') * 10 + (s[4] - '0');
    if (h > 23 || m > 59) {
        return false;
    }
    *hour = h;
    *minute = m;
    return true;
}

// (hour, minute) → 固定宽度 "HH:MM"。
inline void FormatHHMM(int hour, int minute, char* out, size_t cap) {
    snprintf(out, cap, "%02d:%02d", hour, minute);
}

// ── 参数校验（AC-41：非法参数返回错误、不改本地副本）────────────────────────

inline int Validate(int interval_minutes, int start_hour, int start_minute,
                    int end_hour, int end_minute, int days, int enabled) {
    if (interval_minutes < kIntervalMin || interval_minutes > kIntervalMax) {
        return kErrInterval;
    }
    if (start_hour < 0 || start_hour > 23 || start_minute < 0 || start_minute > 59 ||
        end_hour < 0 || end_hour > 23 || end_minute < 0 || end_minute > 59) {
        return kErrWindow;
    }
    const int start_tod = start_hour * 60 + start_minute;
    const int end_tod = end_hour * 60 + end_minute;
    if (start_tod >= end_tod) {
        return kErrWindow;  // 起始时间不早于结束时间（AC-24 同口径：拒绝）
    }
    if (days < 0 || days > kDaysMax) {
        return kErrDays;
    }
    if (enabled != 0 && enabled != 1) {
        return kErrEnabled;
    }
    return 0;
}

// ── 副本增删改（AC-41 / DM-7.1 ≤10 条上限）──────────────────────────────────

// 在副本中分配最小空闲槽位（0–9）；满返回 -1。
inline int AllocSlot(const Entry* list, int n) {
    for (int slot = kSlotMin; slot <= kSlotMax; ++slot) {
        bool used = false;
        for (int i = 0; i < n; ++i) {
            if (list[i].slot == slot) {
                used = true;
                break;
            }
        }
        if (!used) {
            return slot;
        }
    }
    return -1;
}

// 按 slot 查找下标；未找到返回 -1。
inline int FindBySlot(const Entry* list, int n, int slot) {
    for (int i = 0; i < n; ++i) {
        if (list[i].slot == slot) {
            return i;
        }
    }
    return -1;
}

// 拷贝字符串（截断保安全；dst 缓冲含结束符）。
inline void CopyStr(char* dst, size_t cap, const char* src) {
    if (src == nullptr) {
        dst[0] = '\0';
        return;
    }
    size_t len = strlen(src);
    if (len >= cap) {
        len = cap - 1;
    }
    memcpy(dst, src, len);
    dst[len] = '\0';
}

// add：校验 → 上限 → 槽位分配 → 写入。成功返回分配的槽位（≥0）；
// 校验失败 / 已满返回负值，且**不改动副本**（AC-41 非法参数不改副本）。
inline int Add(Entry* list, int* n, int interval_minutes, int start_hour, int start_minute,
               int end_hour, int end_minute, int days, int enabled,
               const char* title, const char* content) {
    if (enabled != 0 && enabled != 1) {
        enabled = 1;
    }
    const int v = Validate(interval_minutes, start_hour, start_minute, end_hour, end_minute,
                           days, enabled);
    if (v != 0) {
        return v;
    }
    if (*n >= kMaxEntries) {
        return kErrFull;  // 达 10 条上限（DEC-12b），拒加回错误
    }
    const int slot = AllocSlot(list, *n);
    if (slot < 0) {
        return kErrFull;
    }
    Entry* e = &list[*n];
    e->slot = slot;
    e->interval_minutes = interval_minutes;
    e->start_hour = start_hour;
    e->start_minute = start_minute;
    e->end_hour = end_hour;
    e->end_minute = end_minute;
    e->days = days;
    e->enabled = enabled;
    CopyStr(e->title, kTitleMax, title);
    CopyStr(e->content, kContentMax, content);
    ++(*n);
    return slot;
}

// update 的补丁：各字段 has_* 标记可选（C-9 update 入参 slot + 全字段可选）。
struct Patch {
    bool has_interval = false;
    int interval_minutes = 60;
    bool has_start = false;   // has_start/has_end 置位时 hour/minute 同时有效
    int start_hour = 8;
    int start_minute = 0;
    bool has_end = false;
    int end_hour = 20;
    int end_minute = 0;
    bool has_days = false;
    int days = 31;
    bool has_enabled = false;
    int enabled = 1;
    const char* title = nullptr;    // nullptr = 不改；非空（含空串）= 覆盖
    const char* content = nullptr;  // 同上
};

// update：按 slot 寻址；先合成新值整体校验，任一字段非法即返回负值且**不改副本**；
// 目标槽位不存在返回 kErrNoSlot。成功返回 0。
inline int Update(Entry* list, int n, int slot, const Patch& patch) {
    const int idx = FindBySlot(list, n, slot);
    if (idx < 0) {
        return kErrNoSlot;
    }
    const int interval = patch.has_interval ? patch.interval_minutes : list[idx].interval_minutes;
    const int sh = patch.has_start ? patch.start_hour : list[idx].start_hour;
    const int sm = patch.has_start ? patch.start_minute : list[idx].start_minute;
    const int eh = patch.has_end ? patch.end_hour : list[idx].end_hour;
    const int em = patch.has_end ? patch.end_minute : list[idx].end_minute;
    const int days = patch.has_days ? patch.days : list[idx].days;
    const int enabled = patch.has_enabled ? patch.enabled : list[idx].enabled;
    const int v = Validate(interval, sh, sm, eh, em, days, enabled);
    if (v != 0) {
        return v;  // 越界参数：不改副本（AC-41）
    }
    list[idx].interval_minutes = interval;
    list[idx].start_hour = sh;
    list[idx].start_minute = sm;
    list[idx].end_hour = eh;
    list[idx].end_minute = em;
    list[idx].days = days;
    list[idx].enabled = enabled;
    if (patch.title != nullptr) {
        CopyStr(list[idx].title, kTitleMax, patch.title);
    }
    if (patch.content != nullptr) {
        CopyStr(list[idx].content, kContentMax, patch.content);
    }
    return 0;
}

// delete：按 slot 移除（后位前移保序）；不存在返回 kErrNoSlot，成功返回 0。
inline int Remove(Entry* list, int* n, int slot) {
    const int idx = FindBySlot(list, *n, slot);
    if (idx < 0) {
        return kErrNoSlot;
    }
    for (int i = idx; i + 1 < *n; ++i) {
        list[i] = list[i + 1];
    }
    --(*n);
    return 0;
}

// sync 全量覆盖（AC-42：以服务端下发列表为准重建本地副本）。
// 逐条校验：任一条非法 / 槽位重复 / 超过 10 条 / slot 越界 → 返回负值且**不改副本**。
// 服务端为配置真相：slot 直接采用下发值（不重新分配）。成功返回条数。
inline int SyncReplace(Entry* list, int* n, const Entry* in, int m) {
    if (m < 0 || m > kMaxEntries) {
        return kErrFull;
    }
    for (int i = 0; i < m; ++i) {
        if (in[i].slot < kSlotMin || in[i].slot > kSlotMax) {
            return kErrSlotRange;
        }
        const int v = Validate(in[i].interval_minutes, in[i].start_hour, in[i].start_minute,
                               in[i].end_hour, in[i].end_minute, in[i].days, in[i].enabled);
        if (v != 0) {
            return v;
        }
        for (int j = 0; j < i; ++j) {
            if (in[j].slot == in[i].slot) {
                return kErrSlotDup;
            }
        }
    }
    for (int i = 0; i < m; ++i) {
        list[i] = in[i];
    }
    *n = m;
    return m;
}

// ── 本体 JSON 编解码（littlefs `/reminder/reminders.json`，DM-7.1）────────────

// 编码为确定性 JSON（槽位升序）：{"reminders":[{slot,enabled,interval_minutes,
// start_time,end_time,days,title,content},...]}。返回写出字节数（不含结束符）；
// 缓冲不足返回 -1（宁可失败，不写半截 JSON）。
inline int EncodeJson(const Entry* list, int n, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return -1;
    }
    Entry sorted[kMaxEntries];
    int m = 0;
    for (int i = 0; i < n && m < kMaxEntries; ++i) {
        sorted[m++] = list[i];
    }
    for (int i = 0; i < m; ++i) {
        for (int j = i + 1; j < m; ++j) {
            if (sorted[j].slot < sorted[i].slot) {
                Entry t = sorted[i];
                sorted[i] = sorted[j];
                sorted[j] = t;
            }
        }
    }
    size_t pos = 0;
    auto put = [&](const char* s) -> bool {
        const size_t len = strlen(s);
        if (pos + len + 1 > cap) {
            return false;
        }
        memcpy(out + pos, s, len);
        pos += len;
        return true;
    };
    // title/content 中的 " 与 \ 与控制字符最小转义（保证 JSON 合法）。
    auto put_str = [&](const char* s) -> bool {
        char esc[8];
        for (const char* p = s; *p != '\0'; ++p) {
            const char* rep = nullptr;
            if (*p == '"') {
                rep = "\\\"";
            } else if (*p == '\\') {
                rep = "\\\\";
            } else if ((unsigned char)*p < 0x20) {
                snprintf(esc, sizeof(esc), "\\u%04x", (unsigned char)*p);
                rep = esc;
            } else {
                if (pos + 2 > cap) {
                    return false;
                }
                out[pos++] = *p;
                continue;
            }
            if (pos + strlen(rep) + 1 > cap) {
                return false;
            }
            memcpy(out + pos, rep, strlen(rep));
            pos += strlen(rep);
        }
        return true;
    };
    if (!put("{\"reminders\":[")) {
        return -1;
    }
    char start_buf[8] = {0};
    char end_buf[8] = {0};
    for (int i = 0; i < m; ++i) {
        FormatHHMM(sorted[i].start_hour, sorted[i].start_minute, start_buf, sizeof(start_buf));
        FormatHHMM(sorted[i].end_hour, sorted[i].end_minute, end_buf, sizeof(end_buf));
        char head[192];
        snprintf(head, sizeof(head),
                 "{\"slot\":%d,\"enabled\":%s,\"interval_minutes\":%d,\"start_time\":\"%s\","
                 "\"end_time\":\"%s\",\"days\":%d,\"title\":\"",
                 sorted[i].slot, sorted[i].enabled != 0 ? "true" : "false",
                 sorted[i].interval_minutes, start_buf, end_buf, sorted[i].days);
        if (!put(head) || !put_str(sorted[i].title) || !put("\",\"content\":\"") ||
            !put_str(sorted[i].content) || !put(i + 1 < m ? "\"}," : "\"}]")) {
            return -1;
        }
    }
    if (m == 0) {
        if (!put("]}")) {  // 空副本：补数组与对象收尾
            return -1;
        }
    } else if (!put("}")) {
        return -1;
    }
    out[pos] = '\0';
    return static_cast<int>(pos);
}

// 解码 reminders.json 本体为条目数组。容错与闹钟 DecodeJson 同口径：忽略未知键与空白；
// enabled 接受 true/false/0/1；start_time/end_time 固定 "HH:MM"。
// 返回条数（≥0）；-1 形状非法、-2 条目字段越界。整体拒绝，不产生半副本。
inline int DecodeJson(const char* json, Entry* out, int cap) {
    if (json == nullptr || out == nullptr || cap <= 0) {
        return -1;
    }
    const char* p = json;
    auto skip_ws = [&]() {
        while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') {
            ++p;
        }
    };
    auto expect = [&](char c) -> bool {
        skip_ws();
        if (*p != c) {
            return false;
        }
        ++p;
        return true;
    };
    auto parse_int = [&](int* v) -> bool {
        skip_ws();
        bool neg = false;
        if (*p == '-') {
            neg = true;
            ++p;
        }
        if (*p < '0' || *p > '9') {
            return false;
        }
        long acc = 0;
        while (*p >= '0' && *p <= '9') {
            acc = acc * 10 + (*p - '0');
            ++p;
        }
        *v = neg ? -static_cast<int>(acc) : static_cast<int>(acc);
        return true;
    };
    auto parse_string = [&](char* dst, size_t dstcap) -> bool {
        if (!expect('"')) {
            return false;
        }
        size_t w = 0;
        while (*p != '"') {
            if (*p == '\0') {
                return false;
            }
            char c = *p;
            if (c == '\\') {
                ++p;
                if (*p == '\0') {
                    return false;
                }
                c = *p;
                if (c == 'n') {
                    c = '\n';
                } else if (c == 't') {
                    c = '\t';
                } else if (c == 'r') {
                    c = '\r';
                } else if (c == 'u') {
                    unsigned code = 0;
                    for (int k = 1; k <= 4; ++k) {
                        const char h = p[k];
                        unsigned d;
                        if (h >= '0' && h <= '9') {
                            d = static_cast<unsigned>(h - '0');
                        } else if (h >= 'a' && h <= 'f') {
                            d = static_cast<unsigned>(h - 'a' + 10);
                        } else if (h >= 'A' && h <= 'F') {
                            d = static_cast<unsigned>(h - 'A' + 10);
                        } else {
                            return false;
                        }
                        code = code * 16 + d;
                    }
                    if (p[1] == '\0' || p[2] == '\0' || p[3] == '\0' || p[4] == '\0') {
                        return false;
                    }
                    p += 4;
                    c = static_cast<char>(code & 0xFF);
                }
            }
            if (w + 1 < dstcap) {
                dst[w++] = c;
            }
            ++p;
        }
        dst[w] = '\0';
        ++p;
        return true;
    };

    if (!expect('{')) {
        return -1;
    }
    skip_ws();
    if (*p == '}') {  // 空对象：空副本
        ++p;
        skip_ws();
        return (*p == '\0') ? 0 : -1;
    }
    if (!expect('"') || strncmp(p, "reminders", 9) != 0) {
        return -1;
    }
    p += 9;
    if (!expect('"') || !expect(':') || !expect('[')) {
        return -1;
    }
    int count = 0;
    skip_ws();
    if (*p == ']') {
        ++p;
    } else {
        for (;;) {
            if (count >= cap) {
                return -1;  // 超 10 条：整体拒绝（DM-7.1 上限）
            }
            Entry* e = &out[count];
            *e = Entry{};  // 缺省启用
            if (!expect('{')) {
                return -1;
            }
            skip_ws();
            if (*p == '}') {
                ++p;
            } else {
                bool have_slot = false, have_iv = false, have_st = false, have_et = false,
                     have_days = false, have_en = false;
                for (;;) {
                    skip_ws();
                    if (*p != '"') {
                        return -1;
                    }
                    ++p;
                    const char* key = p;
                    size_t klen = 0;
                    while (*p != '"') {
                        if (*p == '\0') {
                            return false;
                        }
                        ++p;
                        ++klen;
                    }
                    ++p;
                    if (!expect(':')) {
                        return -1;
                    }
                    int iv = 0;
                    if (klen == 4 && strncmp(key, "slot", 4) == 0) {
                        if (!parse_int(&iv)) {
                            return -1;
                        }
                        e->slot = iv;
                        have_slot = true;
                    } else if (klen == 16 && strncmp(key, "interval_minutes", 16) == 0) {
                        if (!parse_int(&iv)) {
                            return -1;
                        }
                        e->interval_minutes = iv;
                        have_iv = true;
                    } else if (klen == 10 && strncmp(key, "start_time", 10) == 0) {
                        char buf[8];
                        if (!parse_string(buf, sizeof(buf)) ||
                            !ParseHHMM(buf, &e->start_hour, &e->start_minute)) {
                            return -1;
                        }
                        have_st = true;
                    } else if (klen == 8 && strncmp(key, "end_time", 8) == 0) {
                        char buf[8];
                        if (!parse_string(buf, sizeof(buf)) ||
                            !ParseHHMM(buf, &e->end_hour, &e->end_minute)) {
                            return -1;
                        }
                        have_et = true;
                    } else if (klen == 4 && strncmp(key, "days", 4) == 0) {
                        if (!parse_int(&iv)) {
                            return -1;
                        }
                        e->days = iv;
                        have_days = true;
                    } else if (klen == 7 && strncmp(key, "enabled", 7) == 0) {
                        skip_ws();
                        if (*p == 't') {
                            if (strncmp(p, "true", 4) != 0) {
                                return -1;
                            }
                            p += 4;
                            e->enabled = 1;
                        } else if (*p == 'f') {
                            if (strncmp(p, "false", 5) != 0) {
                                return -1;
                            }
                            p += 5;
                            e->enabled = 0;
                        } else if (parse_int(&iv) && (iv == 0 || iv == 1)) {
                            e->enabled = iv;
                        } else {
                            return -1;
                        }
                        have_en = true;
                    } else if (klen == 5 && strncmp(key, "title", 5) == 0) {
                        if (!parse_string(e->title, kTitleMax)) {
                            return -1;
                        }
                    } else if (klen == 7 && strncmp(key, "content", 7) == 0) {
                        if (!parse_string(e->content, kContentMax)) {
                            return -1;
                        }
                    } else {
                        // 未知键：消费其值（字符串 / 数字 / 布尔 / 嵌套一律吞掉）。
                        skip_ws();
                        if (*p == '"') {
                            char sink[kContentMax];
                            if (!parse_string(sink, sizeof(sink))) {
                                return -1;
                            }
                        } else if (*p == '{' || *p == '[') {
                            int depth = 0;
                            do {
                                if (*p == '{' || *p == '[') {
                                    ++depth;
                                } else if (*p == '}' || *p == ']') {
                                    --depth;
                                } else if (*p == '\0') {
                                    return -1;
                                }
                                ++p;
                            } while (depth > 0);
                        } else {
                            while (*p != ',' && *p != '}' && *p != ']' && *p != '\0') {
                                ++p;
                            }
                        }
                    }
                    skip_ws();
                    if (*p == ',') {
                        ++p;
                        continue;
                    }
                    break;
                }
                if (!expect('}')) {
                    return -1;
                }
                if (!have_slot || !have_iv || !have_st || !have_et || !have_days || !have_en) {
                    return -1;  // 条目缺键：整体拒绝（DM-7.1 字段全必填）
                }
            }
            if (Validate(e->interval_minutes, e->start_hour, e->start_minute, e->end_hour,
                         e->end_minute, e->days, e->enabled) != 0) {
                return -2;  // 条目字段越界
            }
            ++count;
            skip_ws();
            if (*p == ',') {
                ++p;
                skip_ws();
                continue;
            }
            break;
        }
        if (!expect(']')) {
            return -1;
        }
    }
    if (!expect('}')) {
        return -1;
    }
    skip_ws();
    if (*p != '\0') {
        return -1;  // 尾部多余字符：整体拒绝
    }
    return count;
}

// ── 间隔 + 生效时间段 + 重复日本地推算下一次触发（AC-42 / AC-27）────────────

// 生效时间段在当天的毫秒口径。
inline int64_t ReminderStartMs(const Entry& e) {
    return (static_cast<int64_t>(e.start_hour) * 60 + e.start_minute) * 60 * 1000;
}
inline int64_t ReminderEndMs(const Entry& e) {
    return (static_cast<int64_t>(e.end_hour) * 60 + e.end_minute) * 60 * 1000;
}

// 间隔触发网格推算下一次触发时刻（墙钟 epoch ms 口径）：
//   触发时刻 = 当日零点 + start + k*interval（k=0,1,…），且 ≤ 当日零点 + end（闭区间，
//   即 end 时刻本身可触发）；days==0 每天可触发，days!=0 当日位匹配才可触发（DM-6：
//   提醒 days 语义 0=每天，与闹钟 repeat 0=单次不同，两套判据不串用）。
//   从今天起 7 天内找第一个「晚于 now」的网格点（interval ≤1440 保证窗口内至少一个点）。
// 参数 tm_wday / now_epoch_ms / now_daystart_ms 描述当前墙钟（调用方由 localtime/time 派生，
// 内核不依赖任何平台时间 API——设备侧与 host 测试各用自己的时间源喂同一份判据）。
// 无可触发时刻 / 异常输入返回 -1。
inline int64_t NextTriggerMs(const Entry& e, int tm_wday, int64_t now_epoch_ms,
                             int64_t now_daystart_ms) {
    const int v = Validate(e.interval_minutes, e.start_hour, e.start_minute, e.end_hour,
                           e.end_minute, e.days, e.enabled);
    if (v != 0) {
        return -1;
    }
    if (tm_wday < 0 || tm_wday > 6 || now_epoch_ms < 0 || now_daystart_ms < 0) {
        return -1;
    }
    const int64_t start_ms = ReminderStartMs(e);
    const int64_t end_ms = ReminderEndMs(e);
    const int64_t interval_ms = static_cast<int64_t>(e.interval_minutes) * 60 * 1000;
    for (int d = 0; d < 7; ++d) {
        int wday = tm_wday + d;
        if (wday >= 7) {
            wday -= 7;
        }
        if (e.days != 0 && (e.days & alarm::WeekdayBit(wday)) == 0) {
            continue;
        }
        const int64_t day0 = now_daystart_ms + static_cast<int64_t>(d) * alarm::kMsPerDay;
        for (int64_t t = day0 + start_ms; t <= day0 + end_ms; t += interval_ms) {
            if (t > now_epoch_ms) {
                return t;
            }
        }
    }
    return -1;
}

// 到点匹配（OnTrigger 判据）：条目启用、当日重复位匹配（days==0 每天可触发）且当前
// 墙钟落在其触发网格某点的容差带内（|now - t_k| ≤ kTriggerToleranceMs）。
inline bool MatchesNow(const Entry& e, int tm_wday, int64_t now_epoch_ms,
                       int64_t now_daystart_ms) {
    if (e.enabled == 0) {
        return false;
    }
    if (e.days != 0 && (e.days & alarm::WeekdayBit(tm_wday)) == 0) {
        return false;
    }
    const int64_t start_ms = ReminderStartMs(e);
    const int64_t end_ms = ReminderEndMs(e);
    const int64_t interval_ms = static_cast<int64_t>(e.interval_minutes) * 60 * 1000;
    const int64_t tod = now_epoch_ms - now_daystart_ms;
    if (tod < start_ms || tod > end_ms + kTriggerToleranceMs) {
        return false;
    }
    // 当前时刻距最近网格点（锚 start、步长 interval）的偏差 ≤ 容差。
    const int64_t rel = tod - start_ms;
    const int64_t k = (rel + kTriggerToleranceMs) / interval_ms;  // 取可能命中的最近档
    const int64_t t_k = start_ms + k * interval_ms;
    if (t_k > end_ms + kTriggerToleranceMs) {
        return false;
    }
    const int64_t diff = tod - t_k;
    return diff <= kTriggerToleranceMs && diff >= -kTriggerToleranceMs;
}

}  // namespace reminder
}  // namespace app

#endif  // APP_ALARM_REMINDER_CORE_H_
