#pragma once

#include <esp_err.h>

#include <string>

// 20261202_device-info-align 第二轮（ota F-7）：固件升级本体（官方 esp_https_ota）。
namespace app {

class FirmwareUpgrade {
public:
    // 下载 → 校验 → 写 OTA 分区；成功后 esp_restart（调用点此前已回报 success 帧）。
    // 失败返回错误码并保持当前固件运行（调用点回报 failed）。
    static esp_err_t Upgrade(const std::string& url);
};

}  // namespace app
