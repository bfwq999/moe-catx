#ifndef FRAMEWORK_MESSAGE_AUDIO_ROUTE_H_
#define FRAMEWORK_MESSAGE_AUDIO_ROUTE_H_

#include <cstddef>
#include <cstdint>

namespace framework {
namespace message {

// 下行语音帧格式版本（由 hello 协商结果决定）。
//
// 格式判定**只依据本枚举**，禁止凭长度 / 首字节猜测帧格式 —— 裸流的首字节是 Opus 数据本身，
// 若被当作 v3 的 type 字段解析会直接损坏音频（见 design §5.8）。
enum class AudioFrameVersion : uint8_t {
    kRaw = 0,  // 裸流：整帧即 Opus 数据（未协商 / 老服务端），route_id 恒为 0
    kV2 = 2,   // v2 帧头：route 存于 reserved 的最低字节
    kV3 = 3,   // v3 帧头：type | route | payload_size(2,BE) | payload
};

// 语音帧解析产物。payload 指向**帧内缓冲区**（不拷贝），调用方须在帧生命周期内使用。
struct AudioFrameView {
    uint8_t route_id = 0;  // 0 = 默认监听者（等价既有单一消费者行为）
    const uint8_t* payload = nullptr;
    size_t payload_size = 0;
};

// 解析下行二进制语音帧，产出路由标识与净荷视图。
// 返回 false 的情形（一律安全拒绝，不越界读、不崩溃）：空指针 / 零长度 / 长度不足 /
// 非音频帧（type 字段非 OPUS）。
bool ParseAudioFrame(const char* data, size_t len, AudioFrameVersion version,
                     AudioFrameView* out);

}  // namespace message
}  // namespace framework

#endif  // FRAMEWORK_MESSAGE_AUDIO_ROUTE_H_
