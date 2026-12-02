#ifndef FRAMEWORK_AUTH_AUTH_NETWORK_INTERFACE_H_
#define FRAMEWORK_AUTH_AUTH_NETWORK_INTERFACE_H_

#include <memory>
#include <string>

#include "auth_http.h"
#include "network_interface.h"

namespace framework {
namespace auth {

// 网络接口包装（F-11 · 20261109_device-http-auth，api C-1 §10）：
// 包装板级 NetworkInterface，仅 CreateHttp() 返回 AuthHttp 装饰实例——应用装配处包一层，
// clock/digital_human/sleep/ota 等全部消费方自动获得凭证注入（AC-94）。
// 其余创建接口（Tcp/Ssl/Udp/Mqtt/WebSocket）全部透传：WS 令牌同源由 ws 子层经
// DeviceToken 读取，不经此包装。不持有 inner 的所有权（板级自持生命周期）。
// 零 IDF 依赖（device_id 与令牌来源均为构造入参），host 可测。
class AuthNetworkInterface : public ::NetworkInterface {
public:
    AuthNetworkInterface(::NetworkInterface* inner, AuthHttp::TokenGetter getter,
                         std::string device_id)
        : inner_(inner), getter_(std::move(getter)), device_id_(std::move(device_id)) {}

    std::unique_ptr<Http> CreateHttp(int connect_id = -1) override {
        auto inner_http = inner_->CreateHttp(connect_id);
        if (inner_http == nullptr) {
            return nullptr;
        }
        return std::make_unique<AuthHttp>(std::move(inner_http), getter_, device_id_);
    }
    std::unique_ptr<Tcp> CreateTcp(int connect_id = -1) override { return inner_->CreateTcp(connect_id); }
    std::unique_ptr<Tcp> CreateSsl(int connect_id = -1) override { return inner_->CreateSsl(connect_id); }
    std::unique_ptr<Udp> CreateUdp(int connect_id = -1) override { return inner_->CreateUdp(connect_id); }
    std::unique_ptr<Mqtt> CreateMqtt(int connect_id = -1) override { return inner_->CreateMqtt(connect_id); }
    std::unique_ptr<WebSocket> CreateWebSocket(int connect_id = -1) override {
        return inner_->CreateWebSocket(connect_id);
    }

private:
    ::NetworkInterface* inner_;
    AuthHttp::TokenGetter getter_;
    std::string device_id_;
};

}  // namespace auth
}  // namespace framework

#endif  // FRAMEWORK_AUTH_AUTH_NETWORK_INTERFACE_H_
