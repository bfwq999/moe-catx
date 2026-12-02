#ifndef FRAMEWORK_WS_WS_CONFIG_H_
#define FRAMEWORK_WS_WS_CONFIG_H_

#include <string>

namespace framework {

// WebSocket 传输层配置（应用端经 Start(net, cfg) 注入，REQ-10/14）。
struct WebSocketConfig {
    std::string url;                  // 服务端地址（如 ws://host:port/path）
    std::string token;                // 鉴权 token（无空格前缀时自动补 "Bearer "）
    int version = 1;                  // 协议版本（Device-Id/Client-Id 头之外）
    // 心跳保活间隔（空闲超阈值发 Ping 控制帧）。
    // 2026-11-28 由 30s 收紧到 10s：死链发现窗口 = kDeadLinkMultiplier(3) × 本间隔，
    // 假连接（半开 TCP）下最坏 30s 自愈重连，原 90s 黑暗期内唤醒必 hello timeout。
    int keepalive_interval_ms = 10000;
    int reconnect_base_delay_ms = 1000;  // 重连退避基数
    int reconnect_max_delay_ms = 30000;  // 重连退避上限
};

}  // namespace framework

#endif  // FRAMEWORK_WS_WS_CONFIG_H_
