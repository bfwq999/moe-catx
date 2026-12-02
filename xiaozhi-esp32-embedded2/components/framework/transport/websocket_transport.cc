#include "websocket_transport.h"

#include "ws_service.h"  // framework::WebSocketService（真实 WS 传输层）

namespace framework {
namespace xiaozhi {

WebsocketTransport::~WebsocketTransport() { Stop(); }

void WebsocketTransport::Start() {
    // 注册原始收数回调（WS 透传）。
    framework::WebSocketService::Instance().SetOnData(
        [this](const char* data, size_t len, bool binary) {
            if (on_data_) on_data_(data, len, binary);
        });
    // 订阅 WS 连接状态，转译为 TransportState 上送。
    framework::EventBus::Instance().Subscribe(
        framework::kWebSocketEventBase, framework::kAnyEventId, this);
}

void WebsocketTransport::Stop() {
    framework::EventBus::Instance().Unsubscribe(
        framework::kWebSocketEventBase, framework::kAnyEventId, this);
}

bool WebsocketTransport::SendText(const std::string& text) {
    return framework::WebSocketService::Instance().Send(text);
}

bool WebsocketTransport::SendBinary(const void* data, size_t len) {
    return framework::WebSocketService::Instance().SendBinary(data, len);
}

void WebsocketTransport::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    (void)payload;
    if (base != framework::kWebSocketEventBase) return;
    const auto ev = static_cast<framework::WebSocketEvent>(id);
    if (ev == framework::WebSocketEvent::kConnected) {
        if (on_state_change_) on_state_change_(TransportState::kConnected);
    } else if (ev == framework::WebSocketEvent::kDisconnected ||
               ev == framework::WebSocketEvent::kError) {
        if (on_state_change_) on_state_change_(TransportState::kDisconnected);
    }
}

}  // namespace xiaozhi
}  // namespace framework
