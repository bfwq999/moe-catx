#include "device_token.h"

namespace framework {
namespace auth {

DeviceToken::Backend* DeviceToken::backend_ = nullptr;
std::string DeviceToken::token_;
bool DeviceToken::loaded_ = false;

void DeviceToken::SetBackend(Backend* backend) {
    backend_ = backend;
    // 换装后端后强制下次读取重新直载（应用装配期一次性动作）。
    loaded_ = false;
}

void DeviceToken::EnsureLoaded() {
    if (loaded_) {
        return;
    }
    loaded_ = true;  // 只直载一次：后端不可用/无值都按「无凭证」定态，避免重试风暴
    if (backend_ == nullptr) {
        return;
    }
    std::string persisted;
    if (backend_->Read(&persisted) && !persisted.empty()) {
        token_ = persisted;
    }
}

void DeviceToken::SetToken(const std::string& token) {
    if (token.empty()) {
        return;  // 空令牌不覆盖（AC-91：OTA 空值/缺失/解析失败保留既有值）
    }
    token_ = token;
    loaded_ = true;
    if (backend_ != nullptr) {
        backend_->Write(token);  // 写失败不回滚内存值；重启直载以 NVS 实际落盘为准
    }
}

std::string DeviceToken::GetToken() {
    EnsureLoaded();
    return token_;
}

void DeviceToken::Clear() {
    token_.clear();
    loaded_ = true;  // Clear 语义 = 显式置空，不再从后端直载
}

}  // namespace auth
}  // namespace framework
