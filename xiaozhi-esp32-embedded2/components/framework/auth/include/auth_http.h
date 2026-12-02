#ifndef FRAMEWORK_AUTH_AUTH_HTTP_H_
#define FRAMEWORK_AUTH_AUTH_HTTP_H_

#include <functional>
#include <memory>
#include <string>

#include "http.h"

namespace framework {
namespace auth {

// HTTP 鉴权装饰器（F-11 · 20261109_device-http-auth，api C-1 §10）：
// 包装任意 Http 实例，Open 前按让位规则自动注入设备凭证与设备标识头——
//   ① 令牌可得且未关闭：注入 Authorization: Bearer <token> + Device-Id + Client-Id；
//   ② 调用方显式 SetHeader("Authorization", …)：让位，自动注入不覆盖不拼接（sleep
//      既有 user_token 显式头经此规则自动保留）；
//   ③ SetAuthEnabled(false)：本连接不注入（按请求关闭开关）；
//   ④ 令牌为空：不携带任何 Authorization 头（不伪造空 Bearer，AC-92）。
// 其余 Http 方法全部透传，底层网络错误语义与状态码语义零改判。
// 零 IDF 依赖（MAC 等设备标识由构造入参注入），host 可测（AC-92 判定）。
class AuthHttp : public Http {
public:
    using TokenGetter = std::function<std::string()>;

    // inner：被装饰连接（所有权转移）；getter：令牌来源（生产 = DeviceToken::GetToken）；
    // device_id：设备标识（生产 = 设备 MAC，与 WS 握手 Device-Id/Client-Id 同源）。
    AuthHttp(std::unique_ptr<Http> inner, TokenGetter getter, std::string device_id);
    ~AuthHttp() override = default;

    // 按请求关闭自动注入（连接级；默认开启）。
    void SetAuthEnabled(bool enabled) { auth_enabled_ = enabled; }

    // ---- Http 透传 + 注入点 ----
    void SetTimeout(int timeout_ms) override;
    void SetHeader(const std::string& key, const std::string& value) override;
    void SetContent(std::string&& content) override;
    void SetKeepAlive(bool enable) override;
    NetworkResult<> Open(const std::string& method, const std::string& url) override;
    void Close() override;
    NetworkResult<int> Read(char* buffer, size_t buffer_size) override;
    NetworkResult<int> Write(const char* buffer, size_t buffer_size) override;
    NetworkResult<int> GetStatusCode() override;
    std::string GetResponseHeader(const std::string& key) const override;
    size_t GetBodyLength() override;
    std::string ReadAll() override;

private:
    void InjectAuthHeaders();

    std::unique_ptr<Http> inner_;
    TokenGetter getter_;
    std::string device_id_;
    bool auth_enabled_{true};   // 按请求关闭开关
    bool explicit_auth_{false}; // 调用方显式设置过 Authorization（让位）
    bool injected_{false};      // 本连接已注入过（防重复 Open 重复注头）
};

}  // namespace auth
}  // namespace framework

#endif  // FRAMEWORK_AUTH_AUTH_HTTP_H_
