#ifndef APP_STATE_WIFI_STATE_H_
#define APP_STATE_WIFI_STATE_H_

#include <cstdint>

namespace framework {

// W 轴（WiFi 链路）设备事实（device-state-machine.md §2.3.1）。
// 生产者：网络模组（D6，硬件回调 → kNetworkUp / kNetworkDown），属设备信息。
//
// 归属（REQ-24）：框架状态层只保留这组**设备信息**（W 轴真源）。云端链路（C 轴）与
// W/C 双轴派生出的总状态属**云端会话管理**（应用服务模块，非硬件设备，见原始需求 §13
// 边界表），已迁至主工程应用侧状态目录（`main/state/`，其声明头落 `main/state/include/`）。
//
// 命名（REQ-29）：本文件只承载 W 轴，故按职责域命名为 `wifi_state` —— `net` 一词在框架侧
// 已无对应语义（网络轴整体属应用侧）。
enum class WifiState : uint8_t {
    kWifiDown = 0,       // W0 未连接
    kWifiConnecting,     // W1 连接中
    kWifiUp,             // W2 已关联且拿到 IP
};

const char* ToString(WifiState s);

}  // namespace framework

#endif  // APP_STATE_WIFI_STATE_H_
