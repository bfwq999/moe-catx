// dh_voice_gate.h — 下行播报 talk 边沿门控（纯逻辑、零 ESP 依赖、host 可编译）。
//
// 20261112_dh-lipsync-active 根因修复：真实 TTS 由服务端实时节流下发（60ms/块），设备消费后
// 播放队列几乎每块后都短暂排空。旧实现「队列一空立即 talk:stop」使 voice 行为每块被停用/
// 重激活，而 rig_rule_update 对 inactive 行为跳过 RMS→开合度映射 → 嘴完全不动。
// 本模块把「有声块 / 静音块 / 队列空 / 会话强制收尾」统一收敛为一个带去抖的状态机，
// 输出 start/stop 边沿事件，供音频任务转交下行 talk 监听。

#ifndef DH_VOICE_GATE_H_
#define DH_VOICE_GATE_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool voiced;          // 当前 talk 状态（true=voice 行为已激活）
    int silence_blocks;   // 连续静音块计数
    int empty_ms;         // 连续「播放队列空」累计毫秒（任意块到达即清零）
} DhVoiceGate;

typedef enum {
    DH_VOICE_GATE_NONE = 0,
    DH_VOICE_GATE_START = 1,   // 仅静音→有声上升沿
    DH_VOICE_GATE_STOP = -1    // 去抖后判定播报结束 / 会话强制收尾
} DhVoiceGateEvent;

void dh_voice_gate_init(DhVoiceGate* g);

// 每播放块：peak ≥ peak_threshold 视为有声；连续静音块满 stop_blocks 才发 STOP。
DhVoiceGateEvent dh_voice_gate_feed_block(DhVoiceGate* g, int peak,
                                          int peak_threshold, int stop_blocks);

// 播放队列空：elapsed_ms 为本次空轮询经过的毫秒；累计 ≥ stop_ms（≈ stop_blocks 块时长）
// 才发一次 STOP。网络抖动下的瞬空不打断口型。
DhVoiceGateEvent dh_voice_gate_feed_empty(DhVoiceGate* g, int elapsed_ms, int stop_ms);

// 会话结束 / 停止态强制收尾（防 talk 悬挂）；未处于 voiced 时返回 NONE。
DhVoiceGateEvent dh_voice_gate_force_stop(DhVoiceGate* g);

#ifdef __cplusplus
}
#endif

#endif  // DH_VOICE_GATE_H_
