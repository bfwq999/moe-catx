#ifndef FRAMEWORK_EVENT_EVENT_BUS_H_
#define FRAMEWORK_EVENT_EVENT_BUS_H_

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include <esp_err.h>
#include "event_base.h"
#include "event_types.h"

namespace framework {

// 事件订阅者（REQ-14②）：同一事件的**每个**订阅者各收到一次回调与一份载荷拷贝。
// 回调在总线实现的分发上下文中**串行**执行（EspEventBus 为事件循环专属 task），
// 约定：回调不得阻塞、不得长耗时（会拖住该 bus 上的其它订阅者）。
class Subscriber {
public:
    virtual ~Subscriber() = default;
    // payload 仅在本次回调期间有效；类型由 (base, id) 唯一确定。
    virtual void OnEvent(esp_event_base_t base, int32_t id, const void* payload) = 0;
};

// 事件总线抽象（REQ-14）：设备与业务只依赖本抽象，不依赖具体平台机制。
// 两个实现：
//   - EspEventBus（esp_event_bus.h）：ESP-IDF esp_event 实现 —— **进程内默认且唯一**（REQ-30）
//   - ImmediateBus（immediate_bus.h）：纯标准库同步实现（可直接实例化的独立实现，供测试用）
class EventBus {
public:
    // 全局唯一总线（REQ-30①②）：进程内只应存在一条总线，首次取用时惰性创建默认实现
    // （定义见 event/event_bus.cc）。返回**抽象类型**引用 ——
    // 设备投递（Device::Emit）、状态机订阅与广播、装配方订阅一律经此取用，
    // 不再通过注入传递总线指针（REQ-30③）。
    static EventBus& Instance();

    virtual ~EventBus() = default;

    // 生产者侧：投递事件。实现须在内部**拷贝载荷**，调用方无需保证 payload 存活（REQ-14①）。
    // 非阻塞语义（REQ-14④）：队列满时返回 ESP_ERR_TIMEOUT / ESP_FAIL，不得阻塞生产者。
    virtual esp_err_t Post(esp_event_base_t base, int32_t id,
                           const void* payload = nullptr, size_t size = 0) = 0;

    // 消费者侧：订阅。id 传 kAnyEventId 表示订阅该 base 的**全部**事件（REQ-14③）。
    virtual esp_err_t Subscribe(esp_event_base_t base, int32_t id, Subscriber* sub) = 0;
    virtual esp_err_t Unsubscribe(esp_event_base_t base, int32_t id, Subscriber* sub) = 0;

    // 中断 / 硬件回调安全投递（REQ-14⑤）。
    // 默认退回 Post（同步实现本就可在任意上下文调用）；EspEventBus 覆写为 ISR 专用路径。
    virtual esp_err_t PostFromIsr(esp_event_base_t base, int32_t id,
                                  const void* payload = nullptr, size_t size = 0) {
        return Post(base, id, payload, size);
    }
};

// 生产者侧类型安全封装：载荷必须是可平凡拷贝的 POD
// （多订阅者下按值拷贝，避免指针共享带来的生命周期无主，REQ-14②）。
template <typename T>
esp_err_t PostPayload(EventBus& bus, esp_event_base_t base, int32_t id, const T& payload) {
    static_assert(std::is_trivially_copyable<T>::value,
                  "event payload must be trivially copyable (multi-subscriber value semantics)");
    return bus.Post(base, id, &payload, sizeof(T));
}

// 消费者侧取载荷：类型由 (base, id) 约定（产生方定义；见各设备头内的载荷结构）。
template <typename T>
const T* PayloadAs(const void* payload) {
    return static_cast<const T*>(payload);
}

}  // namespace framework

#endif  // FRAMEWORK_EVENT_EVENT_BUS_H_
