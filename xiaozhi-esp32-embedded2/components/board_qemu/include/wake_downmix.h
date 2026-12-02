#ifndef BOARD_QEMU_WAKE_DOWNMIX_H_
#define BOARD_QEMU_WAKE_DOWNMIX_H_

#include <cstddef>
#include <cstdint>

namespace board_qemu {

// QEMU 本地唤醒采集链的 PCM 降混纯函数（零环境依赖，便于 host 纯逻辑测试；F-10/AC-17）。
//
// DecodeMicCh0：ref_en 交织帧 [mic, ref]（字布局低 16 位=mic/ch0、高 16 位=ref，F-9 契约）
//   按帧取 ch0(mic) 降混为单声道，ref 样本丢弃；mono 模式（参考通道未生效）样本流即单声道，
//   由调用方直取（memcpy 语义），不经本函数。
//   samples = 总交织样本数（帧数 = samples/2，与 QemuCodecDevice::Read 交织契约同口径）；
//   奇数尾部半帧防御性截断（读方保证偶数，不产生脏样本外溢）。
//   返回实际降混帧数。
// 取位口径与 moE/waveshare 板唤醒降混一致（design §5.4 / §5.7）。
// 单测见 test/qemu_wake/test_wake_downmix.cc（AC-17 判据的精确锁死）。
inline size_t DecodeMicCh0(const int16_t* interleaved, size_t samples, int16_t* mono_out) {
    const size_t frames = samples / 2;
    for (size_t i = 0; i < frames; ++i) {
        mono_out[i] = interleaved[2 * i];  // ch0 = 低 16 位 = mic（F-9 字布局）
    }
    return frames;
}

}  // namespace board_qemu

#endif  // BOARD_QEMU_WAKE_DOWNMIX_H_
