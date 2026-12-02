#include "mqtt_service.h"

namespace framework {

MqttService& MqttService::Instance() {
    static MqttService s;
    return s;
}

void MqttService::Start() {
    // TODO(xiaozhi): 接入 MQTT broker 连接 + UDP 音频通道。
}

bool MqttService::Send(const std::string&) {
    return false;  // 预留：未实现
}

bool MqttService::SendBinary(const void*, size_t) {
    return false;  // 预留：未实现
}

}  // namespace framework
