#ifndef XIAOZHI_AUDIO_ENERGY_H
#define XIAOZHI_AUDIO_ENERGY_H

#include <cstddef>
#include <cstdint>
#include <cmath>

// 下行音频块能量计算（纯逻辑，零 ESP 依赖，可被 host 单测直接 include）。
// 与 xiaozhi_app.cc AudioOutputTask 的口型同步能量计算同源；抽出来便于单测隔离：
//   · audio_block_rms    —— 16bit PCM 块 RMS（相对满幅 [0,1]，满幅=32768）；
//   · audio_block_dt_ms  —— 块时长（毫秒），由采样数 / 采样率得出（下行固定 16kHz）。
inline float audio_block_rms(const int16_t* pcm, size_t n) {
    if (pcm == nullptr || n == 0) return 0.0f;
    double sum_sq = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double v = static_cast<double>(pcm[i]);
        sum_sq += v * v;
    }
    return static_cast<float>(std::sqrt(sum_sq / static_cast<double>(n)) / 32768.0);
}

inline uint32_t audio_block_dt_ms(size_t n, uint32_t sample_rate_hz) {
    if (sample_rate_hz == 0) return 0;
    return static_cast<uint32_t>(static_cast<uint64_t>(n) * 1000u /
                                static_cast<uint64_t>(sample_rate_hz));
}

#endif  // XIAOZHI_AUDIO_ENERGY_H
