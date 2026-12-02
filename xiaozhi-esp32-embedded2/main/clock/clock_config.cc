// 时钟表盘配置 IDF 侧实现（20261126_clock-device-config）。
//
// 纯逻辑（键面 / 校验）在 clock_config.h（header-only，host 可测）；
// 本文件承载 IDF 依赖部分：统一存储门面 NVS 读写。
// 失败语义（对齐 clock_timezone.cc 同款纪律）：
//   · 读失败 / 无键 ⇒ 回落默认（use_24h=true；package_id=""），不视为错误；
//   · 写失败 ⇒ 内存值已生效并告警，重启后以 NVS 实际落盘为准，不回滚。

#include "clock_config.h"

#include <cstring>
#include <string>

#include "esp_log.h"

#include "storage.h"   // framework::storage::Storage（NVS 门面）

namespace app {
namespace clock {

namespace {
constexpr const char* kTag = "clock_config";
}  // namespace

bool ClockConfigLoadUse24hFromNvs() {
    auto& nvs = framework::storage::Storage::nvs();
    int8_t stored = 0;
    if (nvs.GetInt<int8_t>(kNvsClockUse24hKey, &stored) == ESP_OK &&
        ClockUse24hValueValid(static_cast<int>(stored))) {
        return stored == 1;
    }
    return kUse24hDefault;
}

void ClockConfigSaveUse24hToNvs(bool use_24h) {
    const esp_err_t e =
        framework::storage::Storage::nvs().SetInt<int8_t>(kNvsClockUse24hKey, use_24h ? 1 : 0);
    if (e != ESP_OK) {
        ESP_LOGW(kTag, "use_24h 写入 NVS 失败: %s（本次内存已生效，重启回退）",
                 esp_err_to_name(e));
    }
}

std::string ClockConfigLoadPackageIdFromNvs() {
    auto& nvs = framework::storage::Storage::nvs();
    char buf[kClockPackageIdMaxLen + 1] = {0};
    size_t len = sizeof(buf) - 1;
    if (nvs.GetStr(kNvsClockPackageKey, buf, &len) == ESP_OK && len > 0 &&
        ClockPackageIdValid(buf)) {
        return std::string(buf, len);
    }
    return std::string();
}

void ClockConfigSavePackageIdToNvs(const std::string& package_id) {
    // 写入门禁：非法值（含空串）拒绝落盘——空串表示「未绑定」，保留既有值即可
    if (!ClockPackageIdValid(package_id.c_str())) {
        ESP_LOGW(kTag, "package_id 非法，拒绝写入 NVS（保留既有值）");
        return;
    }
    const esp_err_t e =
        framework::storage::Storage::nvs().SetStr(kNvsClockPackageKey, package_id.c_str());
    if (e != ESP_OK) {
        ESP_LOGW(kTag, "package_id 写入 NVS 失败: %s（本次内存已生效，重启回退）",
                 esp_err_to_name(e));
        return;
    }
    ESP_LOGI(kTag, "当前主题包已记录: %s", package_id.c_str());
}

}  // namespace clock
}  // namespace app
