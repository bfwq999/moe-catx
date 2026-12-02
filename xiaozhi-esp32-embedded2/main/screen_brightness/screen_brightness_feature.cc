#include "screen_brightness_feature.h"

#include <string>

#include "device/display.h"   // framework::DisplayDevice（完整定义，调 SetBrightness）
#include "mcp_server.h"       // framework::mcp::McpServer（固件侧 MCP Server）
#include "storage.h"          // framework::storage::Storage（NVS 持久化）

namespace screen_brightness {

void Feature::ApplyToHardware(int32_t value) {
    framework::DisplayDevice* disp = display_getter_ ? display_getter_() : nullptr;
    if (disp == nullptr) return;   // 板级未就绪/无显示 ⇒ 不阻断（DEC-6 降级）
    disp->SetBrightness(value);     // 失败仅日志、不阻断数值链路（板级子类各自承担日志）
}

void Feature::Restore() {
    if (restored_) return;
    restored_ = true;
    auto& nvs = framework::storage::Storage::nvs();
    int32_t saved = 0;
    const bool has = nvs.GetInt<int32_t>(kBrightnessKey, &saved) == ESP_OK;
    setting_.Restore(saved, has);          // 键缺失/非法 ⇒ 回落默认 100
    ApplyToHardware(setting_.value());     // 硬件生效与数值恢复一致
}

void Feature::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    using framework::mcp::Property;
    using framework::mcp::PropertyList;

    // 设置亮度（0–100）：越界/非法拒绝且原值不变；落盘成功后真调硬件（AC-5 / AC-5a~5c）。
    mcp.AddTool(
        "device.set_brightness",
        "设置设备屏幕亮度（0-100 整数）；越界或非法值将被拒绝且原值不变，重启后保留；返回设置后的实际亮度值",
        PropertyList({Property("brightness", framework::mcp::kPropertyTypeInteger)}),
        [this](const PropertyList& p) -> framework::mcp::ReturnValue {
            const int32_t raw = p["brightness"].value<int>();
            if (!IsValidBrightness(raw)) {
                return std::string("非法亮度值（须为 0-100 整数），原亮度保持");
            }
            // 先落盘成功再提交状态：存储写失败 ⇒ 旧值不变且可观察一次失败（AC-3①）。
            if (framework::storage::Storage::nvs().SetInt<int32_t>(kBrightnessKey, raw) != ESP_OK) {
                return std::string("亮度持久化失败，原亮度保持");
            }
            setting_.Apply(raw);
            ApplyToHardware(raw);
            return setting_.value();
        });

    // 读取亮度真值（20261106_split-device-settings）；从未写入时返回默认值 100 并标注 default。
    mcp.AddTool(
        "device.get_brightness",
        "获取设备屏幕亮度当前真值（0-100）；从未写入时返回默认值 100 并标注 default",
        PropertyList(),
        [this](const PropertyList& p) -> framework::mcp::ReturnValue {
            (void)p;
            Restore();   // 幂等：仅首次真正读 NVS + 应用硬件
            return std::to_string(setting_.value()) +
                   (setting_.is_default() ? " (default)" : "");
        });
}

}  // namespace screen_brightness
