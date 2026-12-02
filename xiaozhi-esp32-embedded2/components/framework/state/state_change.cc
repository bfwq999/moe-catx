#include "state_change.h"

namespace framework {

// 状态变化事件 base 的**唯一定义处**（REQ-25①）。
// esp_event_base_t 按**指针**比较，故必须全局唯一，不能各编译单元各写一份
// （与设备域 base 同法，见 event/event_bases.cc）。
ESP_EVENT_DEFINE_BASE(kStateEventBase);

const char* ToString(StateChangeId id) {
    switch (id) {
        case kMainStateChanged: return "MainStateChanged";
        default: return "Unknown";
    }
}

}  // namespace framework
