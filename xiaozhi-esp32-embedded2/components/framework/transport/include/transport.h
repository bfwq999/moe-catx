#ifndef FRAMEWORK_XIAOZHI_TRANSPORT_H_
#define FRAMEWORK_XIAOZHI_TRANSPORT_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace framework {
namespace xiaozhi {

// 传输层状态：真实网络层 → 逻辑网络层（Transport）的上送信号。
enum class TransportState {
    kConnecting,
    kConnected,
    kDisconnected,
    kError,
};

// 传输类型（配置 / 工厂选择；kMqtt 预留）。
enum class TransportType {
    kWebsocket,
    kMqtt,
};

// 逻辑网络层与真实网络层之间的抽象边界（REQ-9 衍生）：
// 屏蔽 WebSocket / MQTT 等具体传输，使上层（小智协议语义）只面向本接口编程，
// 不感知底层是 WS 还是 MQTT。本接口**不含任何小智业务语义**。
class Transport {
public:
    using DataCallback = std::function<void(const char* data, size_t len, bool binary)>;
    using StateCallback = std::function<void(TransportState state)>;

    virtual ~Transport() = default;

    // 绑定到真实传输并启动监听。不负责发起物理连接（真实连接的建立由真实网络层
    // 既有机制管理，例如 framework::WebSocketService 由 OtaService 在网络链路就绪后 Start）。
    virtual void Start() = 0;
    virtual void Stop() = 0;

    // 文本帧 / 二进制帧发送（对应 WebSocket 的 text / binary opcode）。
    virtual bool SendText(const std::string& text) = 0;
    virtual bool SendBinary(const void* data, size_t len) = 0;

    void SetOnData(DataCallback cb) { on_data_ = std::move(cb); }
    void SetOnStateChange(StateCallback cb) { on_state_change_ = std::move(cb); }

protected:
    DataCallback on_data_;
    StateCallback on_state_change_;
};

}  // namespace xiaozhi
}  // namespace framework

#endif  // FRAMEWORK_XIAOZHI_TRANSPORT_H_
