#ifndef FRAMEWORK_DEVICE_IMU_H_
#define FRAMEWORK_DEVICE_IMU_H_

#include "device/device_base.h"
#include "event_bases.h"

namespace framework {

// D2 IMU / 加速度计（device-state-machine.md §13）。
// 事件：kShake —— **硬件事实**（设备发生摇晃）。是否为 UI overlay / 是否参与状态迁移，
// 由订阅方（应用 / UI / 状态机）自行决定，设备不预设语义。
// 事件由本设备在运动检测回调中**自产自发**（见 protected EmitShake）。
class ImuDevice : public Device {
public:
    // 事件 id（本设备 base = kImuEventBase，base 内从 0 起）
    enum EventId {
        kShake = 0,  // 摇晃（无载荷）
    };

    esp_event_base_t Base() const override { return kImuEventBase; }

    virtual bool IsShaking() { return false; }

protected:
    // 运动检测回调内部调用。
    esp_err_t EmitShake() { return Emit(kShake); }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_IMU_H_
