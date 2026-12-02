#ifndef _ESP_SSL_H_
#define _ESP_SSL_H_

#include "tcp.h"
#include <esp_tls.h>

#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/task.h>

#define ESP_SSL_EVENT_RECEIVE_TASK_EXIT 1

class EspSsl : public Tcp {
public:
    EspSsl();
    ~EspSsl();

    NetworkResult<> Connect(const std::string& host, int port) override;
    void Disconnect() override;
    int Send(const std::string& data) override;

    // 接收任务栈落域声明（默认 true = 保守锁片内）：见 tcp.h 同名方法注释。
    void SetReceiveStackTouchFlash(bool touch_flash) override {
        receive_stack_touch_flash_ = touch_flash;
    }

private:
    esp_tls_t* tls_client_ = nullptr;
    EventGroupHandle_t event_group_ = nullptr;
    TaskHandle_t receive_task_handle_ = nullptr;
    // 接收任务的流回调是否会同步读 flash（Connect 时据此决定栈落片内 / PSRAM）。
    bool receive_stack_touch_flash_ = true;

    void ReceiveTask();
};

#endif // _ESP_SSL_H_