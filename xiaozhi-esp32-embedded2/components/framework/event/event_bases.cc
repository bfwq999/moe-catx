#include "event_bases.h"

namespace framework {

// 设备事件 base 的**唯一定义处**（REQ-14③）。
//
// 统一在框架内 DEFINE 的理由：
//   1) esp_event_base_t 按**指针**比较，base 必须是全局唯一常量地址；
//   2) 「有哪些设备域」在框架侧一眼可见（发牌），各设备只在自己的 base 内定义事件 id；
//   3) 业务 / 板级不得自造同义 base 变量，避免出现两个"同名不同址"的 base。
ESP_EVENT_DEFINE_BASE(kBoardEventBase);
// D11 唤醒检测设备域：只承载「检测到唤醒词」这一硬件事实（业务语义在应用层）。
ESP_EVENT_DEFINE_BASE(kWakeEventBase);
ESP_EVENT_DEFINE_BASE(kImuEventBase);
ESP_EVENT_DEFINE_BASE(kPmuEventBase);
ESP_EVENT_DEFINE_BASE(kNetworkEventBase);
ESP_EVENT_DEFINE_BASE(kRtcEventBase);
ESP_EVENT_DEFINE_BASE(kSystemEventBase);
// 框架级服务域（配网服务语义，REQ-47）：配网服务已上提框架，其出口事件随承载者同域。
ESP_EVENT_DEFINE_BASE(kProvisionEventBase);

}  // namespace framework
