#ifndef FRAMEWORK_EVENT_SYSTEM_EVENT_H_
#define FRAMEWORK_EVENT_SYSTEM_EVENT_H_

#include "event_bases.h"   // framework::kSystemEventBase（启动域 base）

namespace framework {

// 系统/启动域事件 id（kSystemEventBase 内从 0 起）。
//
// 该域表达「framework 自身启动流程」产生的信号 —— 既非设备硬件事实（设备域各自 base），
// 也非应用**服务**语义（OTA / 配网 / 云端会话 / 音乐 … → 主工程 kAppEventBase，REQ-31④）。
// 由 framework::App::Init() 在板级与各子设备加载完成后广播，驱动主状态机退出 kBooting。
enum class SystemEventId : int32_t {
    kBootComplete = 0,   // 板级(D0)与各子设备(D1–D10)加载完成（等价 device-lifecycle-sequence.md
                         // 的 EV_SELFTEST_OK）。framework::StateMachine::NextState 据
                         // framework::Provision 的设备开通事实分支到 Running / Binding /
                         // Provisioning（判定在 framework 内，REQ-40）；事件恒发。
};

}  // namespace framework

#endif  // FRAMEWORK_EVENT_SYSTEM_EVENT_H_
