#ifndef FRAMEWORK_DEVICE_TOUCH_H_
#define FRAMEWORK_DEVICE_TOUCH_H_

#include "device/device_base.h"

namespace framework {

// D1 触摸 / 触控屏（device-state-machine.md §13）。
// 触控是**物理信号**：板级把触摸手势在**板级实现内部**归一为语义事件（`Board::EventId`，
// 如熄屏态触摸 → `kScreenToggle`）后直接广播（REQ-31②③）；
// 本设备不定义事件、不感知状态（REQ-15①）。
class TouchDevice : public Device {
public:
    // 读取当前触摸点；返回值表示本次是否有有效触摸。
    virtual bool ReadTouch(int* x, int* y) {
        (void)x;
        (void)y;
        return false;
    }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_TOUCH_H_
