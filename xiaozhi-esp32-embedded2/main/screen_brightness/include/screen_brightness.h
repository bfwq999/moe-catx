#ifndef MAIN_SCREEN_BRIGHTNESS_INCLUDE_SCREEN_BRIGHTNESS_H_
#define MAIN_SCREEN_BRIGHTNESS_INCLUDE_SCREEN_BRIGHTNESS_H_

#include <cstdint>

// 屏幕亮度（20261106_split-device-settings 批 1）：独立聚合根，专属持久化键 `brightness`，
// 与声音大小 / 氛围灯各自独立、不进任何统一设置对象。
// 本模块只提供零 ESP / 零 FreeRTOS 依赖的设备侧状态对象与纯逻辑（校验、启动恢复回落），
// host 单测 / 集成测试与生产装配复用同一份代码；真正 NVS 读写由装配点经 framework::storage 门面调用。
// 硬件生效口径：板级百分比背光本期不做（AC-5 部分不做），数值链路不因硬件能力缺失失败或阻断。
namespace screen_brightness {

// 本组件专属持久化键（唯一，不与其他数值共用）。
// 真实链路 IT-9（20261102_moecat-ai 真实三端联调）缺陷回归：ESP-IDF NVS 键名上限 15 字符
// （NVS_KEY_NAME_MAX_SIZE-1），旧键 "screen_brightness"（17 字符）在真实 NVS 上写入必败
// （host 桩存储不校验键长，host 测试未拦截；QEMU 真实固件经真实 NVS 暴露："亮度持久化失败，原亮度保持"）；
// 改用 10 字符键 "brightness" 并静态断言防回归（证明旧实现为何错、新实现为何对）。
constexpr char kBrightnessKey[] = "brightness";
static_assert(sizeof(kBrightnessKey) - 1 <= 15, "NVS key must be <= 15 chars (NVS_KEY_NAME_MAX_SIZE - 1)");

// 合法范围与默认值（冻结口径：0–100，默认 100）。
constexpr int32_t kMinBrightness = 0;
constexpr int32_t kMaxBrightness = 100;
constexpr int32_t kDefaultBrightness = 100;

// 接口层取值校验：仅 [0,100] 整型合法；越界 / 非数值一律拒绝。
bool IsValidBrightness(int32_t value);

// 设备侧亮度状态对象（本组件唯一状态；两入口共用同一份，以最后一次成功写入为准）。
class BrightnessSetting {
public:
    int32_t value() const { return value_; }
    // 当前值是否为「从未写入 / 键缺失回落」的默认值（读取回执须显式标注，不以默认冒充真值）。
    bool is_default() const { return default_used_; }

    // 接口层校验 + 提交：越界 / 非法拒绝且旧值不变；成功更新为 raw 并返回 true。
    bool Apply(int32_t raw);

    // 启动恢复：键缺失或存储值非法 → 回落默认 100（AC-2① / AC-3③）；合法值原样恢复。
    void Restore(int32_t stored, bool has_value);

private:
    int32_t value_ = kDefaultBrightness;
    bool default_used_ = true;
};

}  // namespace screen_brightness

#endif  // MAIN_SCREEN_BRIGHTNESS_INCLUDE_SCREEN_BRIGHTNESS_H_
