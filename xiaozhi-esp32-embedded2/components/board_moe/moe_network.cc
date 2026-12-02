// MOE-CAT XD 板 D6 网络适配器实现（REQ-12 / F-7：与 1.75C 板同构）。
//
// 与 1.75C 板（board_waveshare_amoled_175c/waveshare_network.cc）同一套板级无关逻辑，
// 差异仅在命名空间与日志 tag：本板硬件事实 = ESP32-S3-WROOM-1U-N16R8 内置 Wi-Fi，
// 无额外引脚（Wi-Fi 不动用本板任何 GPIO）。
//
// 职责边界：
//   - 只报「链路事实」（获 IP / 断开 / 连接超时）并广播，**不做**重连策略与失败判定
//     （归框架配网服务，REQ-20）；
//   - 配网入口能力（配置热点启停 / 热点名 / 配置页地址 / 扫描 / 主动连接）在此实现，
//     配网页与呈现归框架配网服务；
//   - 无线栈初始化失败仅告警降级，不阻断显示 / 音频 / 开机流程。

#include "moe_devices.h"
#include "moe_bluetooth.h"  // board_moe::MoeBleProvisioning（蓝牙配网，20261103_moe-bluetooth / REQ-BT-3）

#include <cstdio>
#include <cstring>

#include <string>
#include <vector>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_timer.h"   // 连接总超时定时器
#include "esp_wifi.h"

#include "provision.h"   // framework::Provision（凭据键 / HasWifiCredential）
#include "storage.h"     // framework::storage::Storage（读 wifi_ssid / wifi_pass）

namespace board_moe {

using framework::NetworkDownInfo;
using framework::NetworkFailureKind;

namespace {

const char* kTag = "moe-net";

// 连接总超时：从首次发起连接起算，超时未拿到 IP 即上报连接失败。
constexpr int kStaConnectTimeoutMs = 30000;

// 从 STA 断开原因码映射人类可读文案（框架只透传、不解释无线语义）。
std::string MapDisconnectReason(uint8_t reason) {
    switch (reason) {
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
            return "密码错误";
        case WIFI_REASON_NO_AP_FOUND:
            return "找不到该 WiFi";
        case WIFI_REASON_CONNECTION_FAIL:
        case WIFI_REASON_ASSOC_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
            return "连接超时";
        case WIFI_REASON_AUTH_EXPIRE:
        case WIFI_REASON_ASSOC_NOT_AUTHED:
            return "认证失败";
        case WIFI_REASON_BEACON_TIMEOUT:
            return "信号丢失";
        default:
            return "连接失败";
    }
}

// 从 STA 断开原因码映射板级分类：确定性失败 ⇒ 框架立即判失败不重连；临时断线 ⇒ 有限重连。
NetworkFailureKind MapToFailureKind(uint8_t reason) {
    switch (reason) {
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
            return NetworkFailureKind::kPassword;
        case WIFI_REASON_NO_AP_FOUND:
            return NetworkFailureKind::kNoAp;
        case WIFI_REASON_CONNECTION_FAIL:
        case WIFI_REASON_ASSOC_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_AUTH_EXPIRE:
        case WIFI_REASON_ASSOC_NOT_AUTHED:
            return NetworkFailureKind::kAuth;
        case WIFI_REASON_BEACON_TIMEOUT:
            return NetworkFailureKind::kTemporary;
        default:
            return NetworkFailureKind::kUnknown;
    }
}

// 从 NVS 读取字符串键（nvs_get_str 语义：先探长度，再读内容）。
bool ReadNvsStr(const char* key, std::string* out) {
    if (out == nullptr) return false;
    auto& nvs = framework::storage::Storage::nvs();
    size_t len = 0;
    if (nvs.GetStr(key, nullptr, &len) != ESP_OK || len == 0) return false;
    std::string buf(len, '\0');
    if (nvs.GetStr(key, &buf[0], &len) != ESP_OK) return false;
    buf.resize(std::strlen(buf.c_str()));
    *out = buf;
    return true;
}

}  // namespace

esp_err_t WifiNetworkDevice::Init() {
    // 重入（配网保存成功后由配网服务再次调用）：无线栈底座已就绪，无需重建
    // （esp_wifi_init 重复调用会失败），仅按当前配网状态处理 STA。
    if (wifi_inited_) {
        ESP_LOGI(kTag, "重新初始化：无线栈已就绪，按当前配网状态处理 STA");
        TryStartSta();
        return ESP_OK;
    }

    // 无线栈底座：esp_netif + 默认事件循环 + esp_wifi 初始化。
    const esp_err_t netif_ret = esp_netif_init();
    if (netif_ret != ESP_OK && netif_ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "esp_netif_init failed: %s", esp_err_to_name(netif_ret));
        return netif_ret;
    }
    const esp_err_t loop_ret = esp_event_loop_create_default();
    if (loop_ret != ESP_OK && loop_ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(kTag, "esp_event_loop_create_default failed: %s", esp_err_to_name(loop_ret));
        return loop_ret;
    }
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    const esp_err_t ret = esp_wifi_init(&init_cfg);
    if (ret != ESP_OK) {
        // 降级：无线栈不可用时网络消费方按原有降级路径处理，其余设备与开机流程不受影响。
        ESP_LOGE(kTag, "esp_wifi_init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // STA / IP 事件注册（链路事实来源）。
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &WifiNetworkDevice::WifiEventHandler,
                               this);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &WifiNetworkDevice::WifiEventHandler,
                               this);

    BuildApSsid();
    wifi_inited_ = true;
    ESP_LOGI(kTag, "wifi ready (config-ap ssid reserved = %s, not started)", ap_ssid_.c_str());

    // 提前创建默认 STA netif（必须在首次 esp_wifi_start() 之前）：否则「先起 AP、再连 STA」时
    // WIFI_EVENT_STA_START 不再触发，STA netif 永不 netif_add，收到首个 DHCP 包即崩。
    if (sta_netif_ == nullptr) {
        sta_netif_ = esp_netif_create_default_wifi_sta();
        if (sta_netif_ == nullptr) {
            ESP_LOGE(kTag, "failed to create sta netif");
        }
    }

    // 已配网则起 STA 联网；配网态不主动联网。
    TryStartSta();
    return ESP_OK;
}

void WifiNetworkDevice::TryStartSta() {
    // 配网态（无凭据）不主动联网。
    if (RequiresProvisioning()) {
        ESP_LOGI(kTag, "需配网：暂不启动 STA（配网态不主动联网）");
        return;
    }

    std::string ssid;
    std::string pass;
    if (!ReadNvsStr(framework::Provision::kWifiSsidKey, &ssid) || ssid.empty()) {
        ESP_LOGW(kTag, "无 WiFi 凭据，跳过 STA 联网");
        return;
    }
    (void)ReadNvsStr(framework::Provision::kWifiPassKey, &pass);

    // 已连接短路：STA 已处于连接态（保留既有 IP）时不重复发起连接——重复 esp_wifi_connect()
    // 会打断既有连接，且不会再产生 got-IP 事件去停掉连接总超时，到期会误报断开。
    if (up_) {
        ESP_LOGI(kTag, "sta already connected (ip kept), skip reconnect and replay up");
        EmitNetworkUp();
        return;
    }

    if (sta_netif_ == nullptr) {
        sta_netif_ = esp_netif_create_default_wifi_sta();
        if (sta_netif_ == nullptr) {
            ESP_LOGE(kTag, "failed to create sta netif");
            return;
        }
    }

    // 与配网热点共存：AP 在跑则用 APSTA 保留热点，否则纯 STA。
    esp_wifi_set_mode(ap_up_ ? WIFI_MODE_APSTA : WIFI_MODE_STA);

    wifi_config_t cfg{};
    std::strncpy(reinterpret_cast<char*>(cfg.sta.ssid), ssid.c_str(), sizeof(cfg.sta.ssid) - 1);
    std::strncpy(reinterpret_cast<char*>(cfg.sta.password), pass.c_str(), sizeof(cfg.sta.password) - 1);
    cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;   // 允许开放 / WPA 混合网络
    esp_err_t ret = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(kTag, "set sta config failed: %s", esp_err_to_name(ret));
        return;
    }
    // 凭据已下发：此后 WIFI_EVENT_STA_START 才允许触发主动连接（APSTA 守卫）。
    sta_configured_ = true;

    if (!wifi_started_) {
        ret = esp_wifi_start();
        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(kTag, "wifi start failed: %s", esp_err_to_name(ret));
            return;
        }
        wifi_started_ = true;
        DisableWifiPowerSave();   // 联网/配网期间关闭 WiFi 省电（弱信号友好）
    }
    ESP_LOGI(kTag, "sta connecting to \"%s\"", ssid.c_str());
    StartConnectTimeout();   // 启动连接总超时
    esp_wifi_connect();
}

// 关闭 WiFi 省电（Modem-sleep）。
//
// 弱信号（RSSI 低）时省电模式会显著拉高收包时延：唤醒延迟 + 速率回退，
// 表现为「IP 已拿到、链路看着是连上的，但 HTTP 请求中途超时」。
// 老工程 xiaozhi-esp32-embedded 用 PowerSaveLevel::PERFORMANCE（WIFI_PS_NONE）
// 在联网 / OTA / 建链期间关闭省电来规避，本工程对齐该处置：联网期常开性能模式。
void WifiNetworkDevice::DisableWifiPowerSave() {
    if (!wifi_started_) return;
    esp_err_t ret = esp_wifi_set_ps(WIFI_PS_NONE);
    if (ret != ESP_OK) {
        ESP_LOGW(kTag, "esp_wifi_set_ps(WIFI_PS_NONE) failed: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(kTag, "wifi power save disabled (performance mode)");
    }
}

// 当前 AP 信号强度（dBm）：未连接 / 读不到时返回 framework::kRssiUnknown（0）。
int WifiNetworkDevice::GetRssi() const {
    if (!wifi_started_ || !up_) return framework::kRssiUnknown;
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return framework::kRssiUnknown;
    return static_cast<int>(ap.rssi);
}

void WifiNetworkDevice::WifiEventHandler(void* arg, esp_event_base_t base, int32_t id, void* data) {
    auto* dev = static_cast<WifiNetworkDevice*>(arg);
    if (dev == nullptr) return;

    // 链路就绪：拿到 IP 后投递 kNetworkUp。
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const auto* evt = static_cast<ip_event_got_ip_t*>(data);
        ESP_LOGI(kTag, "sta got ip: " IPSTR, IP2STR(&evt->ip_info.ip));
        dev->up_ = true;
        dev->StopConnectTimeout();   // 拿到 IP ⇒ 取消连接总超时
        dev->EmitNetworkUp();
        return;
    }
    if (base != WIFI_EVENT) return;

    switch (id) {
        case WIFI_EVENT_STA_START:
            // 主动连接统一由 TryStartSta() 末尾发起，此处不重复 connect（避免驱动报
            // "sta is connecting, return error" 的冗余错误）。
            break;
        case WIFI_EVENT_STA_DISCONNECTED: {
            auto* disc = static_cast<wifi_event_sta_disconnected_t*>(data);
            const uint8_t reason = (disc != nullptr) ? disc->reason : 0;
            dev->up_ = false;
            // 仅广播：连接失败判定与重连策略交由框架配网服务负责。
            dev->last_error_ = MapDisconnectReason(reason);
            framework::NetworkDownInfo info{};
            info.wifi_reason = reason;
            info.kind = MapToFailureKind(reason);
            dev->EmitNetworkDown(info);
            break;
        }
        default:
            break;
    }
}

void WifiNetworkDevice::Poll() {}

bool WifiNetworkDevice::IsUp() { return up_; }

void WifiNetworkDevice::SetUp(bool up) { up_ = up; }

void WifiNetworkDevice::BuildApSsid() {
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP) != ESP_OK) {
        // 读不到 MAC 时回落固定后缀，保证热点名始终可用（可观测即可）。
        ap_ssid_ = "Xiaozhi-AB";
        return;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "Xiaozhi-%02X%02X", mac[4], mac[5]);
    ap_ssid_ = buf;
}

esp_err_t WifiNetworkDevice::StartConfigAp() {
    if (ap_up_) return ESP_OK;   // 幂等：重复进入配网态不重建

    if (ap_netif_ == nullptr) {
        ap_netif_ = esp_netif_create_default_wifi_ap();
        if (ap_netif_ == nullptr) {
            ESP_LOGE(kTag, "failed to create ap netif");
            return ESP_FAIL;
        }
    }

    // 恒用 APSTA：AP-only 模式下 STA 接口未开，esp_wifi_scan_start() 返回 ESP_ERR_WIFI_MODE，
    // 配置页就拿不到可选 WiFi 列表。配网态无凭据时不会主动连接（sta_configured_ 守卫）。
    esp_err_t ret = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (ret != ESP_OK) {
        ESP_LOGE(kTag, "set mode APSTA failed: %s", esp_err_to_name(ret));
        return ret;
    }

    wifi_config_t cfg{};
    std::strncpy(reinterpret_cast<char*>(cfg.ap.ssid), ap_ssid_.c_str(), sizeof(cfg.ap.ssid) - 1);
    cfg.ap.ssid_len = static_cast<uint8_t>(ap_ssid_.size());
    cfg.ap.channel = 1;
    cfg.ap.max_connection = 4;
    cfg.ap.authmode = WIFI_AUTH_OPEN;   // 开放热点，手机直连即可配置
    cfg.ap.ssid_hidden = 0;
    cfg.ap.beacon_interval = 100;
    ret = esp_wifi_set_config(WIFI_IF_AP, &cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(kTag, "set ap config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    if (!wifi_started_) {
        ret = esp_wifi_start();
        if (ret != ESP_OK) {
            ESP_LOGE(kTag, "wifi start failed: %s", esp_err_to_name(ret));
            return ret;
        }
        wifi_started_ = true;
        DisableWifiPowerSave();   // 配网（AP）期间同样关闭省电：配置页交互对时延敏感
    }

    ap_up_ = true;
    ESP_LOGI(kTag, "config ap started: %s", ap_ssid_.c_str());
    return ESP_OK;
}

esp_err_t WifiNetworkDevice::StopConfigAp() {
    if (!ap_up_) return ESP_OK;   // 幂等：未开启时直接返回
    ap_up_ = false;

    // 回落：已配网则切回 STA 并重连；未配网则关热点、回落空模式。
    if (!RequiresProvisioning()) {
        esp_wifi_set_mode(WIFI_MODE_STA);
        // 已连（up_）则不重连：保留已建立的 STA 连接与 IP，避免打断刚建立的连接 / OTA 握手。
        if (!up_) {
            esp_wifi_connect();
        }
        ESP_LOGI(kTag, "config ap stopped -> sta mode");
    } else {
        const esp_err_t ret = esp_wifi_stop();
        if (ret == ESP_OK) {
            esp_wifi_set_mode(WIFI_MODE_NULL);
            wifi_started_ = false;
        } else {
            ESP_LOGW(kTag, "stop ap failed: %s", esp_err_to_name(ret));
        }
        ESP_LOGI(kTag, "config ap stopped");
    }
    // ap_netif_ / ap_ssid_ 保留复用（不反复创建销毁）。
    return ESP_OK;
}

std::string WifiNetworkDevice::GetApWebUrl() const {
    // 从 AP netif 取网关 IP 拼 http://<ip>；取不到时回落 softAP 默认网关（配置页入口可用）。
    constexpr const char* kDefaultApUrl = "http://192.168.4.1";
    if (ap_netif_ == nullptr) return kDefaultApUrl;
    esp_netif_ip_info_t ip{};
    if (esp_netif_get_ip_info(ap_netif_, &ip) != ESP_OK) return kDefaultApUrl;
    if (ip.ip.addr == 0) return kDefaultApUrl;  // 尚未分到地址（仍为 0.0.0.0）则回落默认网关
    char buf[32];
    // 切勿手动位移 addr —— 小端机下会把 192.168.4.1 反转为 1.4.168.192。
    std::snprintf(buf, sizeof(buf), "http://" IPSTR, IP2STR(&ip.ip));
    return std::string(buf);
}

esp_err_t WifiNetworkDevice::ScanWifiAps(std::vector<framework::WifiApInfo>* out) {
    if (out == nullptr) return ESP_ERR_INVALID_ARG;
    out->clear();

    // 无线栈未启动（未进入配网态）无从扫描：返回非 ESP_OK，配置页据此退化为手动输入。
    if (!wifi_started_) {
        ESP_LOGW(kTag, "scan skipped: wifi not started");
        return ESP_ERR_INVALID_STATE;
    }

    // 阻塞扫描（block=true）：scan 完成才返回，调用方（HTTP handler）已放宽超时。
    wifi_scan_config_t scan_cfg{};
    scan_cfg.show_hidden = false;   // 隐藏热点无 SSID，对配置页可选列表无意义
    esp_err_t ret = esp_wifi_scan_start(&scan_cfg, true);
    if (ret != ESP_OK) {
        ESP_LOGW(kTag, "esp_wifi_scan_start failed: %s", esp_err_to_name(ret));
        return ret;
    }

    uint16_t num = 0;
    ret = esp_wifi_scan_get_ap_num(&num);
    if (ret != ESP_OK) {
        ESP_LOGW(kTag, "esp_wifi_scan_get_ap_num failed: %s", esp_err_to_name(ret));
        return ret;
    }
    if (num == 0) return ESP_OK;   // 无结果：成功 + 空列表

    std::vector<wifi_ap_record_t> records(num);
    ret = esp_wifi_scan_get_ap_records(&num, records.data());
    if (ret != ESP_OK) {
        ESP_LOGW(kTag, "esp_wifi_scan_get_ap_records failed: %s", esp_err_to_name(ret));
        return ret;
    }
    records.resize(num);   // num 被更新为实际条数

    out->reserve(num);
    for (const auto& r : records) {
        framework::WifiApInfo info;
        info.ssid = reinterpret_cast<const char*>(r.ssid);
        info.rssi = r.rssi;
        info.authmode = static_cast<int>(r.authmode);
        out->push_back(std::move(info));
    }
    ESP_LOGI(kTag, "scan done: %u ap(s)", static_cast<unsigned>(out->size()));
    return ESP_OK;
}

esp_err_t WifiNetworkDevice::ConnectWifi() {
    if (RequiresProvisioning()) {
        ESP_LOGW(kTag, "ConnectWifi: 尚无凭据，无法连接");
        return ESP_FAIL;
    }
    TryStartSta();   // 内部已启动连接总超时
    return ESP_OK;
}

std::string WifiNetworkDevice::GetLastConnectError() const { return last_error_; }

void WifiNetworkDevice::ConnectTimeoutHandler(void* arg) {
    auto* dev = static_cast<WifiNetworkDevice*>(arg);
    if (dev == nullptr) return;
    // 链路实际健康（竞态/历史残留）：静默自清，不得投断开把健康链路误判。
    if (dev->IsUp()) {
        ESP_LOGW(kTag, "sta connect timeout fired but link is up, ignore stale watchdog");
        return;
    }
    ESP_LOGE(kTag, "sta connect timeout after %d ms", kStaConnectTimeoutMs);
    dev->last_error_ = "连接超时";
    framework::NetworkDownInfo info{};
    info.kind = framework::NetworkFailureKind::kTimeout;
    dev->EmitNetworkDown(info);
}

void WifiNetworkDevice::StartConnectTimeout() {
    if (connect_timer_ == nullptr) {
        esp_timer_handle_t t = nullptr;
        esp_timer_create_args_t cfg{};
        cfg.callback = &WifiNetworkDevice::ConnectTimeoutHandler;
        cfg.arg = this;
        cfg.name = "moe_sta_conn";
        if (esp_timer_create(&cfg, &t) != ESP_OK) return;
        connect_timer_ = t;
    }
    esp_timer_stop(connect_timer_);   // 防止重复 start
    esp_timer_start_once(connect_timer_, kStaConnectTimeoutMs * 1000ULL);
}

void WifiNetworkDevice::StopConnectTimeout() {
    if (connect_timer_ != nullptr) esp_timer_stop(connect_timer_);
}

// —— 蓝牙（BluFi BLE）配网接入（20261103_moe-bluetooth / REQ-BT-3）——
// 由框架 ProvisionService 在进/退配网态时并列启停；凭据落地（保存 + 起 STA 连接）
// 全封装在 MoeBleProvisioning（moe_bluetooth.cc），与 SoftAP 配置页共用 framework::Provision 出口。
esp_err_t WifiNetworkDevice::StartBleProvisioning() {
    return MoeBleProvisioning::GetInstance().Start(this);
}

esp_err_t WifiNetworkDevice::StopBleProvisioning() {
    return MoeBleProvisioning::GetInstance().Stop();
}

}  // namespace board_moe
