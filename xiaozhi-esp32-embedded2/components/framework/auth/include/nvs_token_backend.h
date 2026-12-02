#ifndef FRAMEWORK_AUTH_NVS_TOKEN_BACKEND_H_
#define FRAMEWORK_AUTH_NVS_TOKEN_BACKEND_H_

#include "device_token.h"

namespace framework {
namespace auth {

// 生产持久化后端（F-11 · 20261109_device-http-auth）：把凭证经统一存储门面
// （storage/）写穿透 NVS。键面单点真源见 data-model.md §12（门面固定 namespace、
// 键 ws_token）；不得绕过门面直调 nvs API（IP-5 口径）。IDF 侧专用（依赖 esp 头），
// host 测试不链接本文件、注入内存桩替代。
class NvsTokenBackend : public DeviceToken::Backend {
public:
    bool Write(const std::string& token) override;
    bool Read(std::string* out) override;
};

}  // namespace auth
}  // namespace framework

#endif  // FRAMEWORK_AUTH_NVS_TOKEN_BACKEND_H_
