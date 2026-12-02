// pomodoro_core.h — 番茄钟执行能力的**判据内核**（moecat-remind 第 5 轮 / F-7 / AC-44~46 / DM-7.2）。
//
// 与 alarm_core.h / reminder_core.h 同例的零依赖判据头：AC-44（config 校验与落盘形状 /
// start/stop 运行控制）、AC-45（专注/休息阶段本地推算：阶段切换、轮次推进、第 rounds 轮
// 休息结束即停）、AC-46（阶段变化/结束事件产出——上行帧与设备提醒的事件源）的判定全是
// 纯数据与纯逻辑，时间一律由调用方注入 now_ms（设备侧 esp_timer 取墙钟、host 测试喂
// 合成时钟——共用同一份判据）。
//
// 零平台依赖（只用 stddef/stdint/string/cstdio）；host 可直接编译（unittest 纪律）。

#ifndef APP_ALARM_POMODORO_CORE_H_
#define APP_ALARM_POMODORO_CORE_H_

#include <cstdio>
#include <cstdint>
#include <cstring>

namespace app {
namespace pomodoro {

// ── 常量口径（DM-7.2 / API-6 / C-10，字段约束原文）────────────────────────────

// 档位约束（API-6：focusMinutes 仅 15/25/45，restMinutes 仅 5/10）。
constexpr int kFocusChoices[] = {15, 25, 45};
constexpr int kRestChoices[] = {5, 10};

// 轮次：缺省 4 轮（DM-6 rounds 固定 4，服务端恒下发；本地容许 1–10 防御）。
constexpr int kRoundsDefault = 4;
constexpr int kRoundsMin = 1;
constexpr int kRoundsMax = 10;

// 运行阶段（DEC-12d：独立全屏 app 状态屏显倒计时/阶段/轮次）。
enum Phase {
    kIdle = 0,   // 未运行（start 前后）；stop 终止后也回到 kIdle
    kFocus = 1,  // 专注阶段
    kRest = 2,   // 休息阶段
    kDone = 3,   // 第 rounds 轮休息归零后的终态（本轮完成，计时停止）
};

// 配置本体（DM-7.2 littlefs `/pomodoro/config.json` 单条；C-10 config 入参同名字段）。
struct Config {
    int focus_minutes = 25;  // ∈ {15,25,45}
    int rest_minutes = 5;    // ∈ {5,10}
    int rounds = kRoundsDefault;
};

// 运行态（阶段状态机；并发由 PomodoroApp 的 ops_mutex_ 保护）。
struct RunState {
    Phase phase = kIdle;
    int round = 0;              // 1-based 当前轮次（kIdle/kDone 时保留最后值，AC-18 口径）
    int64_t phase_end_ms = 0;   // 当前阶段结束的墙钟毫秒
    Config config;              // 本次运行所用配置（start 时从本地副本快照）
};

inline bool InChoices(const int* choices, int count, int v) {
    for (int i = 0; i < count; ++i) {
        if (choices[i] == v) {
            return true;
        }
    }
    return false;
}

// config 校验（AC-44）：任一越界返回 false（回错误、不改配置副本）。
inline bool Validate(const Config& c) {
    if (!InChoices(kFocusChoices, 3, c.focus_minutes)) {
        return false;
    }
    if (!InChoices(kRestChoices, 2, c.rest_minutes)) {
        return false;
    }
    if (c.rounds < kRoundsMin || c.rounds > kRoundsMax) {
        return false;
    }
    return true;
}

// ── 运行控制（AC-44 / DEC-12c：start/stop 仅由服务端经下发链触发）────────────

// start：从 kIdle/kDone 进入专注第 1 轮；已在运行态收下保持（幂等）。返回 1 启动、0 幂等。
inline int Start(RunState* s, const Config& c, int64_t now_ms) {
    if (s->phase == kFocus || s->phase == kRest) {
        return 0;  // 幂等：运行中重复 start 不重启（配置以 config 工具单独下发）
    }
    if (!Validate(c)) {
        return -1;
    }
    s->config = c;
    s->phase = kFocus;
    s->round = 1;
    s->phase_end_ms = now_ms + static_cast<int64_t>(c.focus_minutes) * 60 * 1000;
    return 1;
}

// stop：终止运行态（DEC-12c）；任何态均可停（幂等）。停后回 kIdle（轮次清零）。
inline void Stop(RunState* s) {
    s->phase = kIdle;
    s->round = 0;
    s->phase_end_ms = 0;
}

// Tick 产出（AC-45/AC-46 事件源）：phase_changed = 本 tick 发生阶段切换（专注↔休息）；
// finished = 第 rounds 轮休息归零（本轮完成）；phase_ended = 阶段结束设备提醒事件
//（专注→休息、休息→下一轮专注、第 rounds 轮结束——三处均提醒，铃声/表情）。
struct TickResult {
    bool phase_changed = false;
    bool phase_ended = false;
    bool finished = false;
    Phase from = kIdle;
    Phase to = kIdle;
};

// 周期推进（运行期 1s 调用；非运行态恒返回 false 无副作用）。阶段切换本地推算：
// 专注归零 → 休息（同轮）；休息归零 → 轮次 < rounds 切下一轮专注（轮次 +1），
// 第 rounds 轮休息归零 → kDone（计时停止，AC-18 口径）。
inline bool Tick(RunState* s, int64_t now_ms, TickResult* out) {
    if (out != nullptr) {
        *out = TickResult{};
    }
    if (s->phase != kFocus && s->phase != kRest) {
        return false;
    }
    if (now_ms < s->phase_end_ms) {
        return false;
    }
    const Phase from = s->phase;
    if (s->phase == kFocus) {
        // 专注归零 → 休息（同轮）。
        s->phase = kRest;
        s->phase_end_ms += static_cast<int64_t>(s->config.rest_minutes) * 60 * 1000;
    } else {  // kRest 归零
        if (s->round < s->config.rounds) {
            s->round += 1;  // 休息结束切下一轮专注、轮次 +1（AC-18）
            s->phase = kFocus;
            s->phase_end_ms += static_cast<int64_t>(s->config.focus_minutes) * 60 * 1000;
        } else {
            s->phase = kDone;  // 第 rounds 轮休息归零：计时停止、轮次保持（AC-18）
            s->phase_end_ms = 0;
            if (out != nullptr) {
                out->finished = true;
            }
        }
    }
    if (out != nullptr) {
        out->phase_changed = true;
        out->phase_ended = true;  // 每次阶段切换/结束都是一次设备提醒事件（DEC-12d）
        out->from = from;
        out->to = s->phase;
    }
    return true;
}

// 剩余秒数（屏显倒计时 MM:SS；向上取整——剩余 1500ms 显示 00:02，非运行态返回 0）。
inline int RemainingSec(const RunState& s, int64_t now_ms) {
    if (s.phase != kFocus && s.phase != kRest) {
        return 0;
    }
    const int64_t left = s.phase_end_ms - now_ms;
    if (left <= 0) {
        return 0;
    }
    return static_cast<int>((left + 999) / 1000);
}

// ── 本体 JSON 编解码（littlefs `/pomodoro/config.json` 单条，DM-7.2）──────────

// 编码单条配置：{"focus_minutes":...,"rest_minutes":...,"rounds":...}。
// 返回写出字节数（不含结束符）；缓冲不足返回 -1。
inline int EncodeJson(const Config& c, char* out, size_t cap) {
    if (out == nullptr || cap == 0) {
        return -1;
    }
    if (snprintf(out, cap, "{\"focus_minutes\":%d,\"rest_minutes\":%d,\"rounds\":%d}",
                 c.focus_minutes, c.rest_minutes, c.rounds) >= static_cast<int>(cap)) {
        return -1;
    }
    return static_cast<int>(strlen(out));
}

// 解码单条配置。容错与条目解码同口径：忽略未知键与空白。
// 返回 0 成功；-1 形状非法 / 缺键；-2 字段越界（校验失败）。
inline int DecodeJson(const char* json, Config* out) {
    if (json == nullptr || out == nullptr) {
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

    if (!expect('{')) {
        return -1;
    }
    Config c{};
    bool have_f = false, have_r = false, have_n = false;
    skip_ws();
    if (*p == '}') {  // 空对象：缺键
        return -1;
    }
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
        ++p;
        if (!expect(':')) {
            return -1;
        }
        int iv = 0;
        if (klen == 13 && strncmp(key, "focus_minutes", 13) == 0) {
            if (!parse_int(&iv)) {
                return -1;
            }
            c.focus_minutes = iv;
            have_f = true;
        } else if (klen == 12 && strncmp(key, "rest_minutes", 12) == 0) {
            if (!parse_int(&iv)) {
                return -1;
            }
            c.rest_minutes = iv;
            have_r = true;
        } else if (klen == 6 && strncmp(key, "rounds", 6) == 0) {
            if (!parse_int(&iv)) {
                return -1;
            }
            c.rounds = iv;
            have_n = true;
        } else {
            // 未知键：吞掉其值（数字 / 字符串 / 布尔 / 嵌套）。
            skip_ws();
            if (*p == '"') {
                while (*p != '"') {
                    if (*p == '\\') {
                        ++p;
                    }
                    if (*p == '\0') {
                        return -1;
                    }
                    ++p;
                }
                ++p;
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
                while (*p != ',' && *p != '}' && *p != '\0') {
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
    skip_ws();
    if (*p != '\0') {
        return -1;  // 尾部多余字符：整体拒绝
    }
    if (!have_f || !have_r || !have_n) {
        return -1;  // 缺键（DM-7.2 三字段全必填）
    }
    if (!Validate(c)) {
        return -2;  // 字段越界（档位/轮次不在取值集）
    }
    *out = c;
    return 0;
}

}  // namespace pomodoro
}  // namespace app

#endif  // APP_ALARM_POMODORO_CORE_H_
