#ifndef FRAMEWORK_XIAOZHI_WS_TRANSPORT_H_
#define FRAMEWORK_XIAOZHI_WS_TRANSPORT_H_

#include "event_bus.h"    // framework::Subscriber / EventBus
#include "ws_events.h"    // framework::kWebSocketEventBase / WebSocketEvent
#include "transport.h"    // framework::xiaozhi::Transport

namespace framework {
namespace xiaozhi {

// 真实网络层（WebSocket）适配器：包装 framework::WebSocketService，
// 把 WS 字节收发与连接事件翻译成 Transport 接口，使上层无感底层 WS。
class WebsocketTransport : public Transport, public framework::Subscriber {
public:
    WebsocketTransport() = default;
    ~WebsocketTransport() override;

    WebsocketTransport(const WebsocketTransport&) = delete;
    WebsocketTransport& operator=(const WebsocketTransport&) = delete;

    void Start() override;
    void Stop() override;

    bool SendText(const std::string& text) override;
    bool SendBinary(const void* data, size_t len) override;

    // framework::Subscriber：消费 kWebSocketEventBase，转译为 TransportState。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;
};

}  // namespace xiaozhi
}  // namespace framework

#endif  // FRAMEWORK_XIAOZHI_WS_TRANSPORT_H_
