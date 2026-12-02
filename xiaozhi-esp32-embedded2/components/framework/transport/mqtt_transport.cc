#include "mqtt_transport.h"

#include "mqtt_service.h"  // framework::MqttService（真实 MQTT 传输层，预留）

namespace framework {
namespace xiaozhi {

void MqttTransport::Start() {
    framework::MqttService::Instance().SetOnData(
        [this](const char* data, size_t len, bool binary) {
            if (on_data_) on_data_(data, len, binary);
        });
}

void MqttTransport::Stop() {}

bool MqttTransport::SendText(const std::string& text) {
    return framework::MqttService::Instance().Send(text);
}

bool MqttTransport::SendBinary(const void* data, size_t len) {
    return framework::MqttService::Instance().SendBinary(data, len);
}

}  // namespace xiaozhi
}  // namespace framework
