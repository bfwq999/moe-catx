// dh_voice_gate.c — 下行播报 talk 边沿门控实现（纯逻辑，零 ESP 依赖）。

#include "dh_voice_gate.h"

#include <stddef.h>  // NULL

void dh_voice_gate_init(DhVoiceGate* g) {
    if (g == NULL) return;
    g->voiced = false;
    g->silence_blocks = 0;
    g->empty_ms = 0;
}

DhVoiceGateEvent dh_voice_gate_feed_block(DhVoiceGate* g, int peak,
                                          int peak_threshold, int stop_blocks) {
    if (g == NULL) return DH_VOICE_GATE_NONE;
    // 有块到达即打断「连续队列空」累计：实时节流下发下的常态瞬空不应累积成停嘴。
    g->empty_ms = 0;
    if (peak >= peak_threshold) {
        g->silence_blocks = 0;
        if (!g->voiced) {
            g->voiced = true;
            return DH_VOICE_GATE_START;
        }
        return DH_VOICE_GATE_NONE;
    }
    if (g->voiced && ++g->silence_blocks >= stop_blocks) {
        g->voiced = false;
        return DH_VOICE_GATE_STOP;
    }
    return DH_VOICE_GATE_NONE;
}

DhVoiceGateEvent dh_voice_gate_feed_empty(DhVoiceGate* g, int elapsed_ms, int stop_ms) {
    if (g == NULL || !g->voiced) return DH_VOICE_GATE_NONE;
    if (elapsed_ms > 0) g->empty_ms += elapsed_ms;
    if (g->empty_ms >= stop_ms) {
        g->voiced = false;
        g->empty_ms = 0;
        g->silence_blocks = 0;
        return DH_VOICE_GATE_STOP;
    }
    return DH_VOICE_GATE_NONE;
}

DhVoiceGateEvent dh_voice_gate_force_stop(DhVoiceGate* g) {
    if (g == NULL || !g->voiced) return DH_VOICE_GATE_NONE;
    g->voiced = false;
    g->silence_blocks = 0;
    g->empty_ms = 0;
    return DH_VOICE_GATE_STOP;
}
