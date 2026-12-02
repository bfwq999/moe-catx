#ifndef FRAMEWORK_EVENT_IMMEDIATE_BUS_H_
#define FRAMEWORK_EVENT_IMMEDIATE_BUS_H_

#include <cstddef>
#include <cstdint>

#include "event_bus.h"

#include "esp_log.h"
#include "event_names.h"

namespace framework {

// 同步事件总线（REQ-14②）：Post 时**遍历全部匹配订阅者**并同步逐个回调。
//
// 用途：单元测试与「不需要事件循环 task」的场景（正常运行时用 EspEventBus）。
// 语义说明：多订阅者各自收到同一份只读载荷视图，互不影响（某一订阅者不会"消费掉"事件）；
//          载荷由调用方在 Post 期间持有（esp_event 实现则由库内部拷贝）。
class ImmediateBus : public EventBus {
public:
    static constexpr size_t kMaxSubscribers = 16;

    esp_err_t Post(esp_event_base_t base, int32_t id,
                   const void* payload = nullptr, size_t size = 0) override {
        (void)size;  // 同步实现无需 size（载荷视图直接转发）
        // 诊断埋点（仅打印，不改行为/契约）：Debug 级打印每一次事件投递的真实事件名。
        // 默认日志级别为 Info 时不可见；需 Debug 级（menuconfig 调日志级别或 esp_log_level_set）才显示。
        ESP_LOGD("evt", "投递事件 %s size=%u", EventName(base, id), static_cast<unsigned>(size));
        for (size_t i = 0; i < count_; ++i) {
            const Entry& e = entries_[i];
            if (!Matches(e, base, id)) continue;
            e.sub->OnEvent(base, id, payload);  // 每个匹配订阅者各回调一次
        }
        return ESP_OK;
    }

    esp_err_t Subscribe(esp_event_base_t base, int32_t id, Subscriber* sub) override {
        if (sub == nullptr || count_ >= kMaxSubscribers) return ESP_FAIL;
        entries_[count_++] = Entry{base, id, sub};
        return ESP_OK;
    }

    esp_err_t Unsubscribe(esp_event_base_t base, int32_t id, Subscriber* sub) override {
        for (size_t i = 0; i < count_; ++i) {
            if (entries_[i].sub == sub && Matches(entries_[i], base, id)) {
                entries_[i] = entries_[--count_];
                return ESP_OK;
            }
        }
        return ESP_FAIL;
    }

private:
    struct Entry {
        esp_event_base_t base;
        int32_t id;
        Subscriber* sub;
    };

    // 订阅匹配：精确 (base, id)，或订阅方以 kAnyEventId 通配该 base 的全部事件。
    static bool Matches(const Entry& e, esp_event_base_t base, int32_t id) {
        return e.base == base && (e.id == kAnyEventId || e.id == id);
    }

    Entry entries_[kMaxSubscribers] = {};
    size_t count_ = 0;
};

}  // namespace framework

#endif  // FRAMEWORK_EVENT_IMMEDIATE_BUS_H_
