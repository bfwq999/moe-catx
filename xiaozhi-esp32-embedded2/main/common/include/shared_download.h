#ifndef APP_COMMON_SHARED_DOWNLOAD_H_
#define APP_COMMON_SHARED_DOWNLOAD_H_

#include <cstddef>
#include <cstdint>

#include "esp_err.h"
#include "task_launcher.h"  // framework::task::StaticStackReservation（片内静态预留）

namespace app {

// 共享下载 worker（2026-11-21 内存治理：四个低频下载任务合并）：
//
// 背景：sleep_theme_dl / wake_model_dl / xiaozhi_upd / ota 四个下载模块此前各持一个
// 常驻/预留任务（16~20KB 片内栈，合计 ~72KB）。它们互斥（不会同时下载）、且都读 flash
// （栈必须片内）。合并为单一共享 worker 后仅一块 20KB 片内栈，省 ~52KB 片内 DRAM，
// 并消除「不同大小块 → 外部碎片」。
//
// 生命周期：懒加载——首次 Submit 时才预留栈 + 建任务（刻意不在开机装配期预留，
// 避免抢在 esp_wifi_init 之前吃掉 WiFi RX buffer 所需片内连续块 → ESP_ERR_NO_MEM）。
// worker 常驻等待作业，队列串行执行，天然互斥。
//
// 统一栈 20KB（片内静态、不回退 PSRAM）：所有下载作业的共同安全值；读 flash 的
// 回调链（littlefs / NVS / 关 cache）在 worker 上下文同步执行，栈锁片内。
class SharedDownloadService {
public:
    static SharedDownloadService& Instance();

    // 作业签名：fn(ctx)。各模块保留自己的私有状态，ctx 传对象/上下文指针。
    using JobFn = void (*)(void*);

    // 初始化队列（幂等，可在装配期调用；不预留栈、不建任务）。也可省略——Submit 会兜底。
    esp_err_t Init();

    // 投递作业（非阻塞，入队尾）。首次调用懒加载预留 20KB 片内栈 + 建 worker。
    // 队列满或资源失败返回 ESP_FAIL，调用方负责降级。
    esp_err_t Submit(JobFn fn, void* ctx);

    // 前插投递（非阻塞，入队首）：供闹钟 / 提醒到点这类实时性作业插到等待队列最前，
    // 缩短被长下载作业（OTA 取址 ≤20s / 主题下载 ≤60s）排队拖延的时间。
    // 注意：已在执行的作业不可抢占，仍须等其归还 worker；队列满返回 ESP_FAIL，
    // 调用方须自行处理失败（闹钟本地响铃降级；提醒按 interval 网格下轮兜底）。
    esp_err_t SubmitUrgent(JobFn fn, void* ctx);

    // 延迟投递：delay_ms 后由 esp_timer 回调入队（不占 worker）。供 OTA 退避重试：
    // 作业内只需计算下次退避并 SubmitDelayed，立即归还 worker，避免长期霸占导致其他
    // 三个下载饿死。定时器为一次性、回调后自删，ctx 由作业结构体持有。
    esp_err_t SubmitDelayed(uint32_t delay_ms, JobFn fn, void* ctx);

    // 诊断：当前排队作业数、worker 是否已创建。
    size_t PendingCount() const;
    bool WorkerStarted() const { return worker_ != nullptr; }

    SharedDownloadService(const SharedDownloadService&) = delete;
    SharedDownloadService& operator=(const SharedDownloadService&) = delete;

private:
    SharedDownloadService() = default;

    static void WorkerEntry(void* arg);
    esp_err_t EnsureWorker();
    // 延迟投递回调：把 saved job 重新入队并释放定时上下文。
    static void DelayedCallback(void* arg);

    // 延迟作业上下文（SubmitDelayed 堆分配，DelayedCallback 释放）。
    struct DelayedJob {
        JobFn fn;
        void* ctx;
        void* timer;  // esp_timer_handle_t（避免头依赖 esp_timer.h）
    };

    QueueHandle_t queue_ = nullptr;      // 作业队列（长度 8）
    TaskHandle_t worker_ = nullptr;      // 共享 worker 句柄
    framework::task::StaticStackReservation reservation_;  // 20KB 片内静态栈（懒加载）
};

}  // namespace app

#endif  // APP_COMMON_SHARED_DOWNLOAD_H_
