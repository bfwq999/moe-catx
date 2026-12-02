#ifndef _ESP_TCP_H_
#define _ESP_TCP_H_

#include "tcp.h"

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>
#include <mutex>

#define ESP_TCP_EVENT_RECEIVE_TASK_EXIT 1
// 被动断连路径下，接收任务回飞 disconnect_callback_ 后置位，使主动 Disconnect() 的等待方
// 能确认「回调生命周期已结束」，从而安全析构上层 HttpClient（2026-11-02 use-after-free 修复）。
#define ESP_TCP_EVENT_DISCONNECT_CB_DONE 2

class EspTcp : public Tcp {
public:
    EspTcp();
    ~EspTcp();

    NetworkResult<> Connect(const std::string& host, int port) override;
    void Disconnect() override;
    int Send(const std::string& data) override;

    // 接收任务栈落域声明（默认 true = 保守锁片内）：见 tcp.h 同名方法注释。
    void SetReceiveStackTouchFlash(bool touch_flash) override {
        receive_stack_touch_flash_ = touch_flash;
    }

private:
    int tcp_fd_ = -1;
    EventGroupHandle_t event_group_ = nullptr;
    TaskHandle_t receive_task_handle_ = nullptr;
    // 接收任务的流回调是否会同步读 flash（Connect 时据此决定栈落片内 / PSRAM）。
    bool receive_stack_touch_flash_ = true;

    // 断连回调生命周期保护（2026-11-02 use-after-free 修复）：
    // disconnect_callback_ 由上层 HttpClient 以 [this] 捕获注册，EspTcp 可能在 HttpClient
    // 析构后仍经接收任务回飞该回调 → 踩坏 HttpClient 的 mutex_。callback_mutex_ 保证回调
    // 恰好一次取出/清空且不并发重入；disconnecting_ 保证 fd 关闭与回调触发只由一个调用方
    // 执行，其余等待方仅阻塞等待 EXIT|CB_DONE。
    std::mutex callback_mutex_;
    bool disconnecting_ = false;

    void ReceiveTask();
    // 内部断开处理函数
    // wait_for_task: 是否等待接收任务退出（主动断开为true，被动断开为false）
    void DoDisconnect(bool wait_for_task);
};

#endif // _ESP_TCP_H_