// QEMU 板 D6 网络适配器实现（REQ-23：每个设备一个 .cc）。
//
// 扩展点：Init() 内真正拉起 QEMU OpenEth 虚拟 NIC（esp-netif + esp_eth），
// DHCP 拿到 IP（QEMU 以 `-nic user` 提供后端）后，于 IP_EVENT_ETH_GOT_IP 回调内
// EmitNetworkUp() 把「网络链路就绪」硬件事实投到框架总线 → App::OnEvent 打印当前 IP。

#include "qemu_devices.h"

#include <cstdio>
#include <utility>

#include "config.h"      // 板级参数：含 BOARD_QEMU_PROVISIONING 开关映射（REQ-10，缺此 include 则宏不可见）
#include "esp_event.h"
#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_log.h"
#include "esp_netif.h"

namespace board_qemu {

static const char* TAG = "qemu-net";

esp_err_t QemuNetworkDevice::Init() {
    // 重入（配网保存成功后由配网服务再次调用）：QEMU 以太网链路在配网态已建立并拿到 IP，
    // 无需重建。此时凭据已写入 ⇒ RequiresProvisioning()==false，补投「链路就绪」，
    // 驱动 W 轴进入 WifiUp 并启动 OTA / WS（配网态下曾抑制投递，见 GotIpEventHandler）。
    if (eth_handle_ != nullptr) {
        if (!RequiresProvisioning()) {
            ESP_LOGI(TAG, "重新初始化（已配网）：补投 kNetworkUp（链路已就绪）");
            EmitNetworkUp();
        } else {
            ESP_LOGI(TAG, "重新初始化（仍需配网）：保持链路，不投递 kNetworkUp");
        }
        return ESP_OK;
    }

    // esp-netif 与 IDF 默认事件循环：ETH/IP 事件由默认循环分发（与框架自有总线隔离）。
    // 二者均可重复调用，已存在时仅返回错误，这里忽略。
    esp_netif_init();
    esp_event_loop_create_default();

    // 创建 ETH 默认 netif（带 default-eth 标志，拿到 IP 后成为默认路由接口）。
    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    eth_netif_ = esp_netif_new(&netif_config);
    if (eth_netif_ == nullptr) {
        ESP_LOGE(TAG, "failed to create ethernet netif");
        return ESP_FAIL;
    }

    // QEMU OpenEth MAC + 通用 PHY（虚拟 DP83848）。
    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    esp_eth_mac_t* mac = esp_eth_mac_new_openeth(&mac_config);
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    esp_eth_phy_t* phy = esp_eth_phy_new_generic(&phy_config);
    if (mac == nullptr || phy == nullptr) {
        ESP_LOGE(TAG, "failed to create eth mac/phy");
        return ESP_FAIL;
    }

    esp_eth_config_t eth_config = ETH_DEFAULT_CONFIG(mac, phy);
    esp_err_t ret = esp_eth_driver_install(&eth_config, &eth_handle_);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "failed to install eth driver: %s", esp_err_to_name(ret));
        return ret;
    }

    // 把 netif 与 eth 驱动粘合，并注册 ETH/IP 事件回调（默认事件循环）。
    esp_netif_attach(eth_netif_, esp_eth_new_netif_glue(eth_handle_));
    esp_event_handler_register(ETH_EVENT, ESP_EVENT_ANY_ID, EthEventHandler, this);
    esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, GotIpEventHandler, this);

    // 链路建立进行中（关联 / 获 IP 前）：投递「连接中」硬件事实到框架总线（W1，REQ-44①）。
    EmitNetworkConnecting();
    ret = esp_eth_start(eth_handle_);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "failed to start eth: %s", esp_err_to_name(ret));
    }
    return ret;
}

void QemuNetworkDevice::Poll() {}

bool QemuNetworkDevice::IsUp() { return up_; }

bool QemuNetworkDevice::RequiresProvisioning() const {
    // QEMU 配网模式开关（REQ-10，CONFIG_BOARD_QEMU_PROVISIONING，默认开启）：
    //   开启 → 真实口径：读 NVS 有无 WiFi 凭据，无则进配网态（保留以太网供配置页、不主动连
    //         云端），有则进运行态并联网；
    //   关闭 → 以太网直连，永不进配网态（行为等价于原「以太网直连」设备）。
#ifdef BOARD_QEMU_PROVISIONING
    return !framework::Provision::HasWifiCredential();
#else
    return false;
#endif
}

// 模拟配网（wifi-provisioning 增量 REQ-9）：QEMU 无真实无线，AP 启停为空实现（只打印、返回
// ESP_OK），使「进入配网态 → 开启配置页 HTTP 服务 + 屏幕呈现 → 退出并回收」链路完整可跑。
esp_err_t QemuNetworkDevice::StartConfigAp() {
    ESP_LOGI(TAG, "start config AP (simulated, no real hotspot on QEMU)");
    return ESP_OK;
}

esp_err_t QemuNetworkDevice::StopConfigAp() {
    ESP_LOGI(TAG, "stop config AP (simulated)");
    return ESP_OK;
}

// 模拟扫描（REQ-13①）：QEMU 无真实无线，返回固定列表使配置页的「扫描列表 → 点选填入」
// 在无 WiFi 环境下亦可达、可验证；真机由 waveshare 板给出真实扫描结果。
esp_err_t QemuNetworkDevice::ScanWifiAps(std::vector<framework::WifiApInfo>* out) {
    if (out == nullptr) return ESP_ERR_INVALID_ARG;
    out->clear();

    auto add = [out](const char* ssid, int rssi, int authmode) {
        framework::WifiApInfo ap;
        ap.ssid = ssid;
        ap.rssi = rssi;
        ap.authmode = authmode;
        out->push_back(std::move(ap));
    };
    add("Xiaozhi-Demo-2G", -45, 3);   // 模拟：WPA2 强信号
    add("Xiaozhi-Demo-5G", -60, 4);   // 模拟：WPA2/WPA3 中等信号
    add("HomeWiFi", -75, 0);          // 模拟：开放热点弱信号

    ESP_LOGI(TAG, "scan wifi (simulated): %u ap(s)", static_cast<unsigned>(out->size()));
    return ESP_OK;
}

// 触发 WiFi 连接尝试（REQ-14）：QEMU 无真实无线，已配网（凭据写入）则补投 kNetworkUp
// 模拟「连接成功」，由配网服务收 kNetworkUp 投 kProvisionOk 退出（与 Init 重入策略一致）；
// 尚未配网返回 ESP_FAIL。
esp_err_t QemuNetworkDevice::ConnectWifi() {
    if (!RequiresProvisioning()) {
        ESP_LOGI(TAG, "ConnectWifi (simulated): 补投 kNetworkUp（模拟连接成功）");
        EmitNetworkUp();
        return ESP_OK;
    }
    ESP_LOGW(TAG, "ConnectWifi: 尚无凭据，无法连接");
    return ESP_FAIL;
}

// 最近一次连接失败原因（REQ-15）：QEMU 无真实失败，返回空串。
std::string QemuNetworkDevice::GetLastConnectError() const { return {}; }

void QemuNetworkDevice::SetUp(bool up) { up_ = up; }

std::string QemuNetworkDevice::GetIp() const {
    if (eth_netif_ == nullptr) return {};
    esp_netif_ip_info_t ip{};
    if (esp_netif_get_ip_info(eth_netif_, &ip) != ESP_OK) return {};
    if (ip.ip.addr == 0) return {};
    char buf[16];
    // esp_ip4addr_ntoa 内部按网络字节序转点分十进制，避免手写位移的字节序错误
    // （原 (a>>24)&0xFF 取成最低字节，把 192.168.1.7 误打为 7.1.168.192）。
    if (esp_ip4addr_ntoa(&ip.ip, buf, sizeof(buf)) == nullptr) return {};
    return std::string(buf);
}

void QemuNetworkDevice::EthEventHandler(void* arg, esp_event_base_t base,
                                        int32_t id, void* data) {
    auto* dev = static_cast<QemuNetworkDevice*>(arg);
    (void)data;
    if (base != ETH_EVENT) return;
    if (id == ETHERNET_EVENT_CONNECTED) {
        ESP_LOGI(TAG, "ethernet link up");
    } else if (id == ETHERNET_EVENT_DISCONNECTED) {
        // 链路断开：先把本地链路事实置为非 up，再自产 kNetworkDown 投到框架总线（REQ-46②）。
        // 框架侧既有 kNetworkEventBase 分支据其投影 W 轴 W0、不改主轴（REQ-27③）。
        dev->SetUp(false);
        dev->EmitNetworkDown();
        ESP_LOGW(TAG, "ethernet link down -> emit kNetworkDown");
    }
}

void QemuNetworkDevice::GotIpEventHandler(void* arg, esp_event_base_t base,
                                          int32_t id, void* data) {
    auto* dev = static_cast<QemuNetworkDevice*>(arg);
    if (base != IP_EVENT || id != IP_EVENT_ETH_GOT_IP) return;
    auto* evt = static_cast<ip_event_got_ip_t*>(data);
    const uint32_t a = evt->ip_info.ip.addr;  // 网络字节序（大端）
    char buf[16];
    snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
             static_cast<unsigned>((a >> 24) & 0xFF),
             static_cast<unsigned>((a >> 16) & 0xFF),
             static_cast<unsigned>((a >> 8) & 0xFF),
             static_cast<unsigned>(a & 0xFF));
    ESP_LOGI(TAG, "got ip: %s", buf);
    dev->up_ = true;
    // 配网态（RequiresProvisioning()==true）：以太网仍 up（保留网口供配置页真实提交凭据），
    // 但**不**投递 kNetworkUp —— 避免被投影为 WifiUp 进而触发 OTA / 连云端
    // （REQ-10：配网态不主动外联云端，网口仅供配置页）。
    if (dev->RequiresProvisioning()) {
        ESP_LOGI(TAG, "配网态：保留链路（ip=%s），不投递 kNetworkUp（不触发 WifiUp）", buf);
        return;
    }
    // 投递「链路就绪」硬件事实到框架总线 → App::OnEvent 打印当前 IP。
    dev->EmitNetworkUp();
}

}  // namespace board_qemu
