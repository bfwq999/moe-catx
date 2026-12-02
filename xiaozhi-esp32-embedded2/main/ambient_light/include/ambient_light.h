#ifndef MAIN_AMBIENT_LIGHT_INCLUDE_AMBIENT_LIGHT_H_
#define MAIN_AMBIENT_LIGHT_INCLUDE_AMBIENT_LIGHT_H_

#include <cstdint>

// 氛围灯（20261106_split-device-settings 批 1）：独立聚合根，三分量专属键
// `ambient_light_r` / `ambient_light_g` / `ambient_light_b`，与声音大小 / 屏幕亮度各自独立、
// 不进任何统一设置对象。分量整体性基线：一次写入的三个分量整组成功或整组失败，
// 禁止半写入与跨次拼接。零 ESP 依赖，host 测试与生产装配复用同一份代码。
// 硬件生效口径：板级 RGB 颜色下发本期不做（AC-5 部分不做），数值链路不因硬件能力缺失失败或阻断。
namespace ambient_light {

// 本组件专属持久化键（三个，互不与其他数值共用）。
constexpr char kAmbientLightRKey[] = "ambient_light_r";
constexpr char kAmbientLightGKey[] = "ambient_light_g";
constexpr char kAmbientLightBKey[] = "ambient_light_b";

// 合法范围与默认值（冻结口径：三分量各 0–255，默认 (0,0,0)）。
constexpr int32_t kMinComponent = 0;
constexpr int32_t kMaxComponent = 255;

// 接口层分量校验：仅 [0,255] 整型合法；越界 / 非数值一律拒绝。
bool IsValidComponent(int32_t value);

// 完整三元组（一次写入的原子单元，不出现跨次拼接）。
struct Rgb {
    int32_t r = 0;
    int32_t g = 0;
    int32_t b = 0;
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
};

// 设备侧氛围灯状态对象（本组件唯一状态；两入口共用同一份）。
class AmbientLightSetting {
public:
    Rgb value() const { return value_; }
    // 当前值是否为「从未写入 / 键缺失回落」的默认值（读取回执须显式标注）。
    bool is_default() const { return default_used_; }

    // 三分量整组校验 + 提交：任一分量越界 / 非法 ⇒ 整组拒绝且旧三元组不变；成功整体更新。
    bool Apply(int32_t r, int32_t g, int32_t b);

    // 整组启动恢复：任一键缺失或非法 ⇒ 整组回落默认 (0,0,0)，不做部分恢复（防跨次拼接）。
    // stored / has 按下标 0=r 1=g 2=b。
    void Restore(const int32_t stored[3], const bool has[3]);

private:
    Rgb value_{};
    bool default_used_ = true;
};

// 经类型化键值存储整组写三个分量键（esp_err 语义：0 成功 / 非 0 失败）。
// 任一键写失败 ⇒ 逐键 best-effort 补偿回滚已写键为旧值，整组不生效（AC-3①）。
// 生产传 framework::storage::NvsBackend&，host 集成测试传同语义替身——同一份代码两条缝。
// 返回 true = 三键全部落盘成功。
template <typename Backend>
bool WriteRgbGroup(Backend& nvs, const Rgb& v) {
    const char* keys[3] = {kAmbientLightRKey, kAmbientLightGKey, kAmbientLightBKey};
    const int32_t newv[3] = {v.r, v.g, v.b};
    int32_t old[3] = {0, 0, 0};   // 旧键缺失时以默认 0 作补偿基线
    for (int i = 0; i < 3; ++i) {
        (void)nvs.template GetInt<int32_t>(keys[i], &old[i]);
    }
    int done = 0;
    for (int i = 0; i < 3; ++i) {
        if (nvs.template SetInt<int32_t>(keys[i], newv[i]) != 0) {
            for (int j = 0; j < done; ++j) {
                (void)nvs.template SetInt<int32_t>(keys[j], old[j]);   // 补偿回滚
            }
            return false;
        }
        ++done;
    }
    return true;
}

}  // namespace ambient_light

#endif  // MAIN_AMBIENT_LIGHT_INCLUDE_AMBIENT_LIGHT_H_
