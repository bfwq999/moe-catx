#ifndef FRAMEWORK_EVENT_EVENT_BASES_H_
#define FRAMEWORK_EVENT_EVENT_BASES_H_

#include "esp_event_base.h"

// 设备事件 base 的**统一发牌处**（REQ-14③）。
//
// esp_event 的事件标识为 base + id 两级：base 表达「来源 / 域」，id 表达 base 内的具体事件。
// 框架在此一次性声明全部**设备**事件 base（每台产事件的设备一个）；
// 各设备基类只在自己的 base 内定义事件 id（从 0 起），不自行发明 base。
//
// 定义（ESP_EVENT_DEFINE_BASE）在 event/event_bases.cc —— esp_event_base_t 是
// `const char*` 且**按指针比较**，故 base 必须全局唯一，不能各编译单元各写一份。
//
// 应用**服务**事件 base（kAppEventBase）由**主工程**声明与定义（OTA / 绑定 / 云端会话 /
// 音乐 / 睡觉等应用语义不进框架）；板级**输入**归一后的语义事件归设备域（`Board::EventId`），
// 不占应用 base（REQ-31②④）。
//
// 系统/启动域（kSystemEventBase，framework 自身启动流程产生的信号，非设备硬件事实、非应用服务）
// 的事件 id 见 event/include/system_event.h。
//
// 框架级**服务**事件 base（kProvisionEventBase）由**框架**声明与定义（REQ-47）：配网服务已上提
// 为框架能力（`components/framework/provision/`），其服务语义事件随承载者同域；事件 id 见
// event/include/provision_event.h。其余应用服务语义仍归主工程 kAppEventBase。
namespace framework {

ESP_EVENT_DECLARE_BASE(kBoardEventBase);    // D0 主板（板级输入语义事件 / 设备级故障，REQ-31）
ESP_EVENT_DECLARE_BASE(kWakeEventBase);     // D11 唤醒检测（只报「检测到唤醒词」这一硬件事实）
ESP_EVENT_DECLARE_BASE(kImuEventBase);      // D2 IMU
ESP_EVENT_DECLARE_BASE(kPmuEventBase);      // D3 电源管理
ESP_EVENT_DECLARE_BASE(kNetworkEventBase);  // D6 网络模组
ESP_EVENT_DECLARE_BASE(kRtcEventBase);      // D7 RTC / 定时
ESP_EVENT_DECLARE_BASE(kSystemEventBase);   // 系统/启动域（自检完成等，framework 启动流程）
ESP_EVENT_DECLARE_BASE(kProvisionEventBase);  // 框架级服务域（配网服务语义，REQ-47）

}  // namespace framework

#endif  // FRAMEWORK_EVENT_EVENT_BASES_H_
