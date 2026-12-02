#ifndef MAIN_SCREEN_BRIGHTNESS_INCLUDE_SCREEN_BRIGHTNESS_FEATURE_H_
#define MAIN_SCREEN_BRIGHTNESS_INCLUDE_SCREEN_BRIGHTNESS_FEATURE_H_

#include <functional>
#include "screen_brightness.h"   // BrightnessSetting / kBrightnessKey / IsValidBrightness

namespace framework {
class DisplayDevice;   // 前向声明：仅用指针，避免头文件拉入框架设备实现
}

namespace screen_brightness {

// 主应用功能模块（20261108 纠正分层）：屏幕亮度作为一个 **main-app 功能**，自行注册 MCP 工具
// （device.set_brightness / device.get_brightness）、经 framework::storage 做 NVS 持久化，
// 并在写入 / 开机恢复后真调硬件背光（AC-5 / AC-5a~5c，按板分别生效）。
// 纯逻辑状态对象 BrightnessSetting 仍在本命名空间、与板级 / MCP 无关，供 host 单测复用；
// 本类才承载 ESP / 板级 / MCP 依赖，故单独成文件，不污染纯逻辑模块的可测性。
class Feature {
public:
    using DisplayGetter = std::function<framework::DisplayDevice*()>;

    // getter 惰性取板级显示设备（板级未就绪 ⇒ 返回 nullptr，降级不阻断）。
    explicit Feature(DisplayGetter getter) : display_getter_(std::move(getter)) {}

    // 注册本功能的 MCP 工具（由应用装配点调用一次）。
    void RegisterMcpTools();

    // 开机恢复：读 NVS 并应用数值 + 硬件生效（与数值恢复一致）；幂等、失败不阻断。
    void Restore();

    const BrightnessSetting& setting() const { return setting_; }

private:
    // 把当前数值真调到硬件背光（AC-5 升级条件；虚拟板为像素增益仿真，BrightnessIsReal()=false）。
    // 板级未就绪 ⇒ 惰性空操作；失败仅日志、不阻断数值链路（日志由板级子类各自承担）。
    void ApplyToHardware(int32_t value);

    BrightnessSetting setting_;
    DisplayGetter display_getter_;
    bool restored_ = false;   // 开机恢复幂等守卫
};

}  // namespace screen_brightness

#endif  // MAIN_SCREEN_BRIGHTNESS_INCLUDE_SCREEN_BRIGHTNESS_FEATURE_H_
