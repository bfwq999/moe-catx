// 事件命名（调试/日志用，REQ-14① 可观测性）：把 (base, id) 解析为真实事件名。
//
// 各 base 的 id 语义由对应设备/系统头定义（device/*.h、system_event.h、state_change.h），
// 本文件仅作「日志可读性」映射，不引入任何运行时行为或契约依赖。
// 未知 base / 未知 id 回落为 "base(id=N)"，base 本身即 esp_event_base_t 字符串，
// 故应用域事件也能显示真实来源（如 kAppEventBase(id=5)）。

#include "event_names.h"

#include <cstdio>

#include "event_bases.h"    // 各设备 base 符号（指针比较）
#include "system_event.h"   // SystemEventId（kSystemEventBase 内 id）
#include "provision_event.h"  // ProvisionEventId（kProvisionEventBase 内 id，REQ-47）
#include "state_change.h"   // StateChangeId（kStateEventBase 内 id）
#include "device/board.h"    // Board::EventId
#include "device/wake.h"     // WakeDevice::EventId（D11 唤醒检测域）
#include "device/pmu.h"      // PmuDevice::EventId
#include "device/network.h"  // NetworkDevice::EventId
#include "device/imu.h"      // ImuDevice::EventId
#include "device/rtc.h"      // RtcDevice::EventId

namespace framework {

namespace {

// 未知 base / 未知 id 复用的静态缓冲：日志场景为事件循环 task 内串行调用，
// 结果取用后立即消费，不跨调用存活，故单缓冲足够。
char g_unknown_buf[64];

const char* UnknownName(esp_event_base_t base, int32_t id) {
    snprintf(g_unknown_buf, sizeof(g_unknown_buf), "%s(id=%ld)",
             base != nullptr ? base : "(null)", static_cast<long>(id));
    return g_unknown_buf;
}

}  // namespace

const char* EventName(esp_event_base_t base, int32_t id) {
    if (base == kSystemEventBase) {
        switch (static_cast<SystemEventId>(id)) {
            case SystemEventId::kBootComplete: return "kSystemEventBase::kBootComplete";
            default: return UnknownName(base, id);
        }
    }
    if (base == kProvisionEventBase) {   // 框架级服务域（配网服务语义，REQ-47）
        switch (static_cast<ProvisionEventId>(id)) {
            case ProvisionEventId::kProvisionOk:   return "kProvisionEventBase::kProvisionOk";
            case ProvisionEventId::kProvisionFail: return "kProvisionEventBase::kProvisionFail";
            default: return UnknownName(base, id);
        }
    }
    if (base == kBoardEventBase) {
        switch (id) {
            case static_cast<int32_t>(Board::EventId::kFault):        return "kBoardEventBase::kFault";
            case static_cast<int32_t>(Board::EventId::kVoiceListening): return "kBoardEventBase::kVoiceListening";
            case static_cast<int32_t>(Board::EventId::kScreenToggle):  return "kBoardEventBase::kScreenToggle";
            case static_cast<int32_t>(Board::EventId::kPowerOff):      return "kBoardEventBase::kPowerOff";
            case static_cast<int32_t>(Board::EventId::kFactoryReset):  return "kBoardEventBase::kFactoryReset";
            case static_cast<int32_t>(Board::EventId::kSkip):          return "kBoardEventBase::kSkip";
            case static_cast<int32_t>(Board::EventId::kConfirm):       return "kBoardEventBase::kConfirm";
            case static_cast<int32_t>(Board::EventId::kEnterProvision): return "kBoardEventBase::kEnterProvision";
            default: return UnknownName(base, id);
        }
    }
    if (base == kWakeEventBase) {   // D11 唤醒检测域（可观测性，唤醒链路日志判定依赖）
        switch (id) {
            case static_cast<int32_t>(WakeDevice::EventId::kWakeWordDetected):
                return "kWakeEventBase::kWakeWordDetected";
            default: return UnknownName(base, id);
        }
    }
    if (base == kPmuEventBase) {
        switch (id) {
            case static_cast<int32_t>(PmuDevice::EventId::kChargerIn):  return "kPmuEventBase::kChargerIn";
            case static_cast<int32_t>(PmuDevice::EventId::kChargerOut): return "kPmuEventBase::kChargerOut";
            case static_cast<int32_t>(PmuDevice::EventId::kBatt):       return "kPmuEventBase::kBatt";
            default: return UnknownName(base, id);
        }
    }
    if (base == kNetworkEventBase) {
        switch (id) {
            case static_cast<int32_t>(NetworkDevice::EventId::kNetworkUp):   return "kNetworkEventBase::kNetworkUp";
            case static_cast<int32_t>(NetworkDevice::EventId::kNetworkDown): return "kNetworkEventBase::kNetworkDown";
            default: return UnknownName(base, id);
        }
    }
    if (base == kImuEventBase) {
        switch (id) {
            case static_cast<int32_t>(ImuDevice::EventId::kShake): return "kImuEventBase::kShake";
            default: return UnknownName(base, id);
        }
    }
    if (base == kRtcEventBase) {
        switch (id) {
            case static_cast<int32_t>(RtcDevice::EventId::kClock):   return "kRtcEventBase::kClock";
            case static_cast<int32_t>(RtcDevice::EventId::kTimeout): return "kRtcEventBase::kTimeout";
            default: return UnknownName(base, id);
        }
    }
    if (base == kStateEventBase) {
        switch (static_cast<StateChangeId>(id)) {
            case StateChangeId::kMainStateChanged: return "kStateEventBase::kMainStateChanged";
            default: return UnknownName(base, id);
        }
    }
    // 应用 base 或未知 base：回落为 base(id=N)（base 字符串即真实来源域）。
    return UnknownName(base, id);
}

}  // namespace framework
