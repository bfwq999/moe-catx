// 共享下载 worker 实现（2026-11-21 内存治理）。
//
// 四个低频下载模块（sleep_theme_dl / wake_model_dl / xiaozhi_upd / ota）合并为单一
// 20KB 片内静态栈 worker + 作业队列。懒加载：首次 Submit 才预留栈+建任务，避免开机
// 抢占 esp_wifi_init 的片内连续块（曾致 WiFi ESP_ERR_NO_MEM 真机复盘）。
//
// 统一栈 20KB 是四个作业的共同安全值；所有作业读 flash（littlefs/NVS），栈锁片内、
// 不回退 PSRAM（回退会踩 esp_task_stack_is_sane_cache_disabled 断言）。
//
// 延迟投递用 esp_timer 一次性定时器：回调在 esp_timer 任务上下文把作业重新入队，
// 不占 worker——OTA 退避重试借此立即归还 worker，避免饿死其他三个下载。

#include "shared_download.h"

#include <new>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

namespace app {
namespace {

constexpr const char* kTag = "SharedDl";
constexpr uint32_t kStackBytes = 20480;        // 统一 20KB 片内静态栈（四个作业共同安全值）
constexpr UBaseType_t kPriority = 5;           // 与四个原下载任务同优先级
constexpr uint8_t kQueueLength = 8;            // 作业队列深度（四模块各一作业仍有余量）

// 作业结构：函数指针 + 上下文。队列里按值传递。
struct Job {
    SharedDownloadService::JobFn fn;
    void* ctx;
};

}  // namespace

SharedDownloadService& SharedDownloadService::Instance() {
    static SharedDownloadService instance;
    return instance;
}

esp_err_t SharedDownloadService::Init() {
    if (queue_ != nullptr) return ESP_OK;
    queue_ = xQueueCreate(kQueueLength, sizeof(Job));
    if (queue_ == nullptr) {
        ESP_LOGE(kTag, "作业队列创建失败（深度 %u，作业 %uB）",
                 static_cast<unsigned>(kQueueLength), static_cast<unsigned>(sizeof(Job)));
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t SharedDownloadService::EnsureWorker() {
    if (worker_ != nullptr) return ESP_OK;
    // 统一预留池：20KB 片内静态栈 + TCB（懒加载，首次 Submit 触发）。
    framework::task::TaskSpec spec{"shared_download", kStackBytes, kPriority, -1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    reservation_ = framework::task::ReserveInternalStack("shared_download", kStackBytes);
    if (!reservation_.valid()) {
        ESP_LOGE(kTag, "共享下载 worker 栈预留失败（需 %uB 片内连续块）",
                 static_cast<unsigned>(kStackBytes));
        return ESP_FAIL;
    }
    worker_ = framework::task::LaunchReserved(spec, reservation_, WorkerEntry, this);
    if (worker_ == nullptr) {
        ESP_LOGE(kTag, "共享下载 worker 创建失败，释放预留块");
        framework::task::ReleaseStaticStackReservation(reservation_);
        return ESP_FAIL;
    }
    ESP_LOGI(kTag, "共享下载 worker 就绪（懒加载片内静态栈 %uB，队列深度 %u）",
             static_cast<unsigned>(kStackBytes), static_cast<unsigned>(kQueueLength));
    return ESP_OK;
}

void SharedDownloadService::WorkerEntry(void* arg) {
    auto* self = static_cast<SharedDownloadService*>(arg);
    for (;;) {
        Job job{};
        if (xQueueReceive(self->queue_, &job, portMAX_DELAY) != pdTRUE) continue;
        if (job.fn == nullptr) continue;
        job.fn(job.ctx);
    }
}

esp_err_t SharedDownloadService::Submit(JobFn fn, void* ctx) {
    if (fn == nullptr) return ESP_ERR_INVALID_ARG;
    esp_err_t err = Init();
    if (err != ESP_OK) return err;
    err = EnsureWorker();
    if (err != ESP_OK) return err;

    Job job{fn, ctx};
    if (xQueueSend(queue_, &job, 0) != pdTRUE) {
        ESP_LOGW(kTag, "作业队列满（%u），丢弃本次投递", static_cast<unsigned>(PendingCount()));
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t SharedDownloadService::SubmitUrgent(JobFn fn, void* ctx) {
    if (fn == nullptr) return ESP_ERR_INVALID_ARG;
    esp_err_t err = Init();
    if (err != ESP_OK) return err;
    err = EnsureWorker();
    if (err != ESP_OK) return err;

    Job job{fn, ctx};
    // 前插队首：闹钟 / 提醒到点作业排在待执行下载作业之前。
    // 已在执行的作业无法抢占，仍须等其归还 worker（见头文件接口注释）。
    if (xQueueSendToFront(queue_, &job, 0) != pdTRUE) {
        ESP_LOGW(kTag, "作业队列满（%u），丢弃本次前插投递", static_cast<unsigned>(PendingCount()));
        return ESP_FAIL;
    }
    return ESP_OK;
}

void SharedDownloadService::DelayedCallback(void* arg) {
    auto* dj = static_cast<DelayedJob*>(arg);
    if (dj == nullptr) return;
    // 回调在 esp_timer 任务上下文：直接 Submit（xQueueSend，非 ISR 上下文）。
    SharedDownloadService::Instance().Submit(dj->fn, dj->ctx);
    if (dj->timer != nullptr) {
        esp_timer_delete(static_cast<esp_timer_handle_t>(dj->timer));
    }
    heap_caps_free(dj);
}

esp_err_t SharedDownloadService::SubmitDelayed(uint32_t delay_ms, JobFn fn, void* ctx) {
    if (fn == nullptr || delay_ms == 0) return ESP_ERR_INVALID_ARG;
    esp_err_t err = Init();
    if (err != ESP_OK) return err;

    auto* dj = static_cast<DelayedJob*>(heap_caps_malloc(sizeof(DelayedJob),
                                                          MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (dj == nullptr) {
        ESP_LOGE(kTag, "延迟作业上下文分配失败");
        return ESP_ERR_NO_MEM;
    }
    dj->fn = fn;
    dj->ctx = ctx;
    dj->timer = nullptr;

    esp_timer_create_args_t args{};
    args.callback = &DelayedCallback;
    args.arg = dj;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "shared_dl_delay";
    esp_timer_handle_t timer = nullptr;
    err = esp_timer_create(&args, &timer);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_timer 创建失败: %s", esp_err_to_name(err));
        heap_caps_free(dj);
        return err;
    }
    dj->timer = timer;
    err = esp_timer_start_once(timer, static_cast<uint64_t>(delay_ms) * 1000);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "esp_timer 启动失败: %s", esp_err_to_name(err));
        esp_timer_delete(timer);
        heap_caps_free(dj);
        return err;
    }
    return ESP_OK;
}

size_t SharedDownloadService::PendingCount() const {
    return queue_ != nullptr ? uxQueueMessagesWaiting(queue_) : 0;
}

}  // namespace app
