#ifndef FRAMEWORK_DEVICE_AUDIO_OUTPUT_H_
#define FRAMEWORK_DEVICE_AUDIO_OUTPUT_H_

#include <cstddef>
#include <cstdint>

namespace framework {

class CodecDevice;

// 把一段 PCM 完整投递到 codec 输出通路（抽离自 XiaozhiApp::AudioOutputTask，便于 host 单测）。
//
// 仅负责写循环：循环 Write 直到全部样本写出或 Write 返回 ≤0。使能输出（StartOutput）由调用方
// 负责——真实 codec 的 StartOutput 可能 re-open I2S（moe / waveshare 即 esp_codec_dev_open），
// 须由调用方幂等守护，不可每帧重复调用。
//
// 当播放 ring 满（Write 返回 0）时调用 yield_cb（可为空）让出；yield_cb 为空则遇满即停。
// max_idle>0 时，连续 max_idle 次"满且已让出"仍写不出则放弃剩余（防死循环卡死，对应生产侧
// kMaxWriteRetry 护栏）；max_idle<=0 时仅靠 yield_cb 退避（测试可传 0 并要求不死循环）。
// 返回实际写出样本数（正常应等于 samples）。
int DeliverPcm(CodecDevice* codec, const int16_t* data, int samples,
              void (*yield_cb)(void) = nullptr, int max_idle = 0);

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_AUDIO_OUTPUT_H_
