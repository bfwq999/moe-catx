// ESP-IDF 事件总线实现（REQ-14）：基于 IDF 内置 esp_event。

#include "esp_event_bus.h"

#include "esp_log.h"
#include "event_names.h"
#include "task_launcher.h"  // 统一任务创建门面：esp_event loop 由 IDF 内部创建，仅登记进总账（F-9/AC-75）

namespace framework {

EspEventBus::EspEventBus(int32_t queue_size, const char* task_name,
                         uint32_t task_priority, uint32_t task_stack_size,
                         int32_t task_core_id) {
    esp_event_loop_args_t args = {};
    args.queue_size = queue_size;
    args.task_name = task_name;
    args.task_priority = task_priority;
    args.task_stack_size = task_stack_size;
    args.task_core_id = task_core_id;
    created_ = (esp_event_loop_create(&args, &loop_) == ESP_OK);
    if (created_) {
        // esp_event loop 任务由 IDF 内部创建（不经 Launch），其栈值登记进统一总账以保持
        // 栈预算完整（AC-75）；无句柄、监控不采样其高水位（系统宿主任务）。
        framework::task::TaskSpec evt_spec{task_name, task_stack_size,
                                           static_cast<UBaseType_t>(task_priority),
                                           static_cast<BaseType_t>(task_core_id),
                                           framework::task::TaskDomain::kInternalFirst,
                                           framework::task::TaskCriticality::kStartupCritical};
        framework::task::RegisterTask(evt_spec);
    }
}

EspEventBus::~EspEventBus() {
    if (created_ && loop_ != nullptr) {
        // 先注销本总线注册的全部 handler，再删除 loop（避免实例化残留引用已析构的订阅者）。
        for (size_t i = 0; i < count_; ++i) {
            esp_event_handler_instance_unregister_with(loop_, subs_[i].base, subs_[i].id,
                                                       subs_[i].instance);
        }
        count_ = 0;
        esp_event_loop_delete(loop_);
        loop_ = nullptr;
        created_ = false;
    }
}

esp_err_t EspEventBus::Post(esp_event_base_t base, int32_t id,
                            const void* payload, size_t size) {
    // 诊断埋点（仅打印，不改任何行为/契约）：Debug 级打印每一次事件投递的真实事件名。
    // 默认日志级别为 Info 时不可见；需 Debug 级（menuconfig 调日志级别或 esp_log_level_set）才显示。
    ESP_LOGD("evt", "投递事件 %s size=%u", EventName(base, id), static_cast<unsigned>(size));
    if (!created_) return ESP_FAIL;
    // ticks_to_wait = 0：**非阻塞**投递（REQ-14④）。
    // 队列满时返回 ESP_ERR_TIMEOUT，生产者（尤其设备回调）绝不能被订阅者拖住。
    return esp_event_post_to(loop_, base, id, payload, size, /*ticks_to_wait=*/0);
}

esp_err_t EspEventBus::PostFromIsr(esp_event_base_t base, int32_t id,
                                   const void* payload, size_t size) {
    if (!created_) return ESP_FAIL;
#if CONFIG_ESP_EVENT_POST_FROM_ISR
    BaseType_t task_unblocked = pdFALSE;
    // 注意：ISR 路径的 event_data_size 上限为 4 字节（IDF 约束）。
    return esp_event_isr_post_to(loop_, base, id, payload, size, &task_unblocked);
#else
    // 未启用 ISR 投递支持时退化为普通投递（调用方不应在中断上下文中使用）。
    return Post(base, id, payload, size);
#endif
}

esp_err_t EspEventBus::Subscribe(esp_event_base_t base, int32_t id, Subscriber* sub) {
    if (!created_ || sub == nullptr) return ESP_FAIL;
    if (count_ >= kMaxSubscriptions) return ESP_FAIL;

    esp_event_handler_instance_t instance = nullptr;
    // 同一事件可注册多个 handler → 多订阅者各自收到（REQ-14②）；
    // 以 Subscriber* 作为 event_handler_arg，由 Thunk 还原强类型回调。
    const esp_err_t err = esp_event_handler_instance_register_with(
        loop_, base, id, &EspEventBus::Thunk, sub, &instance);
    if (err != ESP_OK) return err;

    subs_[count_++] = Subscription{base, id, sub, instance};
    return ESP_OK;
}

esp_err_t EspEventBus::Unsubscribe(esp_event_base_t base, int32_t id, Subscriber* sub) {
    for (size_t i = 0; i < count_; ++i) {
        if (subs_[i].sub == sub && subs_[i].base == base && subs_[i].id == id) {
            esp_event_handler_instance_unregister_with(loop_, base, id, subs_[i].instance);
            subs_[i] = subs_[--count_];
            return ESP_OK;
        }
    }
    return ESP_FAIL;
}

void EspEventBus::Thunk(void* arg, esp_event_base_t base, int32_t id, void* data) {
    auto* sub = static_cast<Subscriber*>(arg);
    if (sub != nullptr) {
        // data 由 esp_event 持有（本次分发期间有效），载荷类型由 (base, id) 约定。
        sub->OnEvent(base, id, data);
    }
}

}  // namespace framework
