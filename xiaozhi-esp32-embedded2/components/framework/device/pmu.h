#ifndef FRAMEWORK_DEVICE_PMU_H_
#define FRAMEWORK_DEVICE_PMU_H_

#include "device/device_base.h"
#include "event_bases.h"

namespace framework {

// D3 电源管理（PMU / PMIC）（device-state-machine.md §13）。
// 事件（均为**硬件事实**）：kChargerIn / kChargerOut（充电器插拔）、kBatt（电量采样）。
// 事件由本设备在中断 / 采样回调中**自产自发**（见 protected EmitXxx）。
class PmuDevice : public Device {
public:
    // 事件 id（本设备 base = kPmuEventBase，base 内从 0 起）
    enum EventId {
        kChargerIn = 0,  // 充电器插入（无载荷）
        kChargerOut,     // 充电器拔出（无载荷）
        kBatt,           // 电量采样（载荷 = BatteryInfo）
    };

    // kBatt 事件载荷：随事件传递，订阅者无需回源查询 PMU 状态（REQ-14①）。
    struct BatteryInfo {
        uint8_t soc = 0;        // 电量百分比 0..100
        uint16_t mv = 0;        // 电池电压（毫伏），0 表示本次未采集
        bool charging = false;  // 采样时刻是否在充电
    };

    esp_event_base_t Base() const override { return kPmuEventBase; }

    virtual bool IsCharging() { return false; }
    virtual uint8_t GetSoc() { return 0; }

protected:
    // 充电器在位中断 / 电量采样回调内部调用。
    // 注意：中断路径投递受 ISR 载荷上限（4 字节）约束——kBatt 的完整载荷应由
    // 采样任务（而非 ISR）投递；ISR 内只置标志，由任务补投。
    esp_err_t EmitChargerIn() { return Emit(kChargerIn); }
    esp_err_t EmitChargerOut() { return Emit(kChargerOut); }
    esp_err_t EmitBatt(const BatteryInfo& info) { return Emit(kBatt, info); }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_PMU_H_
