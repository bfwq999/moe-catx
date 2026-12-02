/* speech_vad.c — 说话语音活动检测实现（V10 / design §12.11）。纯逻辑，host 可单测。 */
#include "speech_vad.h"
#include <math.h>
#include <stddef.h>   // NULL

void speech_vad_reset(SpeechVad* s) {
    if (s == NULL) return;
    s->energy = 0.0f;
    s->speaking = false;
    s->last_change_ms = 0;
    s->silent_ms = 0;
}

bool speech_vad_feed(SpeechVad* s, float rms, unsigned dt_ms, uint32_t now_ms,
                     bool* started, bool* stopped) {
    if (s == NULL) return false;
    if (started != NULL) *started = false;
    if (stopped != NULL) *stopped = false;
    if (!isfinite(rms)) rms = 0.0f;
    rms = fminf(1.0f, fmaxf(0.0f, rms));

    /* 包络平滑：上升快（attack）、下降慢（release）——先过包络再比阈值，
     * 避免单帧抖动误触发（对齐 manifest speech.voice.envelope）。 */
    const float tau = (rms > s->energy) ? (float)SPEECH_VAD_ATTACK_MS
                                        : (float)SPEECH_VAD_RELEASE_MS;
    const float dt = (float)dt_ms;
    s->energy += (rms - s->energy) * (dt / (tau + dt));

    if (!s->speaking) {
        /* 未说话：能量越过 start 阈值且距上次切换已过最小驻留 → speech_start。 */
        if (s->energy >= SPEECH_VAD_START_TH &&
            (uint32_t)(now_ms - s->last_change_ms) >= SPEECH_VAD_MIN_SWITCH_MS) {
            s->speaking = true;
            s->last_change_ms = now_ms;
            s->silent_ms = 0;
            if (started != NULL) *started = true;
        }
    } else {
        /* 说话中：能量低于 stop 阈值累计静音；持续超过最小驻留 → speech_stop。
         * 能量回升立即清零静音累计（滞回：stop 阈值与 start 相同，靠 release
         * 包络 + 驻留时间防抖）。 */
        if (s->energy < SPEECH_VAD_STOP_TH) {
            s->silent_ms += dt_ms;
            if (s->silent_ms >= SPEECH_VAD_MIN_SWITCH_MS) {
                s->speaking = false;
                s->last_change_ms = now_ms;
                s->silent_ms = 0;
                if (stopped != NULL) *stopped = true;
            }
        } else {
            s->silent_ms = 0;
        }
    }
    return s->speaking;
}
