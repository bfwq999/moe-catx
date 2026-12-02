#ifndef FRAMEWORK_XIAOZHI_MQTT_TRANSPORT_H_
#define FRAMEWORK_XIAOZHI_MQTT_TRANSPORT_H_

#include "transport.h"  // framework::xiaozhi::Transport

namespace framework {
namespace xiaozhi {

// 真实网络层（MQTT）适配器：包装 framework::MqttService（预留）。
// 当前工程尚无 4G/ML307 板，故仅占位；接口形态与 WebsocketTransport 对齐。
class MqttTransport : public Transport {
public:
    MqttTransport() = default;
    ~MqttTransport() override = default;

    MqttTransport(const MqttTransport&) = delete;
    MqttTransport& operator=(const MqttTransport&) = delete;

    void Start() override;
    void Stop() override;
    bool SendText(const std::string& text) override;
    bool SendBinary(const void* data, size_t len) override;
};

}  // namespace xiaozhi
}  // namespace framework

#endif  // FRAMEWORK_XIAOZHI_MQTT_TRANSPORT_H_
