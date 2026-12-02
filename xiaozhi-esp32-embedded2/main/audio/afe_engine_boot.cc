// AFE 引擎片内栈同步装配载体实现（见 afe_engine_boot.h 说明）。

#include "afe_engine_boot.h"

#include <freertos/semphr.h>

#include "esp_log.h"

namespace app {
namespace {

constexpr const char* kTag = "afe.boot";

// 载体任务上下文（置于调用方任务栈上，give→take 顺序保证先于返回失效）。
struct AfeBootCtx {
    AfeAudioEngine* engine;
    AfeEngineBootParams params;
    SemaphoreHandle_t done;
    bool ok;
};

// 栈 8KB：对齐 moe_wake 实证的 WakeNet create 口径（vadnet/wakenet 模型更小）。
constexpr uint32_t kBootTaskStackBytes = 8192;
constexpr UBaseType_t kBootTaskPrio = 4;

void AfeBootTaskEntry(void* arg) {
    auto* ctx = static_cast<AfeBootCtx*>(arg);
    ctx->ok = ctx->engine->Init(ctx->params.channels, ctx->params.has_reference,
                                ctx->params.frame_duration_ms, ctx->params.enable_wakenet);
    xSemaphoreGive(ctx->done);
    vTaskDelete(nullptr);  // xTaskCreate 直建（未注册 TaskMon），自删安全
}

}  // namespace

bool AfeEngineBootSync(AfeAudioEngine* engine, const AfeEngineBootParams& params,
                       uint32_t timeout_ms) {
    if (engine == nullptr) {
        return false;
    }
    AfeBootCtx ctx{engine, params, nullptr, false};
    ctx.done = xSemaphoreCreateBinary();
    if (ctx.done == nullptr) {
        ESP_LOGW(kTag, "装配信号量创建失败");
        return false;
    }
    if (xTaskCreate(AfeBootTaskEntry, "afe_boot", kBootTaskStackBytes, &ctx, kBootTaskPrio,
                    nullptr) != pdPASS) {
        // 片内连续块不足：不回退 PSRAM（红线），由调用方本轮降级、后续重试。
        ESP_LOGW(kTag, "afe_boot 片内栈任务创建失败（本轮降级）");
        vSemaphoreDelete(ctx.done);
        return false;
    }
    const bool finished = xSemaphoreTake(ctx.done, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
    vSemaphoreDelete(ctx.done);
    if (!finished) {
        // 超时：engine->Init 可能仍在载体任务里跑（等待其自然退出后自删），结果作废。
        ESP_LOGW(kTag, "引擎装配超时（%ums）", static_cast<unsigned>(timeout_ms));
        return false;
    }
    return ctx.ok;
}

}  // namespace app
