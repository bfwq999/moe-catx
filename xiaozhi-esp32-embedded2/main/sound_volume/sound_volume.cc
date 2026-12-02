#include "sound_volume.h"

namespace sound_volume {

bool IsValidVolume(int32_t value) {
    return value >= kMinVolume && value <= kMaxVolume;
}

int32_t ClampVolume(int32_t value) {
    if (value < kMinVolume) return kMinVolume;
    if (value > kMaxVolume) return kMaxVolume;
    return value;
}

bool ApplyVolumeInput(int32_t raw, int32_t* out_actual) {
    if (out_actual == nullptr) return false;
    if (!IsValidVolume(raw)) return false;
    *out_actual = raw;
    return true;
}

bool ResolveStoredVolume(int32_t stored, bool has_value, int32_t* out_actual) {
    if (out_actual == nullptr) return false;
    if (has_value && IsValidVolume(stored)) {
        *out_actual = stored;
        return true;
    }
    *out_actual = kDefaultVolume;
    return false;
}

}  // namespace sound_volume
