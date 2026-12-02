#ifndef MAIN_SOUND_VOLUME_INCLUDE_SOUND_VOLUME_H_
#define MAIN_SOUND_VOLUME_INCLUDE_SOUND_VOLUME_H_

#include <cstdint>

// 声音大小（20261106_split-device-settings 批 1）：作为独立聚合根，
// 沿用既有持久化键 `volume` 与既有 CodecDevice 设备侧状态，不新建第二份状态、不做数据迁移。
// 本模块只提供零 ESP / 零 FreeRTOS 依赖的纯逻辑（取值校验、夹紧、启动恢复回落），
// 以便 host 单测直接编译验证；真正的 NVS 读写仍由既有装配点经 framework::storage 门面调用。
namespace sound_volume {

// 既有持久化键（沿用既有 device.set_volume，零迁移）。
constexpr char kVolumeKey[] = "volume";

// 合法范围与默认值（沿用 CodecDevice::kDefaultVolume 口径，0–100，默认 60）。
constexpr int32_t kMinVolume = 0;
constexpr int32_t kMaxVolume = 100;
constexpr int32_t kDefaultVolume = 60;

// 接口层取值校验：仅 [0,100] 整型合法；越界 / 非数值一律拒绝（不写键）。
bool IsValidVolume(int32_t value);

// 夹紧到合法范围；返回实际生效值（写入回执语义）。
int32_t ClampVolume(int32_t value);

// 把外部输入解析为实际生效值；非法输入返回 false（接口层拒绝，不写键）。
bool ApplyVolumeInput(int32_t raw, int32_t* out_actual);

// 启动恢复解析：键缺失或非法时回落默认 60；返回是否取到了有效存储值。
bool ResolveStoredVolume(int32_t stored, bool has_value, int32_t* out_actual);

}  // namespace sound_volume

#endif  // MAIN_SOUND_VOLUME_INCLUDE_SOUND_VOLUME_H_
