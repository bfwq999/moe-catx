#ifndef FRAMEWORK_EVENT_ESP_EVENT_BUS_H_
#define FRAMEWORK_EVENT_ESP_EVENT_BUS_H_

// ESP-IDF 事件总线实现（REQ-14）：直接复用 IDF 内置的 esp_event 组件，
// 不自行实现队列与分发循环（含 QEMU 虚拟板在内的所有目标都是 ESP-IDF 构建）。

#include <cstddef>
#include <cstdint>

#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "event_bus.h"

namespace framework {

// 基于 esp_event 的事件总线（REQ-14①②④⑤）：
//   - Post        → esp_event_post_to（**库内部拷贝载荷**，调用方无需保证 payload 存活）
//   - Subscribe   → esp_event_handler_instance_register_with（同一事件注册多个 handler = 多订阅者）
//   - PostFromIsr → esp_event_isr_post_to（中断安全；注意 ISR 载荷上限 4 字节）
//   - loop 带专属 task → 订阅回调**串行**执行（订阅者之间无并发，无需自行加锁）
class EspEventBus : public EventBus {
public:
    static constexpr size_t kMaxSubscriptions = 32;

    // queue_size：事件队列深度（队列满则 Post 返回 ESP_ERR_TIMEOUT，见 REQ-14④）；
    // task_name 传 nullptr 表示不建专属 task，需自行调用 esp_event_loop_run() 驱动。
    // task_core_id：事件循环 task 的绑定核；默认 tskNO_AFFINITY = 不绑定。
    //   注意：**必须使用 tskNO_AFFINITY 而非字面量 -1** —— 本工程用非 SMP 内核
    //   （CONFIG_FREERTOS_SMP 未启用），其 tskNO_AFFINITY 为 0x7FFFFFFF；-1 只是
    //   FreeRTOS-SMP 的取值，会被 xTaskCreatePinnedToCore 的核心号校验断言判为非法
    //   （taskVALID_CORE_ID 失败）而 abort。
    explicit EspEventBus(int32_t queue_size = 32, const char* task_name = "fw_evt",
                         uint32_t task_priority = 5, uint32_t task_stack_size = 16384,
                         int32_t task_core_id = tskNO_AFFINITY);
    ~EspEventBus() override;

    EspEventBus(const EspEventBus&) = delete;
    EspEventBus& operator=(const EspEventBus&) = delete;

    esp_err_t Post(esp_event_base_t base, int32_t id,
                   const void* payload = nullptr, size_t size = 0) override;

    esp_err_t PostFromIsr(esp_event_base_t base, int32_t id,
                          const void* payload = nullptr, size_t size = 0) override;

    esp_err_t Subscribe(esp_event_base_t base, int32_t id, Subscriber* sub) override;
    esp_err_t Unsubscribe(esp_event_base_t base, int32_t id, Subscriber* sub) override;

    bool IsReady() const { return created_; }
    esp_event_loop_handle_t loop() const { return loop_; }

private:
    // esp_event handler 适配：以 event_handler_arg 承载 Subscriber*。
    // 注意：esp_event 的 handler 签名**不含 event_data_size** → 载荷类型只能由 (base, id) 约定。
    static void Thunk(void* arg, esp_event_base_t base, int32_t id, void* data);

    struct Subscription {
        esp_event_base_t base;
        int32_t id;
        Subscriber* sub;
        esp_event_handler_instance_t instance;
    };

    esp_event_loop_handle_t loop_ = nullptr;
    bool created_ = false;
    Subscription subs_[kMaxSubscriptions] = {};
    size_t count_ = 0;
};

}  // namespace framework

#endif  // FRAMEWORK_EVENT_ESP_EVENT_BUS_H_
