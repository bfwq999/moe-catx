// alarm_loop.h — 闹钟在线循环叫床判据内核（moecat-remind 第 7 轮 / AC-47 · DEC-15）。
//
// 零依赖 header-only（沿 alarm_core.h / alarm_ring.h 先例）：设备侧接线（alarm_app.cc）与
// host 单测（test/alarm/test_alarm_loop.cc）共用同一份判据代码。
//
// 判停口径（design §3.5 / 用户裁定 2026-11-30）：
//   · 首叫成功即起循环；此后每 15 秒重发一次同一叫床提示词；
//   · 自首叫起上限 5 分钟（≈20 次重发），到期静默收尾、不进响铃态；
//   · 用户回应（唤醒词 / 触摸）即停；新到点停旧起新（同一时刻单活跃循环）；
//   · 重发失败由接线层回退离线响铃路径（本内核不涉网络）。

#ifndef APP_ALARM_ALARM_LOOP_H_
#define APP_ALARM_ALARM_LOOP_H_

#include <stdint.h>
#include <stdbool.h>

namespace app {
namespace alarm {

// ── 循环参数（用户裁定：间隔 30s 修正为 15s；上限与离线 episode 对齐 5 分钟）──

constexpr int64_t kLoopResendMs = 15000;    // 重发间隔 15 秒
constexpr int64_t kLoopEpisodeMs = 300000;  // 自首叫起上限 5 分钟

// 周期步进动作：kResend = 应重发；kStop = 静默等待或判停收尾（不重发）。
enum class LoopAction { kResend, kStop };

// 循环会话判据状态（纯数据；接线层持锁保护，本内核无并发假设）。
struct LoopSession {
    bool active = false;
    int64_t start_ms = 0;      // 首叫时刻（墙钟 ms；上限计时基准）
    int64_t last_send_ms = 0;  // 最近一次发送时刻（15s 节奏基准）
    int sends = 0;             // 累计发送次数（首叫计 1，观察用）
};

// 起循环（首叫已成功发出；now_ms = 首叫时刻）。
inline void LoopStart(LoopSession* s, int64_t now_ms) {
    s->active = true;
    s->start_ms = now_ms;
    s->last_send_ms = now_ms;
    s->sends = 1;
}

// 重发成功后刷新节奏基准与计数。
inline void LoopMarkSent(LoopSession* s, int64_t now_ms) {
    s->last_send_ms = now_ms;
    ++s->sends;
}

// 判停（用户回应 / 接线层按 kStop 收尾调用）。
inline void LoopStop(LoopSession* s) { s->active = false; }

// 周期步进判定（esp_timer 每拍调用；now_ms 为当前墙钟 ms）：
//   非活跃 → kStop；越 5 分钟上限 → kStop（调用方收尾）；距上次发送 ≥ 15s → kResend；
//   其余（拍点早于 15s 节奏，防御）→ kStop（静默等待，不判停）。
inline LoopAction LoopOnTick(const LoopSession& s, int64_t now_ms) {
    if (!s.active) {
        return LoopAction::kStop;
    }
    if (now_ms - s.start_ms >= kLoopEpisodeMs) {
        return LoopAction::kStop;
    }
    if (now_ms - s.last_send_ms >= kLoopResendMs) {
        return LoopAction::kResend;
    }
    return LoopAction::kStop;
}

// 用户回应判停（唤醒词 / 触摸语义事件）：有活跃循环 → 停并返回 true（调用方据此记日志）；
// 无活跃循环 → false（不影响既有响铃路径）。
inline bool LoopOnUserRespond(LoopSession* s) {
    if (!s.active) {
        return false;
    }
    s->active = false;
    return true;
}

inline bool LoopActive(const LoopSession& s) { return s.active; }

}  // namespace alarm
}  // namespace app

#endif  // APP_ALARM_ALARM_LOOP_H_
