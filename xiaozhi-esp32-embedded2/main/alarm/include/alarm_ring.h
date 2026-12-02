// alarm_ring.h — 响铃状态机的**判据内核**（moecat-remind T20 / F-7 / AC-37 / AC-38 / AC-39）。
//
// 与 alarm_core.h 同例的零依赖判据头：到点抢占进入 kAlarmRinging（保存抢占前状态）、
// 触摸关闭恢复原状态、5 分钟未关重响一次（贪睡恰 1 次）再未关本轮结束、响铃不依赖网络
//（判据签名里**没有任何网络/在线参数**——离线路径与联网路径共用同一份状态机，CHK-22）、
// 以及 meow/bird 内置铃声的确定性合成（CHK-19）。设备侧 `ring_controller`（alarm_app.cc）
// 与 host 测试共用同一份判据。
//
// 与既有状态机的互斥抢占语义（P-5 / design §3.1）：响铃是运行一级态下的**二级业务态**
//（app::kAlarmRinging），受理范围 = 运行二级态（钟表 / 会话 / 睡眠 / 音乐 / 空闲）与熄屏
// 一级态；配网 / 绑定 / 启动 / OTA / 关机 / 低电量等非运行停留态**不受理**（跳过本轮触发）。
// 抢占前状态保存复用 app::DeviceCtx::main_saved（A14 预留口径）。

#ifndef APP_ALARM_ALARM_RING_H_
#define APP_ALARM_ALARM_RING_H_

#include <cmath>
#include <cstdint>
#include <cstring>

#include "alarm_core.h"  // app::alarm::Entry / 铃声枚举常量

namespace app {
namespace alarm {

// ── 受理判定（AC-37 + 状态机互斥）───────────────────────────────────────────

// 当前主状态的受理类别（设备侧由 framework::PrimaryStateOf 映射，内核不依赖框架类型）。
enum class PreemptKind {
    kNo = 0,         // 非运行停留态（配网 / 绑定 / 启动 / OTA / 关机 / 低电量 / 故障）：不受理
    kRunning,        // 运行二级业务态（钟表 / 会话 / 睡眠 / 音乐 / 空闲）：受理
    kScreenOff,      // 熄屏一级态：受理（到点须亮屏响铃），结束后恢复熄屏
};

// 到点受理判定：kNo → 0（跳过本轮触发）；其余 → 1（状态机迁 kAlarmRinging 并保存原状态）。
inline int ShouldPreempt(PreemptKind kind) {
    return kind == PreemptKind::kNo ? 0 : 1;
}

// ── 响铃会话状态机（AC-38：触摸关闭 / 贪睡恰 1 次）──────────────────────────

// 贪睡重响间隔：5 分钟（AC-38「未关闭则 5 分钟后重响一次」）。
constexpr int64_t kSnoozeMs = static_cast<int64_t>(5) * 60 * 1000;

// 响铃会话阶段。
enum class RingPhase {
    kIdle = 0,       // 空闲（无响铃轮次）
    kRinging,        // 响铃中（第 1 次）
    kSnoozeRinging,  // 贪睡后重响（恰 1 次，snooze_used==1）
};

struct RingSession {
    RingPhase phase = RingPhase::kIdle;
    int snooze_used = 0;        // 贪睡已用次数（0/1，恰 1 次）
    int64_t saved_state = -1;   // 抢占前主状态原始值（设备侧转回 framework::MainState）
    bool saved_valid = false;   // 抢占前状态是否已保存（恢复依据）
};

inline void SessionInit(RingSession* s) {
    if (s == nullptr) {
        return;
    }
    *s = RingSession{};
}

// 到点开始响铃轮次：受理则记 phase=RINGING、保存抢占前状态，返回 1（状态机须迁
// kAlarmRinging）；不受理返回 0（状态机不动）。saved_state 为当前主状态原始值。
inline int SessionBegin(RingSession* s, PreemptKind kind, int64_t saved_state) {
    if (s == nullptr) {
        return 0;
    }
    if (ShouldPreempt(kind) == 0) {
        return 0;
    }
    s->phase = RingPhase::kRinging;
    s->snooze_used = 0;
    s->saved_state = saved_state;
    s->saved_valid = true;
    return 1;
}

// episode 超时（响铃 5 分钟未关）处置，返回值：
//   1 = 重响一次（贪睡；调用方重启铃声播放与 5 分钟 episode 计时）；
//   0 = 本轮结束（调用方停呈现并迁移回抢占前状态）；
//  负值 = 状态异常（不在响铃阶段）。
inline int SessionEpisodeTimeout(RingSession* s) {
    if (s == nullptr || s->phase == RingPhase::kIdle) {
        return -1;
    }
    if (s->snooze_used == 0) {
        // 第一次 5 分钟未关：重响一次（贪睡恰 1 次，AC-38）。
        s->snooze_used = 1;
        s->phase = RingPhase::kSnoozeRinging;
        return 1;
    }
    // 贪睡后再 5 分钟未关：本轮结束（AC-38「再未关闭本轮结束」）。
    s->phase = RingPhase::kIdle;
    return 0;
}

// 触摸关闭（AC-38）：结束本轮；返回 1 = 状态机须迁回抢占前状态（kAlarmExit），
// 0 = 当前无响铃轮次（幂等空操作）。关闭后由调用方恢复呈现并按 repeat 决定重排程。
inline int SessionCloseByTouch(RingSession* s) {
    if (s == nullptr || s->phase == RingPhase::kIdle) {
        return 0;
    }
    s->phase = RingPhase::kIdle;
    return 1;
}

// 本轮结束后是否恢复抢占前状态（saved_valid 且 saved_state 合法）。
inline bool SessionShouldRestore(const RingSession& s) {
    return s.saved_valid && s.saved_state >= 0;
}

// ── 轮次结束后的重排程判定（AC-36 / design §3.1）───────────────────────────

// 响铃结束后对 **repeat 条目** 本地重算下一次触发（design §3.1 原口径）；
// repeat==0（单次）条目响过即止：本会话内不再排程（fired_once 排除集），也不重算。
inline bool ShouldRescheduleEntry(const Entry& e, bool fired_this_round) {
    if (e.enabled == 0) {
        return false; // 停用条目不排程（DM-7）
    }
    if (fired_this_round && e.repeat == 0) {
        return false; // 单次条目：响过即止（design：仅对 repeat 条目重算）
    }
    return true;
}

// ── 内置铃声合成（CHK-19：meow/bird 固件本地内置，离线可响）─────────────────

// 铃声 PCM 采样率（与 codec 输出通路一致，16 kHz 单声道）。
constexpr int kToneRate = 16000;

// 铃声枚举（DM-6 / DEC-13）：beep 嘀嘀嘀统一到点提示音（第 6 轮）/ meow 喵喵 / bird 鸟鸣
//（meow/bird 为 sound 字段扩展位保留，DEC-13 起不驱动设备到点提示音）。
constexpr int kToneBeep = 2;
constexpr int kToneMeow = 0;
constexpr int kToneBird = 1;

// 服务端 sound 枚举 → 内置铃声 kind；未知枚举返回 -1（回错误口径），nullptr/缺省 → meow。
inline int ToneKindBySound(const char* sound) {
    if (sound == nullptr || sound[0] == '\0') {
        return kToneMeow; // DM-6 缺省 meow
    }
    if (strcmp(sound, "bird") == 0) {
        return kToneBird;
    }
    if (strcmp(sound, "meow") == 0) {
        return kToneMeow;
    }
    return -1;
}

// 渲染一段铃声 PCM（16 kHz 单声道 int16），循环播放由设备侧任务反复投递。
// kind：kToneMeow / kToneBird；返回写入样本数，缓冲不足提前收尾（仍返回已写数）。
// 确定性：同一 kind 两次渲染逐样本一致（无随机相位），host 可断言往返一致。
// meow 单轮 = 0.35 上扬 + 0.45 下落 + 0.20 间隙 = 1.00s；bird 单轮 = 3×(0.12+0.04) = 0.48s。
inline size_t ToneSampleCount(int kind) {
    if (kind == kToneMeow) {
        return static_cast<size_t>(kToneRate);             // 1.00s
    }
    if (kind == kToneBird) {
        return static_cast<size_t>(kToneRate) * 48 / 100;  // 0.48s
    }
    if (kind == kToneBeep) {
        // 嘀嘀嘀（DEC-13）：2 轮 × 3 短音（880Hz×120ms，间隔 120ms）= 2×(3×120+3×120)ms = 1.44s。
        return static_cast<size_t>(kToneRate) * 144 / 100;
    }
    return 0;
}

inline size_t ToneRender(int kind, int16_t* out, size_t max_samples) {
    if (out == nullptr || max_samples == 0 ||
        (kind != kToneMeow && kind != kToneBird && kind != kToneBeep)) {
        return 0; // 未知 kind：返回 0（设备侧按错误处理）
    }
    constexpr double kPi = 3.14159265358979;
    size_t n = 0;
    auto put = [&](double env_amp, double freq, size_t samples) {
        for (size_t i = 0; i < samples && n < max_samples; ++i) {
            const double t = static_cast<double>(i) / kToneRate;
            // 正弦开窗包络：段首段尾归零，防爆音；峰值幅度 ≤ 40% 满幅（轻柔）。
            const double env = env_amp * std::sin(kPi * static_cast<double>(i) / samples);
            out[n++] = static_cast<int16_t>(
                env * 32767.0 * std::sin(6.28318530717958 * freq * t));
        }
    };
    auto put_silence = [&](size_t samples) {
        for (size_t i = 0; i < samples && n < max_samples; ++i) {
            out[n++] = 0;
        }
    };
    if (kind == kToneMeow) {
        // 喵喵起床：上扬「喵」(500→800 Hz, 350ms) + 下落「呜」(800→450 Hz, 450ms) + 间隙 200ms。
        const size_t seg1 = static_cast<size_t>(kToneRate) * 35 / 100;
        const size_t seg2 = static_cast<size_t>(kToneRate) * 45 / 100;
        const size_t gap = static_cast<size_t>(kToneRate) * 20 / 100;
        for (size_t i = 0; i < seg1 && n < max_samples; ++i) {
            const double t = static_cast<double>(i) / kToneRate;
            const double f = 500.0 + 300.0 * (static_cast<double>(i) / seg1);
            const double env = 0.40 * std::sin(kPi * static_cast<double>(i) / seg1);
            out[n++] = static_cast<int16_t>(env * 32767.0 *
                                            std::sin(6.28318530717958 * f * t));
        }
        for (size_t i = 0; i < seg2 && n < max_samples; ++i) {
            const double t = static_cast<double>(i) / kToneRate;
            const double f = 800.0 - 350.0 * (static_cast<double>(i) / seg2);
            const double env = 0.40 * std::sin(kPi * static_cast<double>(i) / seg2);
            out[n++] = static_cast<int16_t>(env * 32767.0 *
                                            std::sin(6.28318530717958 * f * t));
        }
        put_silence(gap);
        return n;
    }
    if (kind == kToneBird) {
        // 轻柔鸟鸣：三段短啁啾 1200/1600/1000 Hz（各 120ms，段间 40ms），幅度更轻。
        static const double kFreqs[3] = {1200.0, 1600.0, 1000.0};
        const size_t seg = static_cast<size_t>(kToneRate) * 12 / 100;
        const size_t gap = static_cast<size_t>(kToneRate) * 4 / 100;
        for (int s = 0; s < 3; ++s) {
            put(0.32, kFreqs[s], seg);
            put_silence(gap);
        }
        return n;
    }
    if (kind == kToneBeep) {
        // 嘀嘀嘀（DEC-13 统一到点提示音）：2 轮 × 3 短音 880Hz（每声 120ms 正弦开窗、
        // 峰值 40% 满幅，间隔 120ms），确定性与 meow/bird 同口径。
        const size_t seg = static_cast<size_t>(kToneRate) * 12 / 100;   // 120ms
        const size_t gap = static_cast<size_t>(kToneRate) * 12 / 100;   // 120ms
        for (int round = 0; round < 2; ++round) {
            for (int s = 0; s < 3; ++s) {
                put(0.40, 880.0, seg);
                put_silence(gap);
            }
        }
        return n;
    }
    return 0; // 不可达（入口已判 kind）
}

}  // namespace alarm
}  // namespace app

#endif // APP_ALARM_ALARM_RING_H_
