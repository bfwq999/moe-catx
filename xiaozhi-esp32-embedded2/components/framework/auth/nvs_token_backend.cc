#include "nvs_token_backend.h"

#include <esp_log.h>

#include "storage.h"

namespace framework {
namespace auth {

namespace {
constexpr const char* kTag = "device_token";
// 键面单点真源：data-model.md §12（门面固定 namespace、键 ws_token）。
constexpr const char* kTokenKey = "ws_token";
}  // namespace

bool NvsTokenBackend::Write(const std::string& token) {
    esp_err_t err = storage::Storage::nvs().SetStr(kTokenKey, token.c_str());
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "凭证持久化失败 0x%x（保留内存值）", err);
        return false;
    }
    return true;
}

bool NvsTokenBackend::Read(std::string* out) {
    if (out == nullptr) {
        return false;
    }
    // 两段式：先探长度（NVS 约定 out=NULL 返回所需长度），再实读。
    size_t len = 0;
    esp_err_t err = storage::Storage::nvs().GetStr(kTokenKey, nullptr, &len);
    if (err != ESP_OK || len == 0) {
        return false;  // 无值（含 NVS 未初始化/键不存在）＝「无凭证」定态
    }
    out->assign(len, '\0');
    err = storage::Storage::nvs().GetStr(kTokenKey, out->data(), &len);
    if (err != ESP_OK) {
        return false;
    }
    out->resize(len > 0 && out->back() == '\0' ? len - 1 : len);
    return true;
}

}  // namespace auth
}  // namespace framework
