// audio_route.cc — 下行语音帧路由解析（specs/transport REQ-14 / REQ-15）。
//
// 零 ESP 依赖（不引 ESP 日志 / 错误码 / 定时器 / 事件总线等头文件）：字节序转换自行实现，
// 使本文件可在宿主机编译并纳入 host 自动化门禁（AC-19③）。
//
// 只做「取路由 + 切净荷」，不做解码、不做分发、不做播放仲裁。

#include "audio_route.h"

namespace framework {
namespace message {

namespace {

// 帧头内字段均为网络序（大端）；此处自行实现，避免引入 lwip / esp 头。
uint16_t ReadBe16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

uint32_t ReadBe32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

// v3 帧头：type(1) | route_id(1) | payload_size(2,BE)
constexpr size_t kV3HeaderSize = 4;
// v2 帧头：version(2) | type(2) | reserved(4) | timestamp(4) | payload_size(4,BE)
constexpr size_t kV2HeaderSize = 16;
// v2 的 reserved 位于偏移 4..7，route 取其中的最低字节（偏移 7）。
constexpr size_t kV2RouteOffset = 7;
// v2 的 payload_size 偏移。
constexpr size_t kV2PayloadSizeOffset = 12;
// 帧类型：0 = OPUS（音频），1 = JSON（非音频，拒绝）。
constexpr uint8_t kFrameTypeOpus = 0;

}  // namespace

bool ParseAudioFrame(const char* data, size_t len, AudioFrameVersion version,
                     AudioFrameView* out) {
    if (data == nullptr || out == nullptr || len == 0) {
        return false;
    }
    const uint8_t* p = reinterpret_cast<const uint8_t*>(data);

    switch (version) {
        case AudioFrameVersion::kRaw: {
            // 裸流（未协商 / 老服务端）：整帧即净荷，路由恒为默认 0。
            out->route_id = 0;
            out->payload = p;
            out->payload_size = len;
            return true;
        }
        case AudioFrameVersion::kV3: {
            if (len < kV3HeaderSize) {
                return false;
            }
            if (p[0] != kFrameTypeOpus) {  // 非音频帧（如 JSON），不投给音频监听者
                return false;
            }
            const size_t payload_size = ReadBe16(p + 2);
            if (len < kV3HeaderSize + payload_size) {
                return false;
            }
            out->route_id = p[1];
            out->payload = p + kV3HeaderSize;
            out->payload_size = payload_size;
            return true;
        }
        case AudioFrameVersion::kV2: {
            if (len < kV2HeaderSize) {
                return false;
            }
            const size_t payload_size = ReadBe32(p + kV2PayloadSizeOffset);
            if (len < kV2HeaderSize + payload_size) {
                return false;
            }
            out->route_id = p[kV2RouteOffset];
            out->payload = p + kV2HeaderSize;
            out->payload_size = payload_size;
            return true;
        }
        default:
            return false;
    }
}

}  // namespace message
}  // namespace framework
