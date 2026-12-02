#include "auth_http.h"

namespace framework {
namespace auth {

AuthHttp::AuthHttp(std::unique_ptr<Http> inner, TokenGetter getter, std::string device_id)
    : inner_(std::move(inner)), getter_(std::move(getter)), device_id_(std::move(device_id)) {}

void AuthHttp::SetTimeout(int timeout_ms) {
    inner_->SetTimeout(timeout_ms);
}

void AuthHttp::SetHeader(const std::string& key, const std::string& value) {
    if (key == "Authorization") {
        explicit_auth_ = true;  // 显式让位：Open 时不覆盖调用方凭据（AC-92）
    }
    inner_->SetHeader(key, value);
}

void AuthHttp::SetContent(std::string&& content) {
    inner_->SetContent(std::move(content));
}

void AuthHttp::SetKeepAlive(bool enable) {
    inner_->SetKeepAlive(enable);
}

void AuthHttp::InjectAuthHeaders() {
    if (injected_ || !auth_enabled_ || explicit_auth_ || !getter_) {
        return;
    }
    std::string token = getter_();
    if (token.empty()) {
        return;  // 无凭证：不携带任何 Authorization 头（不伪造空 Bearer，AC-92）
    }
    if (token.find(' ') == std::string::npos) {
        token = "Bearer " + token;  // 与 WS 握手同款宽容（裸 token 补 Bearer 前缀）
    }
    inner_->SetHeader("Authorization", token);
    inner_->SetHeader("Device-Id", device_id_);
    inner_->SetHeader("Client-Id", device_id_);
    injected_ = true;
}

NetworkResult<> AuthHttp::Open(const std::string& method, const std::string& url) {
    InjectAuthHeaders();
    return inner_->Open(method, url);
}

void AuthHttp::Close() {
    inner_->Close();
}

NetworkResult<int> AuthHttp::Read(char* buffer, size_t buffer_size) {
    return inner_->Read(buffer, buffer_size);
}

NetworkResult<int> AuthHttp::Write(const char* buffer, size_t buffer_size) {
    return inner_->Write(buffer, buffer_size);
}

NetworkResult<int> AuthHttp::GetStatusCode() {
    return inner_->GetStatusCode();
}

std::string AuthHttp::GetResponseHeader(const std::string& key) const {
    return inner_->GetResponseHeader(key);
}

size_t AuthHttp::GetBodyLength() {
    return inner_->GetBodyLength();
}

std::string AuthHttp::ReadAll() {
    return inner_->ReadAll();
}

}  // namespace auth
}  // namespace framework
