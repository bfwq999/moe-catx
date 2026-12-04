#include "firmware_upgrade.h"

#include <esp_https_ota.h>
#include <esp_http_client.h>
#include <esp_log.h>
#include <esp_system.h>

#include "message_channel.h"
#include "ota_report_policy.h"

namespace app {
namespace {

constexpr char kTag[] = "fw_upgrade";

void ReportProgress(const char* stage, int percent) {
    const std::string payload = BuildOtaProgress(stage, percent);
    if (!payload.empty()) {
        framework::message::MessageChannel::Instance().Send("ota_progress", payload);
    }
}

}  // namespace

esp_err_t FirmwareUpgrade::Upgrade(const std::string& url) {
    if (url.empty()) return ESP_ERR_INVALID_ARG;

    ReportProgress("downloading", 10);
    esp_http_client_config_t http_cfg = {};
    http_cfg.url = url.c_str();
    http_cfg.timeout_ms = 60000;
    http_cfg.keep_alive_enable = true;

    esp_https_ota_config_t ota_cfg = {};
    ota_cfg.http_config = &http_cfg;

    ReportProgress("verifying", 90);
    esp_err_t err = esp_https_ota(&ota_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "固件升级失败：%s", esp_err_to_name(err));
        return err;
    }
    ReportProgress("writing", 95);
    const std::string done = BuildOtaResult("success");
    framework::message::MessageChannel::Instance().Send("ota_result", done);
    ESP_LOGI(kTag, "固件升级成功，重启生效");
    esp_restart();
    return ESP_OK;  // unreachable（esp_restart 不返回）
}

}  // namespace app
