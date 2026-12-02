#ifndef FRAMEWORK_DEVICE_NETWORK_H_
#define FRAMEWORK_DEVICE_NETWORK_H_

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <esp_netif.h>

#include "device/device_base.h"
#include "device/network_quality.h"  // 弱网判定口径（RSSI 分档，纯逻辑）
#include "event_bases.h"
#include "provision.h"   // framework::Provision（凭据事实，REQ-45① RequiresProvisioning 默认口径）

// 底层网络接口（来自 78/esp-ml307：提供 CreateWebSocket / CreateTcp 等）。
// 全局命名空间（esp-ml307 在全局定义 NetworkInterface）；框架仅前置声明，
// 不引入 esp-ml307 头，保持板级无关（REQ-1）。
class NetworkInterface;

namespace framework {

// 扫描到的热点信息（wifi-provisioning REQ-13①）。
// 板级无关：只承载纯数据（std::string / int），**不暴露任何无线栈类型**，框架不引无线栈。
struct WifiApInfo {
    std::string ssid;    // 热点名（空串 = 隐藏热点）
    int rssi = 0;        // 信号强度（dBm，负值，越大越强）
    int authmode = 0;    // 加密模式（框架不解释语义，仅透传给配置页）
};

// D6 网络模组（WiFi / 以太网 / 4G / USB-RNDIS）（device-state-machine.md §13）。
// 事件（**硬件事实**）：kNetworkUp / kNetworkDown（统一网络链路事件；WiFi 场景即关联/断开）。
// 事件由本设备在硬件回调中**自产自发**（见 protected EmitXxx），不对外暴露事件构造入口。

// kNetworkDown 结构化载荷（wifi-provisioning 同源增量 REQ-21）：
// board 在硬件断开回调中填充，framework 配网服务据其决策「立即失败 / 有限重连」，
// 使连接失败判定上移 framework（REQ-20）、board 仅广播事件（不控制重连）。
enum class NetworkFailureKind : uint8_t {
    kUnknown = 0,    // 未知（以太网 / QEMU 断开、无 reason 时）
    kPassword,       // 密码错误（4WAY_HANDSHAKE_TIMEOUT / AUTH_FAIL）
    kAuth,           // 认证失败（AUTH_EXPIRE / ASSOC_NOT_AUTHED）
    kNoAp,           // 找不到该 WiFi
    kTimeout,        // 连接总超时（未拿到 IP）
    kTemporary,      // 信号丢失 / beacon timeout 等可重试断线
};

// kNetworkDown 载荷：原始 WiFi 原因码 + 板级分类（trivially copyable，供 PostPayload 按值拷贝）。
struct NetworkDownInfo {
    uint8_t wifi_reason = 0;                                // 原始 WiFi 断开原因码（仅 WiFi 板有效，其余为 0）
    NetworkFailureKind kind = NetworkFailureKind::kUnknown;  // 板级分类：确定性失败 / 临时断线
};

class NetworkDevice : public Device {
public:
    // 事件 id（本设备 base = kNetworkEventBase，base 内从 0 起）
    enum EventId {
        kNetworkUp = 0,  // 链路就绪（WiFi 获 IP / 以太网 / 4G / RNDIS）（无载荷）
        kNetworkDown,    // 链路断开（无载荷）
        kNetworkConnecting,  // 链路建立进行中（关联 / 鉴权 / 获 IP 前）（无载荷）
        kNetworkConnectFailed,  // 有凭证但连接失败（需回退配网）（无载荷，REQ-45③）
    };

    esp_event_base_t Base() const override { return kNetworkEventBase; }

    // 供渲染 / 状态派生读取当前链路事实。
    virtual bool IsUp() { return false; }

    // 查询语义：当前是否需进入配网（REQ-45①）。默认基于本地凭据取反；
    // 直连设备（以太网等）覆写为 false，表示已联网、无需配网凭证（如 QEMU 以太网）。
    virtual bool RequiresProvisioning() const {
        return !Provision::HasWifiCredential();
    }

    // 返回当前 IP（点分十进制字符串）。默认实现取默认 netif 的 IPv4 地址；
    // 未连接 / 无可用地址时返回空串。板级设备可覆写以返回更精确的地址。
    // 返回底层网络接口（可创建 WebSocket / TCP）；默认 nullptr —— 直连设备（以太网 /
    // 4G）在板级覆写返回具体实现。传输层服务经此取得 WebSocket 能力（REQ-1 / websocket2）。
    virtual ::NetworkInterface* GetNetworkInterface() { return nullptr; }

    virtual std::string GetIp() const {
        esp_netif_t* netif = esp_netif_get_default_netif();
        if (netif == nullptr) return {};
        esp_netif_ip_info_t ip{};
        if (esp_netif_get_ip_info(netif, &ip) != ESP_OK) return {};
        if (ip.ip.addr == 0) return {};
        char buf[16];
        // esp_ip4addr_ntoa 内部按网络字节序转点分十进制，避免手写位移的字节序错误
        // （原 (a>>24)&0xFF 取成最低字节，把 192.168.1.7 误打为 7.1.168.192）。
        if (esp_ip4addr_ntoa(&ip.ip, buf, sizeof(buf)) == nullptr) return {};
        return std::string(buf);
    }

    // —— 配网入口能力（wifi-provisioning REQ-2 / REQ-7）——
    // 与 RequiresProvisioning()「是否**需要**配网」职责分离：本组回答「是否**能够**配网」。
    // 基类默认「不支持」——以太网 / 4G 等直连设备无需改动，进入配网态时也不做无效动作；
    // 具备配网能力的设备（WiFi）在板级覆写。基类只声明、不引入任何无线栈依赖。
    virtual bool SupportsProvisioning() const { return false; }
    virtual esp_err_t StartConfigAp() { return ESP_ERR_NOT_SUPPORTED; }  // 开启配置热点
    virtual esp_err_t StopConfigAp() { return ESP_ERR_NOT_SUPPORTED; }   // 关闭配置热点
    virtual std::string GetApSsid() const { return {}; }                 // 热点名（未开启时为空）
    virtual std::string GetApWebUrl() const { return {}; }               // 配置页地址（未开启时为空）

    // 触发 WiFi 连接尝试（wifi-provisioning REQ-14）：配网保存凭据后由配网服务调用，
    // 真实 WiFi 设备起 STA 连接目标 AP；基类默认 ESP_ERR_NOT_SUPPORTED（直连设备零改动）；
    // 返回 ESP_OK = 已发起连接。
    virtual esp_err_t ConnectWifi() { return ESP_ERR_NOT_SUPPORTED; }

    // 最近一次连接失败的人类可读原因（wifi-provisioning REQ-15）：由板级从无线断开 reason
    // 映射后提供；默认空串 = 无失败信息。框架只透传、不解释无线语义（板级无关性不变）。
    virtual std::string GetLastConnectError() const { return {}; }

    // 当前无线链路的信号强度（RSSI，dBm，负值越大越强）。默认 kRssiUnknown（0）=
    // 未知 / 不适用（以太网 / 4G / QEMU 板等无无线链路者）。
    // 用途：弱信号时上层据此放宽请求超时（device/network_quality.h 口径），
    // 避免「链路慢」被误判成「服务不可达」。板级有 WiFi 时覆写。
    virtual int GetRssi() const { return framework::kRssiUnknown; }

    // —— 配网入口的「可选 WiFi 列表」能力（wifi-provisioning REQ-13①）——
    // 用途：配置页向用户呈现当前环境扫描到的热点，供其点选（仍可手动输入）。
    // 扫描当前环境 WiFi 列表，结果写入 out（先清空）。返回 ESP_OK = 扫描成功。
    // 基类默认「不支持」（以太网 / 4G 等直连设备零改动）：清空 out 并返回 ESP_ERR_NOT_SUPPORTED，
    // 配置页据此退化为纯手动输入（REQ-13③，不阻塞配网主链路）。
    virtual esp_err_t ScanWifiAps(std::vector<WifiApInfo>* out) {
        if (out != nullptr) out->clear();
        return ESP_ERR_NOT_SUPPORTED;
    }

    // —— 配网入口的「BLE 能力」（20261103_moe-bluetooth / REQ-BT-1）——
    // 与 SoftAP 配网（StartConfigAp）**并列**的可选传输方式：BLE 走标准 Espressif BluFi 协议，
    // 手机经 BLE 下发 WiFi 凭据（广播名 `Xiaozhi-Blufi`）。基类默认「不支持」——
    // 直连设备（以太网 / 4G / QEMU）零改动；具备 BLE 配网能力的板（如 board_moe）在板级覆写，
    // 复用同一凭据保存（Provision::SaveWifiCredential）与 ConnectWifi 出口。
    // 本组只声明接口、**不引入任何蓝牙依赖**，保持框架板级无关性（REQ-8）：蓝牙 GATT / 安全握手
    // 等全部细节封装在板级组件内，框架配网服务仅按能力开关并列启停。
    virtual bool SupportsBleProvisioning() const { return false; }
    virtual esp_err_t StartBleProvisioning() { return ESP_ERR_NOT_SUPPORTED; }  // 开启 BLE 配网广播
    virtual esp_err_t StopBleProvisioning() { return ESP_ERR_NOT_SUPPORTED; }   // 关闭 BLE 配网并回收

protected:
    // 硬件回调（关联成功 / 链路断开 / 链路建立中）内部调用：设备内部产事件并投递到总线。
    esp_err_t EmitNetworkUp() { return Emit(kNetworkUp); }
    esp_err_t EmitNetworkDown() { return Emit(kNetworkDown); }
    // 带结构化 reason 的链路断开广播（REQ-21）：board 在断开回调中填充 NetworkDownInfo。
    esp_err_t EmitNetworkDown(const NetworkDownInfo& info) { return Emit(kNetworkDown, info); }
    esp_err_t EmitNetworkConnecting() { return Emit(kNetworkConnecting); }
    esp_err_t EmitNetworkConnectFailed() { return Emit(kNetworkConnectFailed); }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_NETWORK_H_
