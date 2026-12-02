#ifndef FRAMEWORK_DEVICE_RTC_H_
#define FRAMEWORK_DEVICE_RTC_H_

#include "device/device_base.h"
#include "event_bases.h"

namespace framework {

// D7 RTC / esp_timer（含 sleep_timer / power_save_timer）（device-state-machine.md §13）。
// 事件（**硬件事实**）：kClock（RTC 到点）、kTimeout（软件定时器溢出）。
// 事件由本设备在定时器回调中**自产自发**（见 protected EmitXxx）。
class RtcDevice : public Device {
public:
    // 事件 id（本设备 base = kRtcEventBase，base 内从 0 起）
    enum EventId {
        kClock = 0,  // RTC 到点（闹钟 / 绑定码过期 / 周期 tick）（无载荷）
        kTimeout,    // 超时到点（载荷 = TimeoutInfo）
    };

    // kTimeout 事件载荷：携带超时时长与作用域，订阅者无需回源查询（REQ-14①）。
    struct TimeoutInfo {
        uint32_t ms = 0;     // 超时毫秒
        uint8_t scope = 0;   // 挂载作用域（取值由应用层定义）
    };

    esp_event_base_t Base() const override { return kRtcEventBase; }

    virtual bool SetAlarm(int64_t at_ms) {
        (void)at_ms;
        return false;
    }
    virtual int64_t NowMs() { return 0; }

protected:
    // 定时器 / RTC 溢出回调内部调用。
    esp_err_t EmitClock() { return Emit(kClock); }
    esp_err_t EmitTimeout(const TimeoutInfo& info) { return Emit(kTimeout, info); }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_RTC_H_
