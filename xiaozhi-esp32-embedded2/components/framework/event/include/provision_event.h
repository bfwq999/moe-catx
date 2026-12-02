#ifndef FRAMEWORK_EVENT_PROVISION_EVENT_H_
#define FRAMEWORK_EVENT_PROVISION_EVENT_H_

#include <cstdint>

#include "event_bases.h"   // framework::kProvisionEventBase（框架级服务域 base）

namespace framework {

// 配网服务事件域 id（kProvisionEventBase 内从 0 起，REQ-47）。
//
// 该域表达**框架级配网服务**的服务语义出口事件：配网服务已上提为框架能力
// （`components/framework/provision/`），其出口事件随承载者同域（不落主工程应用事件域）。
// 其余应用服务语义（OTA / 绑定 / 云端会话 / 音乐 / 睡觉 …）仍归主工程 `kAppEventBase`。
//
// 由 `framework::ProvisionService` 在「配置页提交凭据」的判定后产生；主轴状态机
// （应用侧覆写的 `NextState`）据此闭合并 / 离开配网停留态。
enum class ProvisionEventId : int32_t {
    kProvisionOk = 0,   // 配网成功：WiFi 凭据已写入（A2 出口）
    kProvisionFail,     // 配网失败：停留 A2 重试
};

// 事件名（日志 / 调试用）：`'kProvisionEventBase::' + id 名`；未知 id 回落 "Unknown"。
// 头内 inline，避免为一次名字映射新增实现文件（`EventName()` 另在 event_names.cc 登记）。
inline const char* ToString(ProvisionEventId id) {
    switch (id) {
        case ProvisionEventId::kProvisionOk:   return "kProvisionEventBase::kProvisionOk";
        case ProvisionEventId::kProvisionFail: return "kProvisionEventBase::kProvisionFail";
        default:                               return "kProvisionEventBase::Unknown";
    }
}

}  // namespace framework

#endif  // FRAMEWORK_EVENT_PROVISION_EVENT_H_
