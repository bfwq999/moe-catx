#ifndef FRAMEWORK_DEVICE_NETWORK_QUALITY_H_
#define FRAMEWORK_DEVICE_NETWORK_QUALITY_H_

// 弱网（链路质量）判定口径 —— 板级无关的**纯逻辑**（零 ESP 依赖，可 host 单测）。
//
// 背景（对应老工程 xiaozhi-esp32-embedded 的处置经验）：
//   设备「已连上 WiFi、但信号不好」时，TCP 收包靠重传兜，响应时延被显著拉长
//   （老工程实测：OTA 取址在弱信号下需要更长超时 + 退避重试才能拿到地址）。
//   若沿用固定短超时，会把「链路慢」误判成「服务不可达」，表现为反复快速失败、
//   设备迟迟进不了可用态。本头给出统一口径：**按当前 AP 信号强度分档放宽请求超时**。
//
// RSSI 口径（dBm，负值越大越强）：
//   >= -65  强；-65 ~ -75 中；< -75 弱（沿用老工程显示口径的 -65 / -75 两档阈值）。
//   未知（板级未提供信号强度，如以太网 / QEMU 板）按基础超时处理，不放宽。

namespace framework {

// 弱信号阈值（dBm）：RSSI 低于此值视为链路质量差，需要放宽超时。
inline constexpr int kWeakSignalRssiDbm = -75;

// RSSI 未知标记（板级未提供信号强度 / 未连接时的返回值）。
inline constexpr int kRssiUnknown = 0;

// 是否弱信号：RSSI 未知（0）不判为弱（按基础超时处理，避免误放宽）。
inline bool IsWeakSignal(int rssi) {
    return rssi != kRssiUnknown && rssi <= kWeakSignalRssiDbm;
}

// 按信号强度分档选择请求超时（毫秒）：
//   弱信号 → weak_timeout_ms；其余（含未知）→ base_timeout_ms。
inline int ResolveRequestTimeoutMs(int base_timeout_ms, int weak_timeout_ms, int rssi) {
    return IsWeakSignal(rssi) ? weak_timeout_ms : base_timeout_ms;
}

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_NETWORK_QUALITY_H_
