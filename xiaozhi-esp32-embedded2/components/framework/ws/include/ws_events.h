#ifndef FRAMEWORK_WS_WS_EVENTS_H_
#define FRAMEWORK_WS_WS_EVENTS_H_

#include <cstdint>

#include "esp_event_base.h"

namespace framework {

// WebSocket 服务业务事件 base（应用端订阅以处理业务，REQ-11）。
// 用内联变量（C++17 inline）定义：base 按指针比较、需全局唯一；内联使任一引用 TU 自带定义，
// 避免 main 跨库引用时受静态库链接顺序（ld 对重复归档去重、只扫描首次）影响而报未定义（REQ-11）。
inline esp_event_base_t const kWebSocketEventBase = "kWebSocketEventBase";

// WebSocket 生命周期事件（base 内 id，从 0 起）。
enum class WebSocketEvent : int32_t {
    kConnecting = 0,   // 开始建连（无载荷）
    kConnected,        // 握手完成（无载荷）
    kDisconnected,     // 连接断开（载荷 WebSocketStatusEvent）
    kError,            // 错误（载荷 WebSocketStatusEvent）
};

// 断连 / 错误载荷（POD，随事件值拷贝，多订阅者安全，REQ-11）。
struct WebSocketStatusEvent {
    int code = 0;  // 0=正常/网络断开；>0=错误码（来自 NetworkError::code）
};

}  // namespace framework

#endif  // FRAMEWORK_WS_WS_EVENTS_H_
