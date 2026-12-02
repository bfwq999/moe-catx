// dh_mouth_driver.h — 下行音频 → 嘴形驱动（V21 口型同步）的纯逻辑实现，零 ESP 依赖，host 可编译。
//
// 把原本散落在 DigitalHuman::OnSpeechActivity / OnDownlinkAudio 里的两条接线逻辑收敛到本模块：
//   · 下行语音活动（是否正在出声）→ 经 rig 命令 talk:start / talk:stop 激活 / 停止 voice 行为；
//   · 每块解码后 PCM 的能量（RMS + 块时长）→ 先做自适应能量归一化（AC-101：慢速峰值跟踪
//     env_max，norm = rms/max(env_max,ε)，对 TTS 绝对响度解耦）→ 再经"输出延迟补偿"延迟线
//     回退约 latency_ms 后，转发给 rig 的 voice 行为（归一化 RMS ∈ [0,1] → MouthShape 开合度），
//     使嘴在样本离开 DAC 时才开。
//
// 抽成本模块后，固件侧原样调用、host 单测可直接 link 真实驱动逻辑（含延迟线），
// 从而覆盖此前 unit 测试停在 rig 层、复刻接线而测不到真实 bug 的盲区。
//
// 与 dh_listen_params 同类：放本目录（不进 include/），依赖"当前文件目录优先"解析 rig/ 头。

#ifndef DH_MOUTH_DRIVER_H
#define DH_MOUTH_DRIVER_H

#include "rig/rig_rule.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MouthDriver MouthDriver;

// 绑定 rig 运行时（voice 行为以其 id "voice" 寻址）；latency_ms 为输出延迟补偿（样本离 DAC
// 真正出声的延迟，板相关，真机按 I2S 缓冲调）。主题未声明 voice 时 set_speaking/feed 静默无效。
// 返回 NULL 表示 rule 为空；调用方持有所有权，结束时 mouth_driver_free。
MouthDriver* mouth_driver_new(RigRule* rule, uint32_t latency_ms);

void mouth_driver_free(MouthDriver* d);

// 下行语音活动（true=正在出声）→ rig 命令 talk:start / talk:stop（激活 / 停止 voice 行为）。
// 与 DigitalHuman::OnSpeechActivity 语义一致：仅下行走这里，驱动主题的 voice（audio 型）行为。
void mouth_driver_set_speaking(MouthDriver* d, bool speaking);

// 下行音频能量回调：每块 PCM 的 RMS（相对满幅 [0,1]）+ 块时长 ms。先自适应能量归一化
// （norm = rms/max(env_max,ε)，慢速峰值跟踪、对 TTS 绝对响度解耦），再经输出延迟补偿延迟线
// 回退约 latency_ms 的那一帧转发给 rig 的 voice 行为（归一化 RMS ∈ [0,1] → MouthShape 开合度）。
void mouth_driver_feed_audio(MouthDriver* d, double rms, double dt_ms);

// human speak 自播放说话口型（非音量同步）：把经过的毫秒数 t_ms 映射成一段正弦 RMS 包络
//（∈ [0.04,0.40]，落在归一化 [0,1] 区间内；合成路径不经 MouthDriver 归一化，语义不变），
// 供 DigitalHuman::TickSpeakAnimation 注入 rig 的 voice 行为，使嘴随合成节奏开合。纯函数、零状态、
// 零 ESP 依赖，host 单测可直接调用断言（closure 此前「human speak 嘴型不动」盲区）。
double dh_speak_synth_rms(double t_ms);

// 仅供测试：返回上一次 feed 经延迟线"回退选中"的那一帧归一化 RMS（即实际转发给 rig 的能量，
// AC-101 归一化域 [0,1]），用于断言"喂入 X、约 latency_ms 后 rig 才拿到 X"的补偿正确性。
double mouth_driver_peek_delayed_rms(const MouthDriver* d);

#ifdef __cplusplus
}
#endif

#endif  // DH_MOUTH_DRIVER_H
