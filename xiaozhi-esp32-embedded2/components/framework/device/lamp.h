#ifndef FRAMEWORK_DEVICE_LAMP_H_
#define FRAMEWORK_DEVICE_LAMP_H_

#include <cstdint>

#include "device/device_base.h"

namespace framework {

// D10 灯具 / 台灯（device-state-machine.md §13）。
// 执行 / 致动器：由应用 / MCP 工具驱动开关，**不产主线事件**（独立于状态指示灯 D8）。
class LampDevice : public Device {
public:
    virtual void SetOn(bool on) { (void)on; }

    // RGB 颜色下发（20261106_split-device-settings 批 B3 / DEC-4）：板级无关声明，带默认实现
    // 返回 false ＝ 不支持 —— 无灯板（如 QEMU / 未覆写板）自然降级、零分支，调用方按不支持处理。
    // 板级覆写真实驱动（如 board_moe 的 WS2812 led_strip 封装），只执行不决策；返回 true ＝ 已下发。
    virtual bool SetRgb(int32_t r, int32_t g, int32_t b) {
        (void)r;
        (void)g;
        (void)b;
        return false;
    }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_LAMP_H_
