#ifndef FRAMEWORK_EVENT_EVENT_NAMES_H_
#define FRAMEWORK_EVENT_EVENT_NAMES_H_

#include "event_base.h"

namespace framework {

// 事件命名（调试/日志用）：把 (base, id) 解析为可读的「真实事件名」。
//   - 已知框架 base（系统/板级/PMU/网络/IMU/RTC/状态变化）解析为
//     "Base::EventName" 形式（如 kSystemEventBase::kBootComplete）；
//   - 应用 base 或未知 id 回落为 "base(id=N)"（base 本身即真实字符串，
//     故仍能看到真实来源域）。
// 仅用于日志可读性，不引入额外运行时依赖。
const char* EventName(esp_event_base_t base, int32_t id);

}  // namespace framework

#endif  // FRAMEWORK_EVENT_EVENT_NAMES_H_
