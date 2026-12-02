#ifndef FRAMEWORK_EVENT_EVENT_TYPES_H_
#define FRAMEWORK_EVENT_EVENT_TYPES_H_

#include <cstddef>
#include <cstdint>

#include "event_base.h"

namespace framework {

// 事件视图（REQ-14①）：订阅者回调收到的三元组。
//
// - `base` + `id` 为事件的**两级标识**（取代原「单一 16 位 id 空间」）：
//   base 表达来源 / 域（设备域各设备一个 base，应用域一个 base），id 在 base 内从 0 起。
// - `payload` 指向总线实现持有的**载荷拷贝**，仅在本次回调期间有效；
//   其具体类型由 `(base, id)` 唯一确定（载荷类型在产生方设备头内定义）。
//   载荷必须是可平凡拷贝的 POD（多订阅者值语义，见 event_bus.h 的 PostPayload）。
struct EventView {
    esp_event_base_t base = nullptr;
    int32_t id = 0;
    const void* payload = nullptr;
};

// 「全部事件」通配 id（对齐 ESP_EVENT_ANY_ID）：
// Subscribe(base, kAnyEventId, sub) 表示订阅该 base 下的全部事件（REQ-14③）。
constexpr int32_t kAnyEventId = -1;

// 「全部域」通配 base（对齐 ESP_EVENT_ANY_BASE，REQ-30④）：
// Subscribe(kAnyEventBase, kAnyEventId, sub) 表示订阅**所有域的全部事件**。
// 状态机借此一次注册即可覆盖设备域与应用域，无需枚举各设备 base、也无需知道应用 base 符号。
constexpr esp_event_base_t kAnyEventBase = nullptr;

// 设备事件 base 见 event_bases.h（框架统一发牌）。
// 应用事件 base 见主工程 main/include/app_events.h（框架不定义应用事件语义）。

}  // namespace framework

#endif  // FRAMEWORK_EVENT_EVENT_TYPES_H_
