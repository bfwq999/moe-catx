#pragma once
// 20261201_offline-prompt-asset-ogg：离线提示音 assets 资产访问门面（AC-201）。
//
// 资产：/assets/xiaozhi/network_unavailable.ogg（24kbps/16kHz/mono/60ms 帧、≤8KB、
// 尾部静音 ≤100ms，由 xiaozhi-esp32-scripts/make_clock_assets/make_offline_prompt.py
// 构建期生成并经 assets 分区烤入），替代内嵌裸帧常量数组（可独立替换不再重编固件）。
//
// 栈纪律红线（AGENTS.md / design §3.20）：
// - ReadOgg 必须在片内栈上下文调用（事件任务栈内，littlefs 读 flash）；
//   PSRAM 栈读 flash 会踩坏 vadnet/wakenet（历史 panic）。
// - DecodeToPcm 必须在 PSRAM 充裕栈上下文调用（esp_audio_simple_dec 栈开销大）。

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace app::offline_prompt_asset {

inline constexpr const char* kOggPath = "/assets/xiaozhi/network_unavailable.ogg";
inline constexpr size_t kOggMaxBytes = 8192;  // 与构建期断言一致（AC-201）
inline constexpr uint32_t kSampleRate = 16000;

// 片内栈上下文整段预读 ogg 资产：成功返回 true 并填充 out（≤kOggMaxBytes，OggS 魔数校验）。
bool ReadOgg(std::vector<uint8_t>* out);

// 内存 OGG→16kHz mono PCM 解码：on_pcm(samples, count) 逐块回调，返回 false 即中止
// （取消/输出异常）。pre_skip（OpusHead 48kHz 域）在 16kHz 输出域按 /3 丢弃。
// 成功返回 true（on_pcm 未中止）；解码结构性失败返回 false。
bool DecodeToPcm(const std::vector<uint8_t>& ogg,
                 const std::function<bool(const int16_t*, size_t)>& on_pcm);

}  // namespace app::offline_prompt_asset
