#include "reset_service.h"

#include <esp_log.h>
#include <esp_system.h>

#include "message_channel.h"
#include "shared_download.h"
#include "storage.h"
#include "reset_report_policy.h"

namespace {

constexpr char kTag[] = "reset_svc";

}  // namespace

esp_err_t ResetService::Start(framework::App* app) {
    app_ = app;
    // 回调在 WS 收数任务上下文：先回报 accepted（不变量：回报先于清空），再投递 worker。
    framework::message::MessageChannel::Instance().Subscribe(
        "factory_reset", [this](const framework::message::IncomingMessage&) {
            auto& channel = framework::message::MessageChannel::Instance();
            channel.Send("factory_reset_result", app::BuildFactoryResetResult(true));
            if (app::SharedDownloadService::Instance().Submit(&ResetJob, this) != ESP_OK) {
                channel.Send("factory_reset_result",
                             app::BuildFactoryResetResult(false, "job_submit"));
            }
        });
    return ESP_OK;
}

void ResetService::ResetJob(void* arg) {
    (void)arg;
    auto& channel = framework::message::MessageChannel::Instance();
    // 清空顺序：NVS（用户配置/凭证）→ littlefs（用户数据分区）；系统分区零触碰。
    esp_err_t err = framework::storage::Storage::nvs().EraseAll();
    if (err == ESP_OK) {
        err = framework::storage::Storage::Format();
    }
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "恢复出厂清空失败：%s", esp_err_to_name(err));
        channel.Send("factory_reset_result", app::BuildFactoryResetResult(false, "erase"));
        return;
    }
    ESP_LOGI(kTag, "恢复出厂完成，重启进入配网");
    esp_restart();
}
