#ifndef FRAMEWORK_EVENT_EVENT_BASE_H_
#define FRAMEWORK_EVENT_EVENT_BASE_H_

// 事件 base 类型（REQ-14③）：直接复用 IDF esp_event 的 esp_event_base_t。
//
// 注意它是 `const char*` 且**按指针比较** → base 必须是全局唯一常量：
//   - 设备 base 由框架统一发牌（event_bases.h 声明 + event_bases.cc 定义）；
//   - 应用 base 由主工程声明与定义（main/include/app_events.h + main/app_events.cc）。
#include "esp_event_base.h"

#endif  // FRAMEWORK_EVENT_EVENT_BASE_H_
