#pragma once

#include <esp_err.h>

#include "app.h"  // framework::App

// 20261202_device-info-align 第二轮（device-reset）：恢复出厂命令处理。
class ResetService {
public:
    // 订阅 factory_reset 命令（回报先行 + 投递 worker 执行清空/重启）。
    esp_err_t Start(framework::App* app);

    // 执行编排（供 worker 调用；不在 WS 回调内阻塞）。
    static void ResetJob(void* arg);

private:
    framework::App* app_ = nullptr;
};
