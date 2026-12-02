#ifndef FRAMEWORK_MESSAGE_ENVELOPE_H_
#define FRAMEWORK_MESSAGE_ENVELOPE_H_

// 消息信封编解码（框架消息通道层，specs/transport REQ-8 / REQ-9 / REQ-12）。
//
// 线上格式（小智云端协议重新规划后的固定形状）：
//   上行：{"session_id":"<sid>","type":"<type>","payload":<payload_json>}
//   下行：binary 帧（音频等，不经本层）或 {"type":"<type>","payload":<payload_json>}
//
// 本单元为**零 ESP 依赖纯逻辑**（仅 C++ 标准库）：宿主机 PC gcc 可直接编译，
// host 单测自动判定（test/message/），固件侧由 message_channel.cc 委托。
// 不含任何具体小智消息类型名（transport REQ-11）。

#include <cstddef>
#include <string>

namespace framework {
namespace message {

// 构造上行信封（REQ-8）：
//   session_id / type 做最小 JSON 转义（" \ 与 ASCII 控制字符）；
//   payload_json 为调用方给出的合法 JSON 文本（对象 / 数组 / 标量），**原样嵌入**
//   （不转义，避免对嵌套结构二次转义）；session_id 为空串时输出 ""（未协商口径）。
std::string BuildEnvelope(const std::string& session_id, const std::string& type,
                          const std::string& payload_json);

// 下行解析产物（REQ-9，双模）：
//   type    = "type" 值（容忍 "type": "x" 空格变体）；缺失为空串；
//   payload = 新格式取 payload 的原始 JSON 文本；旧平铺格式（无 payload 键）取整条消息。
struct IncomingMessage {
    std::string type;
    std::string payload;
};

// 解析下行文本消息。返回 false = 不可用（空输入 / 非 JSON 对象 / 既无 type 也无 payload），
// 调用方安全忽略。永不越界访问（len 外的字节不读）。
bool ParseEnvelope(const char* json, size_t len, IncomingMessage* out);

// std::string 便捷重载。
inline bool ParseEnvelope(const std::string& json, IncomingMessage* out) {
    return ParseEnvelope(json.data(), json.size(), out);
}

}  // namespace message
}  // namespace framework

#endif  // FRAMEWORK_MESSAGE_ENVELOPE_H_
