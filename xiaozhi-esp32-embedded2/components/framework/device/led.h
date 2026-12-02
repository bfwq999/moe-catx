#ifndef FRAMEWORK_DEVICE_LED_H_
#define FRAMEWORK_DEVICE_LED_H_

#include "device/device_base.h"

namespace framework {

// D8 状态指示灯 LED（device-state-machine.md §13）。
// 渲染消费者：状态栏 / 充电 / 低电量指示（叠加渲染），**不产主线事件**。
class LedDevice : public Device {
public:
    enum class State : uint8_t {
        kOff = 0,
        kIdle,
        kCharging,
        kLowPower,
        kError,
    };

    virtual void SetState(State state) { (void)state; }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_LED_H_
