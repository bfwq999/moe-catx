#ifndef BOARD_QEMU_CODEC_PCM_H_
#define BOARD_QEMU_CODEC_PCM_H_

#include <cstdint>

namespace board_qemu {

// QEMU 虚拟音频写路径的 PCM 处理纯函数（零环境依赖，便于 host 纯逻辑测试）。
//
// ClampPcm     ：把任意 int32 样本截断到 int16 范围（防 Write 缩放后溢出失真）。
// VolumeToScale：音量(0-100) → 写路径缩放系数（0.0-1.0）；虚拟音频无硬件音量寄存器。
//
// 这些纯函数被 qemu_codec.cc 的 Write / ApplyVolume 直接调用，行为保持单一真源；
// 单测见 test/codec/test_codec_pcm.cc（AC-11 限幅/缩放判据的精确锁死）。
inline int16_t ClampPcm(int32_t s) {
    if (s > 32767) return 32767;
    if (s < -32768) return -32768;
    return static_cast<int16_t>(s);
}

inline float VolumeToScale(int volume_pct) {
    return static_cast<float>(volume_pct) / 100.0f;
}

}  // namespace board_qemu

#endif  // BOARD_QEMU_CODEC_PCM_H_
