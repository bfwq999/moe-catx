#include "binding.h"

#include <cstdint>

#include <esp_err.h>
#include <esp_log.h>

#include "storage.h"  // framework::storage::Storage（统一存储门面，REQ-38）

namespace app {

bool Binding::IsBound() {
    uint8_t v = 0;
    if (framework::storage::Storage::nvs().GetInt<uint8_t>(kBoundKey, &v) != ESP_OK) {
        return false;
    }
    return v != 0;
}

void Binding::SetBound(bool bound) {
    // 绑定事实缓存刷新（REQ-30 / D20）：云端权威状态写入 NVS（SetInt 自动 commit）。
    const uint8_t v = bound ? 1 : 0;
    const esp_err_t err = framework::storage::Storage::nvs().SetInt<uint8_t>(kBoundKey, v);
    if (err != ESP_OK) {
        ESP_LOGE("binding", "写入绑定缓存失败 (err=0x%x)", static_cast<int>(err));
    }
}

}  // namespace app
