// 常驻任务栈水位监控实现（F-9 / AC-77）。
#include "task_mon.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "task_launcher.h"  // Launch / RegisterExternalTasks / ForEachRegisteredTask

namespace framework {
namespace task {

namespace {
const char* kTag = "task_mon";

struct MonitorCtx {
    bool internal_alert_active = false;
    bool spiram_alert_active = false;
};

// 遍历回调：采样单个已注册任务的高水位标记（无句柄的外部/静态任务跳过）。
bool SampleTask(const RegistryEntry& e, void* ctx) {
    if (e.handle == nullptr) return true;  // 外部/静态任务不采样高水位（无句柄）
    const UBaseType_t hwm = uxTaskGetStackHighWaterMark(e.handle);
    ESP_LOGI(kTag, "task=%s hwm=%u words domain=%d", e.name,
             static_cast<unsigned>(hwm), static_cast<int>(e.domain));
    return true;
}

void MonitorLoop(void* arg) {
    MonitorCtx* ctx = static_cast<MonitorCtx*>(arg);
    const TickType_t period =
        pdMS_TO_TICKS(CONFIG_XZ_TASK_MON_PERIOD_MS > 0 ? CONFIG_XZ_TASK_MON_PERIOD_MS : 30000);
    for (;;) {
        vTaskDelay(period);

        // 已登记任务高水位标记
        ForEachRegisteredTask(&SampleTask, nullptr);

        // 片内堆水位
        const size_t internal_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        const size_t internal_largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
        const size_t internal_min = (internal_free < internal_largest) ? internal_free : internal_largest;
        if (internal_min < static_cast<size_t>(CONFIG_XZ_TASK_MON_INTERNAL_MIN_BYTES)) {
            if (!ctx->internal_alert_active) {
                ESP_LOGW(kTag,
                         "片内堆水位告警：free=%uB largest=%uB 低于阈值 %uB",
                         static_cast<unsigned>(internal_free),
                         static_cast<unsigned>(internal_largest),
                         static_cast<unsigned>(CONFIG_XZ_TASK_MON_INTERNAL_MIN_BYTES));
                ctx->internal_alert_active = true;
            }
        } else {
            ctx->internal_alert_active = false;
        }

        // PSRAM 堆水位（域不存在时 heap_caps 返回 0，自动失效不误报）
        const size_t spiram_total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
        if (spiram_total > 0) {
            const size_t spiram_free = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
            const size_t spiram_largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
            const size_t spiram_min = (spiram_free < spiram_largest) ? spiram_free : spiram_largest;
            if (spiram_min < static_cast<size_t>(CONFIG_XZ_TASK_MON_SPIRAM_MIN_BYTES)) {
                if (!ctx->spiram_alert_active) {
                    ESP_LOGW(kTag,
                             "PSRAM 堆水位告警：free=%uB largest=%uB 低于阈值 %uB",
                             static_cast<unsigned>(spiram_free),
                             static_cast<unsigned>(spiram_largest),
                             static_cast<unsigned>(CONFIG_XZ_TASK_MON_SPIRAM_MIN_BYTES));
                    ctx->spiram_alert_active = true;
                }
            } else {
                ctx->spiram_alert_active = false;
            }
        }
    }
}

}  // namespace

void StartTaskMonitor() {
#if CONFIG_XZ_TASK_MON_ENABLE
    RegisterExternalTasks();  // 第三方六任务登记进总账（仅一次）
    static MonitorCtx ctx;
    const framework::task::TaskSpec mon_spec{"task_mon", 3072, 1, -1, TaskDomain::kInternalFirst,
                            TaskCriticality::kOptional};
    if (!Launch(mon_spec, &MonitorLoop, &ctx)) {
        ESP_LOGE(kTag, "监控任务创建失败（片内堆不足），水位监控缺席");
    }
#else
    // 监控关闭：仍登记第三方任务供总账聚合（AC-78 不依赖监控开关）
    RegisterExternalTasks();
#endif
}

}  // namespace task
}  // namespace framework
