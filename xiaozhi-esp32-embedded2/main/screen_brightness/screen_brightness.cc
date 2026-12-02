#include "screen_brightness.h"

namespace screen_brightness {

bool IsValidBrightness(int32_t value) {
    return value >= kMinBrightness && value <= kMaxBrightness;
}

bool BrightnessSetting::Apply(int32_t raw) {
    if (!IsValidBrightness(raw)) return false;   // 拒绝且旧值不变（AC-1①）
    value_ = raw;
    default_used_ = false;
    return true;
}

void BrightnessSetting::Restore(int32_t stored, bool has_value) {
    if (has_value && IsValidBrightness(stored)) {
        value_ = stored;
        default_used_ = false;
        return;
    }
    value_ = kDefaultBrightness;   // 键缺失 / 非法 → 回落默认（AC-2① / AC-3③）
    default_used_ = true;
}

}  // namespace screen_brightness
