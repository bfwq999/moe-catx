// dh_mouth_driver.c — 下行嘴形驱动纯逻辑实现（host 可编译，零 ESP 依赖）。
//
// 仅依赖引擎 rig_rule 的 set/clear 命令与 feed_audio 接口；内存与 rig 引擎同钩子（rig_alloc/rig_free，
// host 下即 libc）。逻辑与原 DigitalHuman::OnSpeechActivity / OnDownlinkAudio 完全等价，
// 仅把 per-instance 环形缓冲改成模块内持有，便于单测直接驱动。

#include "dh_mouth_driver.h"

#include <string.h>
#include <math.h>   // dh_speak_synth_rms 的正弦包络

#include "rig/rig_types.h"  // rig_alloc / rig_free

// 延迟线环形缓冲容量：覆盖约 kMouthDelayCap 块历史，足够回退 latency_ms。
#define DH_MOUTH_DELAY_CAP 32

// 自适应能量归一化（AC-101，20261111_dh-lipsync-agc）：真实下行 TTS RMS 普遍 0.02~0.15，
// 固定绝对区间会把低响度语句掐成闭嘴（用户报「偶尔开口」）。慢速峰值跟踪：env_max 按块时长
// 指数衰减（半衰期 700ms，落设计 0.5~1s 区间）、被当前块 RMS 即时抬升；归一化 norm 除以
// max(env_max, ε)，ε 防零。norm ≤ 1（env_max 含当前块），ε 兜底分支可能 >1，钳回满幅。
#define DH_MOUTH_ENV_HALF_LIFE_MS 700.0
#define DH_MOUTH_ENV_EPS 1e-4

struct MouthDriver {
    RigRule* rule;                 // 绑定的 rig 运行时（voice 行为寻址点）
    uint32_t latency_ms;           // 输出延迟补偿
    float rms_buf[DH_MOUTH_DELAY_CAP];
    uint32_t dt_buf[DH_MOUTH_DELAY_CAP];
    int widx;                      // 写指针（最新帧写入处 +1 取模）
    int count;                     // 已写入帧数（上限 DH_MOUTH_DELAY_CAP）
    bool speaking;                 // 最近一次 set_speaking 的状态（仅记录，便于调试）
    double env_max;                // 慢速峰值跟踪的能量尺度（AC-101 自适应归一化）
    double last_delayed_rms;       // 上次 feed 经延迟线回退选中的归一化 RMS（供测试观测）
};

MouthDriver* mouth_driver_new(RigRule* rule, uint32_t latency_ms) {
    if (rule == NULL) return NULL;
    MouthDriver* d = (MouthDriver*)rig_alloc(sizeof(MouthDriver));
    if (d == NULL) return NULL;
    memset(d, 0, sizeof(*d));
    d->rule = rule;
    d->latency_ms = latency_ms;
    d->widx = 0;
    d->count = 0;
    d->speaking = false;
    d->last_delayed_rms = 0.0;
    return d;
}

void mouth_driver_free(MouthDriver* d) {
    if (d == NULL) return;
    rig_free(d);
}

void mouth_driver_set_speaking(MouthDriver* d, bool speaking) {
    if (d == NULL || d->rule == NULL) return;
    // 与 DigitalHuman::OnSpeechActivity 等价：仅下行走这里，驱动 voice 行为。
    // voice 为 audio 型，重复发 talk:start 仅置 active、不重置已平滑的 audio_rms，故幂等无害。
    rig_rule_command(d->rule, speaking ? "talk:start" : "talk:stop");
    d->speaking = speaking;
}

void mouth_driver_feed_audio(MouthDriver* d, double rms, double dt_ms) {
    if (d == NULL || d->rule == NULL) return;
    // 自适应能量归一化（先归一化再进延迟线）：env_max 在入块时刻因果更新，回退帧携带其到达
    // 时刻的归一化值——无论 TTS 响度高低，voice 行为拿到的是 [0,1] 相对能量。
    const double decay = pow(0.5, dt_ms / DH_MOUTH_ENV_HALF_LIFE_MS);
    d->env_max = fmax(decay * d->env_max, rms);
    double norm = rms / fmax(d->env_max, DH_MOUTH_ENV_EPS);
    if (!isfinite(norm) || norm < 0.0) norm = 0.0;
    else if (norm > 1.0) norm = 1.0;

    // 输出延迟补偿：把（归一化）能量推迟 latency_ms 再喂引擎，使嘴在声音被听到时才开（消除恒定提前量）。
    d->rms_buf[d->widx] = (float)norm;
    d->dt_buf[d->widx] = (uint32_t)dt_ms;
    d->widx = (d->widx + 1) % DH_MOUTH_DELAY_CAP;
    if (d->count < DH_MOUTH_DELAY_CAP) ++d->count;

    // 从最新帧往回回退，取「年龄 ≥ latency_ms」的那一帧：先回退一帧、再累加**被跳过帧**的时长
    //（被跳过帧持续时间之和即候选帧离最新帧的年龄）。（20261112_dh-lipsync-sync 缺陷 1 修正）
    // 旧实现把最新帧自己的时长先累加再判定，块长 ≥ latency_ms（生产 60ms 块 / latency 60ms）
    // 时首轮即命中 → 永远选中最新帧、补偿恒为 0（嘴超前整整一个输出通路延迟）；且旧回退步数
    // 以 count 为界，超长 latency 会绕回最新帧。现改为以 count-1 为界，最多回退到最旧一帧。
    int idx = (d->widx - 1 + DH_MOUTH_DELAY_CAP) % DH_MOUTH_DELAY_CAP;  // 最新帧（年龄 0）
    uint32_t acc = 0;
    int steps = 0;
    while (steps < d->count - 1 && acc < d->latency_ms) {
        acc += d->dt_buf[idx];
        idx = (idx - 1 + DH_MOUTH_DELAY_CAP) % DH_MOUTH_DELAY_CAP;
        ++steps;
    }
    d->last_delayed_rms = (double)d->rms_buf[idx];
    // 转发给 rig 的 voice 行为：用回退选中帧的归一化 RMS 与 dt（时序语义与历史实现一致）。
    rig_rule_feed_audio(d->rule, d->last_delayed_rms, (double)d->dt_buf[idx]);
}

double mouth_driver_peek_delayed_rms(const MouthDriver* d) {
    return (d == NULL) ? 0.0 : d->last_delayed_rms;
}

// human speak 自播放说话口型（非音量同步）：把经过的毫秒数映射成一段正弦 RMS 包络，
// 供 DigitalHuman::TickSpeakAnimation 注入 rig 的 voice 行为，使嘴随合成节奏开合。
// 周期 DH_SPEAK_PERIOD_MS、RMS 在 [DH_SPEAK_RMS_MIN, DH_SPEAK_RMS_MAX] 间起伏（落在
// 归一化 [0,1] 区间内，使 MouthShape 随之开合；合成路径不经 MouthDriver 归一化）。纯函数、零状态。
#define DH_SPEAK_PERIOD_MS 350.0
#define DH_SPEAK_RMS_MIN 0.04
#define DH_SPEAK_RMS_MAX 0.40
double dh_speak_synth_rms(double t_ms) {
    const double s = 0.5 + 0.5 * sin(2.0 * 3.141592653589793 * t_ms / DH_SPEAK_PERIOD_MS);
    return DH_SPEAK_RMS_MIN + (DH_SPEAK_RMS_MAX - DH_SPEAK_RMS_MIN) * s;
}
