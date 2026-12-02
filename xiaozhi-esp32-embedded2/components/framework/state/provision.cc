#include "provision.h"

#include <cstdint>

#include "storage.h"  // framework::storage::Storage（统一存储门面，REQ-38）

namespace framework {

bool Provision::HasWifiCredential() {
    uint8_t v = 0;
    return storage::Storage::nvs().GetInt<uint8_t>(kWifiCredKey, &v) == ESP_OK;
}

bool Provision::SaveWifiCredential(const char* ssid, const char* password) {
    auto& nvs = storage::Storage::nvs();
    const uint8_t cred = 1;
    // 三者全部成功才算写入成功：只写标记不写明细会让后续 STA 拿不到可用凭据。
    if (nvs.SetInt<uint8_t>(kWifiCredKey, cred) != ESP_OK) return false;
    if (nvs.SetStr(kWifiSsidKey, ssid) != ESP_OK) return false;
    if (nvs.SetStr(kWifiPassKey, password) != ESP_OK) return false;
    return true;
}

bool Provision::ClearWifiCredential() {
    auto& nvs = storage::Storage::nvs();
    const bool ok = nvs.Erase(kWifiCredKey) == ESP_OK &&
                    nvs.Erase(kWifiSsidKey) == ESP_OK &&
                    nvs.Erase(kWifiPassKey) == ESP_OK;
    return ok;
}

// 注：「是否已绑定」已归应用（app::Binding::IsBound()，REQ-42②），框架不再承载该事实。

}  // namespace framework
