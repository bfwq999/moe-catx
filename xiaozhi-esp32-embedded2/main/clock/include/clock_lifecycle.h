// 钟表生命周期与主题获取流程的**判据内核**（clock-theme T-14 / T-15 / T-20 / T-24）。
//
// 为什么单独成文件：`clock_app.cc` / `clock_updater.cc` 依赖 IDF（任务、HTTP、文件、
// JPEG），无法在 host 侧直接编译断言；而 AC-14 / AC-15 / AC-16 / AC-17 / AC-18 的判定
// 全是**状态与布尔逻辑**。把判据收敛到这个零依赖头文件，由设备侧实现与 host 侧测试
// 共同调用同一份代码——测试断言的就是真正生效的那份判据，不是另写的实现。
//
// 零平台依赖（只用 stddef/stdint/string.h），host 可直接编译（unittest.md U-11 / U-17）。

#ifndef APP_CLOCK_CLOCK_LIFECYCLE_H_
#define APP_CLOCK_CLOCK_LIFECYCLE_H_

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace app {
namespace clock {

// ── 装载决策（AC-4 / AC-15 / AC-18）────────────────────────────────────────
enum class LoadAction {
    kSkipValid,     // 已装载可用：直接复用，不重复解码
    kSkipTried,     // 已尝试过且失败：不再反复尝试（告警不刷屏）
    kTryExternal,   // 尚未尝试：先试外部容器 /assets/clock/clock.bin
    kUseDefault,    // 外部不可用：改用内置默认主题呈现完整钟面
};

inline LoadAction DecideLoad(bool valid, bool tried) {
    if (valid) {
        return LoadAction::kSkipValid;
    }
    if (tried) {
        return LoadAction::kSkipTried;
    }
    return LoadAction::kTryExternal;
}

// 外部装载失败后是否回落内置默认主题（DEC-14：不再降级为纯文本钟面）
inline bool ShouldFallBackToDefault(bool valid) {
    return !valid;
}

// ── 暂停 / 停止后的交还决策（AC-14）────────────────────────────────────────
// 只有渲染任务确已退出才交还；宁可本轮不交还，也不得带着仍在写的画布释放。
inline bool ShouldReleaseAfterPause(bool task_exited) {
    return task_exited;
}

// 交还后再次进入的重建计划（AC-15）：不得因只尝试过一次而永久停在降级形态，
// 也不得复用已被释放的空底图。
struct EnterPlan {
    bool reload = false;    // 重新装载容器
    bool redecode = false;  // 重新解码固定底图
};

inline EnterPlan PlanEnterAfterRelease(bool valid, int day_decoded) {
    EnterPlan plan;
    plan.reload = !valid;
    plan.redecode = (day_decoded < 0);   // 「当日已解码」标志已随交还复位 ⇒ 必须重解码
    return plan;
}

// ── 获取流程的判进去（AC-13 / AC-16）───────────────────────────────────────
// 两条获取路径（被动下发、主动日更）共用同一把锁：同一时刻只允许一个流程在跑。
inline bool ShouldAcceptFetch(bool busy, bool url_empty) {
    return !busy && !url_empty;
}

// ── 日更触发判据（AC-16 / AC-17 / 契约「日更依赖已校时」）───────────────────
inline bool ShouldFetchDaily(bool synced, bool online, bool busy, int last_fetch_day,
                             int today_day) {
    if (!synced) {
        return false;   // 未校时不得按定时发起（避免错误日期取错主题）
    }
    if (!online) {
        return false;   // 离线不在本判据内触发（由失败分支记录一次）
    }
    if (busy) {
        return false;   // 已有获取流程在跑：本次跳过，不叠加
    }
    if (last_fetch_day == today_day) {
        return false;   // 同一天重复拉取须幂等
    }
    return true;
}

// ── 今日主题入口地址的推导（纯字符串处理，零依赖）──────────────────────────
// 设备侧只拿到项目级 OTA 基址（形如 `http://host:8003/xiaozhi/ota/`），日更入口
// `/xiaozhi/clock/today` 与之同源同前缀，故按「保留 origin（或 /xiaozhi 之前的
// 部分）+ 补 /xiaozhi/clock/today」推导，避免再引入一份服务端地址配置。
// 返回 false 表示基址形态不可推导（调用方按「未配置」处理，日更不触发）。
inline bool DeriveTodayEndpoint(const char* base, char* out, size_t cap) {
    if (base == nullptr || out == nullptr || cap == 0) {
        return false;
    }
    const char* kTail = "/xiaozhi/clock/today";
    const size_t tail_len = strlen(kTail);

    const char* scheme = strstr(base, "://");
    if (scheme == nullptr) {
        return false;
    }
    // ① 优先：取最后一个 /xiaozhi 段之前的全部（同前缀部署）
    const char* last = nullptr;
    for (const char* p = base; (p = strstr(p, "/xiaozhi")) != nullptr;) {
        last = p;
        ++p;
    }
    size_t prefix_len;
    if (last != nullptr) {
        prefix_len = static_cast<size_t>(last - base);
    } else {
        // ② 退化：只取 origin（scheme://host[:port]）
        const char* host = scheme + 3;
        const char* slash = strchr(host, '/');
        prefix_len = (slash != nullptr) ? static_cast<size_t>(slash - base)
                                        : strlen(base);
    }
    if (prefix_len + tail_len + 1 > cap) {
        return false;
    }
    memcpy(out, base, prefix_len);
    memcpy(out + prefix_len, kTail, tail_len + 1);   // 含结束符
    return true;
}

// ── 今日主题响应的地址提取（纯字符串扫描，零依赖）──────────────────────────
// 服务端 /xiaozhi/clock/today 成功时返回 {"url": "...", "clock_id": "..."}；
// 未绑定包 / 包内无可用主题时返回错误码而无 url 字段 —— 此时返回 false，
// 设备侧按 AC-17 保持当前主题不变、仅记录一次失败。
inline bool ParseTodayUrl(const char* json, char* out, size_t cap) {
    if (json == nullptr || out == nullptr || cap == 0) {
        return false;
    }
    const char* p = json;
    while (*p != '\0') {
        if (*p != '"') {
            ++p;
            continue;
        }
        const char* ks = p + 1;
        if (strncmp(ks, "url", 3) != 0 || ks[3] != '"') {
            ++p;
            continue;
        }
        const char* q = ks + 4;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') {
            ++q;
        }
        if (*q != ':') {
            ++p;
            continue;
        }
        ++q;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') {
            ++q;
        }
        if (*q != '"') {
            return false;
        }
        ++q;
        size_t n = 0;
        while (*q != '\0' && *q != '"') {
            if (*q == '\\' && q[1] != '\0') {
                ++q;   // 还原转义（如 \/ → /）
            }
            if (n + 1 >= cap) {
                return false;   // 缓冲不足：宁可判失败，不截断地址
            }
            out[n++] = *q++;
        }
        out[n] = '\0';
        return n > 0;
    }
    return false;
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_LIFECYCLE_H_
