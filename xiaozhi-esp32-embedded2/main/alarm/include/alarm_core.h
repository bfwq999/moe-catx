// alarm_core.h — 闹钟执行能力的**判据内核**（moecat-remind T19 / F-7 / AC-35 / AC-36 / AC-39 / DM-7）。
//
// 为什么单独成零依赖头文件（沿 clock_lifecycle.h 先例）：`alarm_app.cc` / `alarm_store.cc`
// 依赖 IDF（任务、littlefs、NVS、MCP、codec），无法在 host 侧直接编译断言；而 AC-35（工具
// 落盘与槽位回包 / 非法参数拒改副本）、AC-36（墙钟校正 / repeat 本地推算）、AC-39（断网
// 离线排程，判据本身零网络依赖）与 DM-7（条目本体形状 / ≤10 条上限）的判定**全是纯数据与
// 纯逻辑**。把判据收敛到本头文件，设备侧实现与 host 侧测试共用同一份代码——测试断言的就
// 是真正生效的那份判据，不是另写的实现。
//
// 零平台依赖（只用 stddef/stdint/string/cstdio），host 可直接编译（unittest 纪律 U-11/U-17）。
// 头文件为 C++ 形态（inline 函数 + lambda），与 clock_lifecycle.h 同例；QEMU IT（.c）不直接
// 包含本头，经 `test_alarm_it_shim.cc` 桥接真实设备代码。

#ifndef APP_ALARM_ALARM_CORE_H_
#define APP_ALARM_ALARM_CORE_H_

#include <cstdio>
#include <cstdint>
#include <cstring>

namespace app {
namespace alarm {

// ── 常量口径（DM-7 / AC-12 / DM-6，字段约束原文）────────────────────────────

// 本地副本条目上限：≤10 条（与 AC-12 移动端闹钟上限一致），超限拒加回错误。
constexpr int kMaxEntries = 10;

// 槽位范围：设备本地槽位 id 0–9（DM-7 `slot`；服务端回填 device_slot，DM-1.F-5）。
constexpr int kSlotMin = 0;
constexpr int kSlotMax = 9;

// 字段约束（DM-7：hour 0–23 / minute 0–59 / repeat 0–127，与 DM-1.F-8/F-9/F-10 同口径）。
constexpr int kHourMax = 23;
constexpr int kMinuteMax = 59;
constexpr int kRepeatMax = 127;

// label 存储缓冲上限（DM-7 `label` 与 DM-1.F-6（remark）同源；超长截断不拒绝——标签非执行要素）。
constexpr int kLabelMax = 32;

// 单次闹钟（repeat==0）响过一轮后本会话内不再排程的排除集容量（= 全部槽位）。
constexpr int kFiredOnceCap = kMaxEntries;

// 错误码（负值；调用方据此回错误且不改副本，AC-35）。
constexpr int kErrTime = -1;        // hour/minute 越界
constexpr int kErrRepeat = -2;      // repeat 掩码越界
constexpr int kErrEnabled = -3;     // enabled 非 0/1
constexpr int kErrFull = -4;        // 已达 10 条上限 / sync 条数越界
constexpr int kErrNoSlot = -5;      // update/delete/sync 寻址的 slot 不存在
constexpr int kErrSlotRange = -6;   // slot 越出 0–9
constexpr int kErrSlotDup = -7;     // sync 下发槽位重复

// ── 条目本体（DM-7 littlefs `/alarm/alarms.json` 条目形状）──────────────────

struct Entry {
    int slot = 0;                // 设备本地槽位 id 0–9；add 由固件分配并回包
    int hour = 0;                // 0–23
    int minute = 0;              // 0–59
    int repeat = 0;              // 0–127 周位掩码（0=单次；bit0=周一 … bit5=周六 bit6=周日，DM-6）
    int enabled = 1;             // 0/1；停用条目保留在副本、不排程（DM-7）
    char label[kLabelMax] = {0}; // 可空；与 DM-1.F-6（remark）同源
};

// ── 参数校验（AC-35：非法参数返回错误、不改本地副本）────────────────────────

// 校验 alarm 字段：返回 0 合法；负值为 kErr* 错误码。
inline int Validate(int hour, int minute, int repeat, int enabled) {
    if (hour < 0 || hour > kHourMax || minute < 0 || minute > kMinuteMax) {
        return kErrTime;
    }
    if (repeat < 0 || repeat > kRepeatMax) {
        return kErrRepeat;
    }
    if (enabled != 0 && enabled != 1) {
        return kErrEnabled;
    }
    return 0;
}

// ── 副本增删改（AC-35 / DM-7 ≤10 条上限）────────────────────────────────────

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

// add：校验 → 上限 → 槽位分配 → 写入。成功返回分配的槽位（≥0）；
// 校验失败 / 已满返回负值，且**不改动副本**（AC-35 非法参数不改副本）。
// enabled 非 0/1 按 1（启用）处理；label 可空、超长截断。
inline int Add(Entry* list, int* n, int hour, int minute, int repeat, int enabled,
               const char* label) {
    if (enabled != 0 && enabled != 1) {
        enabled = 1;
    }
    const int v = Validate(hour, minute, repeat, enabled);
    if (v != 0) {
        return v;
    }
    if (*n >= kMaxEntries) {
        return kErrFull; // 达 10 条上限（AC-12 口径），拒加回错误
    }
    const int slot = AllocSlot(list, *n);
    if (slot < 0) {
        return kErrFull;
    }
    Entry* e = &list[*n];
    e->slot = slot;
    e->hour = hour;
    e->minute = minute;
    e->repeat = repeat;
    e->enabled = enabled;
    if (label != nullptr) {
        size_t len = strlen(label);
        if (len >= kLabelMax) {
            len = kLabelMax - 1;
        }
        memcpy(e->label, label, len);
        e->label[len] = '\0';
    } else {
        e->label[0] = '\0';
    }
    ++(*n);
    return slot;
}

// update 的补丁：各字段 has_* 标记可选（C-8 update 入参 hour?/minute?/repeat?/enabled?/label?）。
struct Patch {
    bool has_hour = false;
    int hour = 0;
    bool has_minute = false;
    int minute = 0;
    bool has_repeat = false;
    int repeat = 0;
    bool has_enabled = false;
    int enabled = 1;
    const char* label = nullptr; // nullptr = 不改；空串 = 清空
};

// update：按 slot 寻址；先合成新值整体校验，任一字段非法即返回负值且**不改副本**；
// 目标槽位不存在返回 kErrNoSlot。成功返回 0。
inline int Update(Entry* list, int n, int slot, const Patch& patch) {
    const int idx = FindBySlot(list, n, slot);
    if (idx < 0) {
        return kErrNoSlot;
    }
    const int hour = patch.has_hour ? patch.hour : list[idx].hour;
    const int minute = patch.has_minute ? patch.minute : list[idx].minute;
    const int repeat = patch.has_repeat ? patch.repeat : list[idx].repeat;
    const int enabled = patch.has_enabled ? patch.enabled : list[idx].enabled;
    const int v = Validate(hour, minute, repeat, enabled);
    if (v != 0) {
        return v; // 越界参数：不改副本（AC-35）
    }
    list[idx].hour = hour;
    list[idx].minute = minute;
    list[idx].repeat = repeat;
    list[idx].enabled = enabled;
    if (patch.label != nullptr) {
        size_t len = strlen(patch.label);
        if (len >= kLabelMax) {
            len = kLabelMax - 1;
        }
        memcpy(list[idx].label, patch.label, len);
        list[idx].label[len] = '\0';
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

// sync 全量覆盖（AC-36：以服务端下发列表为准重建本地副本）。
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
        const int v = Validate(in[i].hour, in[i].minute, in[i].repeat, in[i].enabled);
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

// ── 本体 JSON 编解码（littlefs `/alarm/alarms.json`，DM-7）──────────────────

// 编码为确定性 JSON（槽位升序，与列表顺序无关）：{"alarms":[{...},...]}。
// 返回写出字节数（不含结束符）；缓冲不足返回 -1（宁可失败，不写半截——掉电安全由
// littlefs 日志结构保证，这里保证不产出非法 JSON）。
inline int EncodeJson(const Entry* list, int n, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return -1;
    }
    // 槽位升序副本（≤10 条，选择排序足够）。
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
    // label 中的 " 与 \ 与控制字符最小转义（保证 JSON 合法；标签仅展示用）。
    auto put_label = [&](const char* s) -> bool {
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
    if (!put("{\"alarms\":[")) {
        return -1;
    }
    for (int i = 0; i < m; ++i) {
        char head[160];
        snprintf(head, sizeof(head),
                 "{\"slot\":%d,\"hour\":%d,\"minute\":%d,\"repeat\":%d,\"enabled\":%s,\"label\":\"",
                 sorted[i].slot, sorted[i].hour, sorted[i].minute, sorted[i].repeat,
                 sorted[i].enabled != 0 ? "true" : "false");
        if (!put(head) || !put_label(sorted[i].label) || !put(i + 1 < m ? "\"}," : "\"}]")) {
            return -1;
        }
    }
    if (m == 0) {
        if (!put("]}")) { // 空副本：补数组与对象收尾
            return -1;
        }
    } else if (!put("}")) { // 最后一条的 suffix 已含 `"}`+`]`，此处补对象收尾 `}`
        return -1;
    }
    out[pos] = '\0';
    return static_cast<int>(pos);
}

// 解码 alarms.json 本体为条目数组。容错：忽略未知键与空白；enabled 接受 true/false/0/1。
// 返回条数（≥0）；-1 形状非法（非对象 / 无 alarms 数组 / 条目缺键 / 溢出 10 条 / 尾部多余
// 字符）、-2 条目字段越界。整体拒绝，不产生半副本。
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
                    // \uXXXX：仅取低 8 位（标签仅展示用），高位丢弃。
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
                // 其余转义（\" \\ \/ \b \f）取字面字符本身。
            }
            if (w + 1 < dstcap) {
                dst[w++] = c;
            }
            ++p;
        }
        dst[w] = '\0';
        ++p; // 收尾引号
        return true;
    };

    if (!expect('{')) {
        return -1;
    }
    skip_ws();
    if (*p == '}') { // 空对象：空副本
        ++p;
        skip_ws();
        return (*p == '\0') ? 0 : -1;
    }
    if (!expect('"') || strncmp(p, "alarms", 6) != 0) {
        return -1;
    }
    p += 6;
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
                return -1; // 超 10 条：整体拒绝（DM-7 上限）
            }
            Entry* e = &out[count];
            *e = Entry{}; // 缺省启用
            if (!expect('{')) {
                return -1;
            }
            skip_ws();
            if (*p == '}') {
                ++p;
            } else {
                bool have_slot = false, have_h = false, have_m = false, have_r = false,
                     have_e = false;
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
                            return -1;
                        }
                        ++p;
                        ++klen;
                    }
                    ++p; // 键名收尾引号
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
                    } else if (klen == 4 && strncmp(key, "hour", 4) == 0) {
                        if (!parse_int(&iv)) {
                            return -1;
                        }
                        e->hour = iv;
                        have_h = true;
                    } else if (klen == 6 && strncmp(key, "minute", 6) == 0) {
                        if (!parse_int(&iv)) {
                            return -1;
                        }
                        e->minute = iv;
                        have_m = true;
                    } else if (klen == 6 && strncmp(key, "repeat", 6) == 0) {
                        if (!parse_int(&iv)) {
                            return -1;
                        }
                        e->repeat = iv;
                        have_r = true;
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
                        have_e = true;
                    } else if (klen == 5 && strncmp(key, "label", 5) == 0) {
                        if (!parse_string(e->label, kLabelMax)) {
                            return -1;
                        }
                    } else {
                        // 未知键：消费其值（字符串 / 数字 / 布尔 / 嵌套一律吞掉）。
                        skip_ws();
                        if (*p == '"') {
                            char sink[kLabelMax];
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
                if (!have_slot || !have_h || !have_m || !have_r || !have_e) {
                    return -1; // 条目缺键：整体拒绝（DM-7 五字段全必填）
                }
            }
            if (Validate(e->hour, e->minute, e->repeat, e->enabled) != 0) {
                return -2; // 条目字段越界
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
        return -1; // 尾部多余字符：整体拒绝
    }
    return count;
}

// ── 墙钟校正（AC-36 / CHK-20：server_now_epoch_ms 校正设备本地墙钟）─────────

// server_now_epoch_ms → settimeofday 所需 (秒, 微秒)；ms<=0 视为非法（false，不校正）。
inline bool WallSplitMs(int64_t server_now_epoch_ms, int64_t* out_sec, int64_t* out_usec) {
    if (server_now_epoch_ms <= 0 || out_sec == nullptr || out_usec == nullptr) {
        return false;
    }
    *out_sec = server_now_epoch_ms / 1000;
    *out_usec = (server_now_epoch_ms % 1000) * 1000;
    return true;
}

// ── repeat 掩码本地推算下一次触发（AC-36）────────────────────────────────────

constexpr int64_t kMsPerDay = static_cast<int64_t>(86400) * 1000;

// 周位掩码位定义（DM-6）：bit0=周一 … bit5=周六 bit6=周日（工作日=31 / 周六日=96 / 每天=127）。
// tm_wday（0=周日…6=周六）→ 掩码位。
inline int WeekdayBit(int tm_wday) {
    static const int kBit[7] = {1 << 6, 1 << 0, 1 << 1, 1 << 2, 1 << 3, 1 << 4, 1 << 5};
    if (tm_wday < 0 || tm_wday > 6) {
        return 0;
    }
    return kBit[tm_wday];
}

// HH:MM 在当天的毫秒时刻。
inline int64_t TimeOfDayMs(int hour, int minute) {
    return (static_cast<int64_t>(hour) * 60 + minute) * 60 * 1000;
}

// repeat 掩码本地推算下一次触发时刻（墙钟 epoch ms 口径）：
//   repeat == 0（单次）：HH:MM 的下一次出现（今天未到 → 今天；已过 → 明天）；
//   repeat != 0：从今天起 7 天内第一个「位匹配且时刻晚于现在」的当天时刻。
// 参数 tm_wday / now_epoch_ms / now_daystart_ms 描述当前墙钟（调用方由 localtime_r/time 派生，
// 内核不依赖任何平台时间 API——设备侧与 host 测试各用自己的时间源喂同一份判据）。
// 无可触发时刻 / 异常输入返回 -1。
inline int64_t NextTriggerMs(int repeat, int hour, int minute, int tm_wday, int64_t now_epoch_ms,
                             int64_t now_daystart_ms) {
    if (hour < 0 || hour > kHourMax || minute < 0 || minute > kMinuteMax) {
        return -1;
    }
    if (tm_wday < 0 || tm_wday > 6 || now_epoch_ms < 0 || now_daystart_ms < 0) {
        return -1;
    }
    if (repeat < 0 || repeat > kRepeatMax) {
        return -1;
    }
    const int64_t tod = TimeOfDayMs(hour, minute);
    const int64_t now_tod = now_epoch_ms - now_daystart_ms;
    if (repeat == 0) {
        // 单次：今天 HH:MM 仍晚于当前时刻 → 今天；否则明天。
        if (tod > now_tod) {
            return now_daystart_ms + tod;
        }
        return now_daystart_ms + kMsPerDay + tod;
    }
    for (int d = 0; d < 7; ++d) {
        int wday = tm_wday + d;
        if (wday >= 7) {
            wday -= 7;
        }
        if ((repeat & WeekdayBit(wday)) == 0) {
            continue;
        }
        const int64_t trigger = now_daystart_ms + static_cast<int64_t>(d) * kMsPerDay + tod;
        if (trigger > now_epoch_ms) {
            return trigger;
        }
    }
    return -1; // 掩码非零必有匹配（7 天全覆盖），仅防御异常输入
}

}  // namespace alarm
}  // namespace app

#endif // APP_ALARM_ALARM_CORE_H_
