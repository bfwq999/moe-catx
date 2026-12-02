#include "ambient_light.h"

namespace ambient_light {

bool IsValidComponent(int32_t value) {
    return value >= kMinComponent && value <= kMaxComponent;
}

bool AmbientLightSetting::Apply(int32_t r, int32_t g, int32_t b) {
    if (!IsValidComponent(r) || !IsValidComponent(g) || !IsValidComponent(b)) {
        return false;   // 任一分量越界 ⇒ 整组拒绝且旧三元组不变（AC-1①）
    }
    value_ = Rgb{r, g, b};
    default_used_ = false;
    return true;
}

void AmbientLightSetting::Restore(const int32_t stored[3], const bool has[3]) {
    for (int i = 0; i < 3; ++i) {
        if (!has[i] || !IsValidComponent(stored[i])) {
            value_ = Rgb{};          // 任一键缺失 / 非法 ⇒ 整组回落默认，不部分恢复（AC-2① / AC-3③）
            default_used_ = true;
            return;
        }
    }
    value_ = Rgb{stored[0], stored[1], stored[2]};
    default_used_ = false;
}

}  // namespace ambient_light
