// tts stop 上行排空门控（零依赖纯函数，供 OnTtsMessage 与 host 单测共用）。
//
// 20261123_interrupt-audio-continuity（AC-161）背景：旧实现 tts stop 一律置
// input_flush_ 排空采集缓冲。具 AEC 能力板（真机 AEC 板 / QEMU 具参考通道）
// 播放期上行全程连续（F-18 全双工）、无抑制期回声积累——tts stop 时缓冲里是
// 用户实时语音，排空纯属误伤（阻塞满读下吞约 120ms 首音）；排空 + AFE Reset
// 还丢弃 AFE 内已消回声的实时帧并破坏 RNN 状态。故 AEC 板 tts stop 零排空，
// 回声由 AEC 消除；非 AEC 板播放期上行被抑制、恢复上行瞬间缓冲含抑制期回声
// 帧，维持既有排空（防"过去的噪声"上行）。
//
// 注意：StartChat 的会话启动排空不受本门控影响（会话开始前积压的历史录音
// 排空属合理口径，彼时无用户会话语音可丢）。
#pragma once

namespace app {

// tts stop 时是否执行上行采集排空：仅非 AEC 板排空（true），AEC 板零排空（false）。
inline bool ShouldFlushUplinkOnTtsStop(bool aec_capable) {
    return !aec_capable;
}

}  // namespace app
