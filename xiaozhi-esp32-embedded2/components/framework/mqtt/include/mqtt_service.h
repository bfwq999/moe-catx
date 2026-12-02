#ifndef FRAMEWORK_MQTT_MQTT_SERVICE_H_
#define FRAMEWORK_MQTT_MQTT_SERVICE_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace framework {

// 真实网络层：MQTT 传输服务（预留，REQ-9 衍生）。
//
// 对应老工程 embedded/main/protocols/mqtt_protocol.cc 的传输能力
// （MQTT 长连 + UDP 音频通道 + AES-CTR 加密）。当前工程尚无 4G/ML307 板，故**仅占位**，
// 接口形态对齐 framework::WebSocketService（Connect / Send / 数据回调 / 连接状态广播），
// 待 4G 板就绪后接入 esp-ml307 的 MQTT 与 UDP 能力。
class MqttService {
public:
    static MqttService& Instance();
    MqttService(const MqttService&) = delete;
    MqttService& operator=(const MqttService&) = delete;

    // TODO(xiaozhi): 接入 MQTT broker 连接 + UDP 音频通道 + 指数退避重连。
    void Start();
    bool Send(const std::string& text);
    bool SendBinary(const void* data, size_t len);

    using DataCallback = std::function<void(const char* data, size_t len, bool binary)>;
    void SetOnData(DataCallback cb) { on_data_ = std::move(cb); }

private:
    MqttService() = default;
    DataCallback on_data_;
};

}  // namespace framework

#endif  // FRAMEWORK_MQTT_MQTT_SERVICE_H_
