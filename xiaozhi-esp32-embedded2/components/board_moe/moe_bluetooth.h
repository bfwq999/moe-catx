// MOE-CAT XD（DESKBOT V1.1）蓝牙配网（BluFi BLE）板级实现。
//
// （20261103_moe-bluetooth / REQ-BT-3）移植自标准 xiaozhi BluFi（参考工程
// main/boards/common/blufi.cpp，IDF v6.x，NimBLE 路径），凭据落地适配为
// framework::Provision::SaveWifiCredential + net->ConnectWifi()，与 SoftAP 配网
// 共用同一出口（kNetworkUp → kProvisionOk）。
//
// 蓝牙 GATT / 安全握手（ffdhe3072 + SHA-256 + AES-CTR）细节全封装于本文件，
// 框架保持板级无关（REQ-8）：framework 仅按 NetworkDevice 的 BLE 虚函数开关并列启停。

#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "esp_blufi_api.h"  // 标准 BluFi 协议 API（来自 IDF esp_blufi 组件）
#include "esp_err.h"
#include "esp_timer.h"
#include "esp_wifi.h"  // wifi_config_t / wifi_ap_record_t / esp_wifi_scan_*
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "psa/crypto.h"  // PSA Crypto：BluFi 安全握手（ffdhe3072 / AES-CTR）

namespace framework {
class NetworkDevice;  // 前置声明：凭据落地时经其 ConnectWifi / StartConfigAp / StopConfigAp
}

namespace board_moe {

// D7 蓝牙配网（BluFi BLE）：标准 Espressif BluFi 协议，广播名 `Xiaozhi-Blufi`，
// 与小智 App 互通。单例（链接期唯一），由 WifiNetworkDevice 在进配网态时 Start()、
// 退配网态时 Stop()。
class MoeBleProvisioning {
public:
    static MoeBleProvisioning& GetInstance();

    // 注入网络接口（自身 WifiNetworkDevice）并启动 BLE 配网（广播 Xiaozhi-Blufi）。
    // 返回 ESP_OK 表示 BLE 配网已启用；失败仅告警（不阻断 SoftAP 配网主链路）。
    esp_err_t Start(framework::NetworkDevice* net);
    // 停止 BLE 配网并回收蓝牙资源（NimBLE host / controller / GATT）。
    esp_err_t Stop();

    MoeBleProvisioning(const MoeBleProvisioning&) = delete;
    MoeBleProvisioning& operator=(const MoeBleProvisioning&) = delete;

private:
    MoeBleProvisioning();
    ~MoeBleProvisioning();

    // —— 初始化/反初始化 ——
    esp_err_t init();
    esp_err_t deinit();
    static esp_err_t _controller_init();
    static esp_err_t _controller_deinit();
    static esp_err_t _host_init();
    static esp_err_t _host_deinit();
    static esp_err_t _host_and_cb_init();
    // GAP 回调注册：Bluedroid 路径注册 esp_blufi_gap_event_handler；NimBLE 路径为空实现（见 .cc 两处 #ifdef 定义）
    esp_err_t _gap_register_callback();

    // —— 安全握手（BluFi 协议层）——
    void _security_init();
    void _security_deinit();
    void _dh_negotiate_data_handler(uint8_t* data, int len, uint8_t** output_data,
                                    int* output_len, bool* need_free);
    int _aes_encrypt(uint8_t iv8, uint8_t* crypt_data, int crypt_len);
    int _aes_decrypt(uint8_t iv8, uint8_t* crypt_data, int crypt_len);
    static uint16_t _crc_checksum(uint8_t iv8, uint8_t* data, int len);

    // —— 事件处理 ——
    void _handle_event(esp_blufi_cb_event_t event, esp_blufi_cb_param_t* param);
    static int _get_softap_conn_num();

    // —— WiFi 扫描（回传附近热点给 App）——
    bool _start_wifi_scan();
    void _send_wifi_list();
    static void _wifi_scan_event_handler(void* arg, esp_event_base_t event_base,
                                         int32_t event_id, void* event_data);

    // —— NimBLE host 回调（CONFIG_BT_NIMBLE_ENABLED 路径）——
    static void _nimble_on_reset(int reason);
    static void _nimble_on_sync();
    static void _nimble_host_task(void* param);

    // —— 凭据落地：保存并触发 STA 连接（接入 framework::Provision + NetworkDevice）——
    void _connect_to_ap();

    // —— C 风格 trampoline（注册给 IDF BluFi 组件，转调单例方法）——
    static void _event_callback_trampoline(esp_blufi_cb_event_t event, esp_blufi_cb_param_t* param);
    static void _negotiate_data_handler_trampoline(uint8_t* data, int len, uint8_t** output_data,
                                                   int* output_len, bool* need_free);
    static int _encrypt_func_trampoline(uint8_t iv8, uint8_t* crypt_data, int crypt_len);
    static int _decrypt_func_trampoline(uint8_t iv8, uint8_t* crypt_data, int crypt_len);
    static uint16_t _checksum_func_trampoline(uint8_t iv8, uint8_t* data, int len);

    // 安全上下文（ffdhe3072 协商产物）。
    struct BlufiSecurity {
#define DH_PARAM_LEN_MAX 1024
#define DH_SELF_PUB_KEY_LEN 384
        uint8_t self_public_key[DH_SELF_PUB_KEY_LEN];
#define SHARE_KEY_LEN 384
        uint8_t share_key[SHARE_KEY_LEN];
        size_t share_len = 0;
#define PSK_LEN 32
        uint8_t psk[PSK_LEN];
        uint8_t* dh_param = nullptr;
        int dh_param_len = 0;
        psa_key_id_t aes_key = PSA_KEY_ID_NULL;
        psa_cipher_operation_t enc_operation = psa_cipher_operation_init();
        psa_cipher_operation_t dec_operation = psa_cipher_operation_init();
    };

    bool inited_ = false;
    framework::NetworkDevice* net_ = nullptr;  // 注入的网络接口（自身 WifiNetworkDevice）
    BlufiSecurity* m_sec = nullptr;

    bool m_ble_is_connected = false;
    bool m_sta_connected = false;
    bool m_sta_got_ip = false;
    bool m_provisioned = false;
    bool m_deinited = false;

    uint8_t m_sta_ssid[32]{};
    int m_sta_ssid_len = 0;
    bool m_sta_is_connecting = false;
    uint8_t m_sta_bssid[6]{};
    wifi_config_t m_sta_config{};  // 接收 App 下发的 STA 凭据（来自 esp_wifi.h）
    esp_blufi_extra_info_t m_sta_conn_info{};

    // WiFi 扫描相关（回传附近热点列表给 App）。
    std::vector<wifi_ap_record_t> m_ap_records;
    bool m_scan_in_progress = false;
    bool m_scan_should_save_ssid = true;
    bool m_send_list_after_scan = false;
};

}  // namespace board_moe
