#pragma once
/* speech_vad.h — 说话语音活动检测（V10 / design §12.11 事件源前端）。
 *
 * 纯逻辑模块（无 RTOS / 无显示依赖，host 可单测）：由音频链路每帧喂入归一化
 * RMS（0..1），经 attack/release 包络平滑后以滞回阈值判定 speech_start /
 * speech_stop 状态。阈值与时间参数对齐 manifest speech.voice（energy_lt=0.07、
 * envelope attack 60ms / release 120ms、min_switch 120ms）。
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 与 manifest speech.voice 对齐的门限参数（标量进 JSON 后由主题包声明；
 * 当前随引擎编译期常量，换主题时由 theme_loader 填充——V10 先落地事件机制）。 */
#define SPEECH_VAD_START_TH 0.07f   /* 包络能量超过该值 → 开始说话 */
#define SPEECH_VAD_STOP_TH 0.07f    /* 包络能量低于该值并持续 → 停止说话 */
#define SPEECH_VAD_ATTACK_MS 60     /* 能量上升平滑（ms） */
#define SPEECH_VAD_RELEASE_MS 120   /* 能量下降平滑（ms） */
#define SPEECH_VAD_MIN_SWITCH_MS 120 /* 状态最小驻留（ms），防抖 */

typedef struct {
    float energy;             /* 包络能量（0..1） */
    bool speaking;            /* 当前判定：是否在说话 */
    uint32_t last_change_ms;  /* 上次状态切换时刻（调用方时钟，ms） */
    uint32_t silent_ms;       /* 连续静音累计（ms，仅 speaking 时统计） */
} SpeechVad;

/* 复位到初始态（未说话、零能量）。 */
void speech_vad_reset(SpeechVad* s);

/* 喂入一帧：rms 为归一化 RMS（0..1，非有限值按 0 处理）；dt_ms 为本帧时长；
 * now_ms 为调用方单调时钟（ms）。返回当前 speaking 状态；状态发生跃变时
 * *started / *stopped 对应置 true（调用方据此发 speech_start / speech_stop 事件）。 */
bool speech_vad_feed(SpeechVad* s, float rms, unsigned dt_ms, uint32_t now_ms,
                     bool* started, bool* stopped);

#ifdef __cplusplus
}
#endif
