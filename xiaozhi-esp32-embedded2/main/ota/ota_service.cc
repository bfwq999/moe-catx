// OTA / 云端配置服务实现（ota 流程，specs/ota）。
//
// 流程：网络就绪（kNetworkUp）→ 投递取址作业到共享下载 worker → 经 NetworkInterface::CreateHttp
// 请求服务端 OTA 接口（地址取 CONFIG_OTA_URL，携带真实固件版本）→ 解析 JSON 取得 websocket.url /
// token 与语音静默超时 → WebSocketService::Start(net, cfg) 启动 WS（配置注入 + 首次起连合一）。
// 取址失败不终止流程：指数退避 1s→30s（REQ-11）——单次尝试后立即归还共享 worker，由 esp_timer
// 延迟重投（SubmitDelayed），避免霸占 worker 饿死其他三个下载（2026-11-21 内存治理合并）；
// 网络接口不可用即停止，等下次链路就绪重投。全程不建连、无内置兜底地址。

#include "ota_report_policy.h"
#include "firmware_upgrade.h"
#include "ota_service.h"

#include <algorithm>  // std::min（取址退避封顶，REQ-11）
#include <cstdio>
#include <cstring>
#include <memory>     // std::make_unique（装配逻辑传输，REQ-14）
#include <string>

#include "shared_download.h"  // app::SharedDownloadService（合并后的共享下载 worker）

#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_mac.h>

#include "sdkconfig.h"

#include <network_interface.h>  // ::NetworkInterface（来自 esp-ml307，REQ-1 板级无关）

#include "device_token.h"  // framework::auth::DeviceToken（设备凭证单点写入，F-11）
#include "application.h"  // app::WithDeviceAuth（设备凭证网络接口包装访问点，F-11）
#include "ws_service.h"  // framework::WebSocketService / WebSocketConfig（配置经 Start(net, cfg) 注入）
#include "cJSON.h"       // IDF 组件管理器的 cJSON 解析（REQ-3，偏差②：弃用手写字符串提取）
#include "message_channel.h"      // framework::message::MessageChannel（消息通道，REQ-14 装配点）
#include "websocket_transport.h"  // framework::xiaozhi::WebsocketTransport（逻辑传输适配器）

#include "device/board.h"  // framework::Board（GetNetwork 取网络接口，REQ-15 超时取用）
#include "wake_model_gate.h"         // app::WakeModelNameValid（模型名门控把关，20261118_wakenet-switch）
#include "wake_model_update.h"       // app::WakeModelUpdate（唤醒词热更新编排，wake F-7/AC-32）
#include "device/network_quality.h"  // 弱网判定口径（RSSI 分档 → 请求超时）
#include "sleep_theme_download.h"   // app::SleepThemeDownloader（转交 OTA 下发的用户登录态，AC-12）

#include "app_events.h"  // kAppEventBase / AppEventId（kBindStateSynced，REQ-30/D20）
#include "binding.h"     // app::Binding::SetBound（绑定事实本地缓存，REQ-30/D20）
#include "event_bus.h"   // framework::EventBus::Instance()（OTA 任务上下文投递）

namespace app {

namespace {

constexpr char kTag[] = "ota";

// OTA 请求超时（毫秒）。
// 基础档：网络正常时的取址超时（快速失败 → 快速退避重试）。
constexpr int kOtaTimeoutMs = 10000;

// 弱信号档超时（毫秒）：WiFi 已连上但信号差时，TCP 靠重传兜、响应时延被显著拉长
// （老工程 xiaozhi-esp32-embedded 实测同一现象），沿用固定短超时会把「链路慢」
// 误判成「服务不可达」而反复快速失败。故按当前 RSSI 分档：弱信号（≤ -75dBm）
// 放宽到本档，给 TCP 重传留出时间。
constexpr int kOtaWeakTimeoutMs = 20000;

// OTA 取址重试退避（REQ-11）：1s 基数逐次翻倍、30s 封顶，与 WS 传输层重连退避同口径
// （components/framework/ws/include/ws_config.h 的 reconnect_base/max_delay_ms）。
// 2026-11-21 合并共享 worker 后：退避改为「单次尝试 + esp_timer 延迟重投」，
// 状态保存在 OtaService::retry_delay_ms_，本文件常量用于 AdvanceRetryDelay。
constexpr int kOtaRetryBaseDelayMs = 1000;
constexpr int kOtaRetryMaxDelayMs = 30000;

// 解析 OTA 响应体，提取 websocket.url / token / user_token 与语音静默超时（缺失则留默认）。
// 改用 ESP-IDF 内置 cJSON（REQ-3，偏差②）：整段解析 + 类型校验，解析失败明确报错。
// 绑定状态（REQ-30/D20）：解析顶层 binding.bound；字段缺失时 *out_has_binding=false
// （兼容旧服务端，设备侧行为不变）。
// 用户登录态（AC-12）：websocket.user_token 是服务端按绑定用户签发的真实用户 JWT，
// 与设备 WS 的 HMAC token 双凭据并存；旧服务端不下发该字段时保持为空。
void ParseOtaResponse(const std::string& body, framework::WebSocketConfig* cfg, int* out_timeout,
                      bool* out_has_binding, bool* out_bound,
                      std::string* out_user_token = nullptr,
                      std::string* out_wake_model = nullptr,
                      std::string* out_wake_text = nullptr,
                      std::string* out_wake_url = nullptr,
                      std::string* out_firmware_url = nullptr,
                      std::string* out_firmware_version = nullptr) {
    if (cfg == nullptr || body.empty()) return;
    if (out_has_binding != nullptr) *out_has_binding = false;
    if (out_bound != nullptr) *out_bound = false;
    if (out_user_token != nullptr) out_user_token->clear();
    if (out_wake_model != nullptr) out_wake_model->clear();
    if (out_wake_text != nullptr) out_wake_text->clear();
    if (out_wake_url != nullptr) out_wake_url->clear();
    if (out_firmware_url != nullptr) out_firmware_url->clear();
    if (out_firmware_version != nullptr) out_firmware_version->clear();
    cJSON* root = cJSON_Parse(body.c_str());
    if (root == nullptr) {
        ESP_LOGE(kTag, "OTA 响应非合法 JSON，解析失败");
        return;
    }
    cJSON* ws = cJSON_GetObjectItemCaseSensitive(root, "websocket");
    if (!cJSON_IsObject(ws)) {
        ESP_LOGE(kTag, "OTA 响应缺少 websocket 对象");
        cJSON_Delete(root);
        return;
    }
    cJSON* url = cJSON_GetObjectItemCaseSensitive(ws, "url");
    cJSON* token = cJSON_GetObjectItemCaseSensitive(ws, "token");
    cJSON* user_token = cJSON_GetObjectItemCaseSensitive(ws, "user_token");
    if (cJSON_IsString(url) && url->valuestring != nullptr) {
        cfg->url = url->valuestring;
    }
    if (cJSON_IsString(token) && token->valuestring != nullptr) {
        cfg->token = token->valuestring;
    }
    if (out_user_token != nullptr && cJSON_IsString(user_token) &&
        user_token->valuestring != nullptr) {
        *out_user_token = user_token->valuestring;
    }
    // 语音静默超时（REQ-15）：沿用服务端约定 close_connection_no_voice_time（缺省保持默认 30s）。
    if (out_timeout != nullptr) {
        cJSON* t = cJSON_GetObjectItemCaseSensitive(root, "close_connection_no_voice_time");
        if (!cJSON_IsNumber(t)) {
            t = cJSON_GetObjectItemCaseSensitive(root, "no_voice_time");
        }
        if (cJSON_IsNumber(t)) *out_timeout = t->valueint;
    }
    // 唤醒词热更新兜底通道（20261118_wakenet-switch AC-134，DEC-2 采推荐）：OTA 响应
    // **恒携带** wake_word（未设置/已清空 = 默认 wn9l_nihaoxiaozhi_tts3）+ wake_word_text
    // + wake_model_url（下载根绝对地址）。键缺失（旧服务端）⇒ 三串留空 ⇒ 本地保持默认词
    //（向后兼容，零回归）。原 bot_name(_pinyin) 键废止（MultiNet 称呼链移除）。
    if (out_wake_model != nullptr) {
        cJSON* wm = cJSON_GetObjectItemCaseSensitive(root, "wake_word");
        if (cJSON_IsString(wm) && wm->valuestring != nullptr) {
            *out_wake_model = wm->valuestring;
        }
    }
    if (out_wake_text != nullptr) {
        cJSON* wt = cJSON_GetObjectItemCaseSensitive(root, "wake_word_text");
        if (cJSON_IsString(wt) && wt->valuestring != nullptr) {
            *out_wake_text = wt->valuestring;
        }
    }
    if (out_wake_url != nullptr) {
        cJSON* wu = cJSON_GetObjectItemCaseSensitive(root, "wake_model_url");
        if (cJSON_IsString(wu) && wu->valuestring != nullptr) {
            *out_wake_url = wu->valuestring;
        }
    }
    // 绑定状态（REQ-30/D20）：云端权威绑定事实，写入本地缓存供绑定前置判定使用。
    if (out_has_binding != nullptr && out_bound != nullptr) {
        cJSON* binding = cJSON_GetObjectItemCaseSensitive(root, "binding");
        if (cJSON_IsObject(binding)) {
            cJSON* bound = cJSON_GetObjectItemCaseSensitive(binding, "bound");
            if (cJSON_IsBool(bound)) {
                *out_bound = cJSON_IsTrue(bound);
                *out_has_binding = true;
            }
        }
    }
    // 20261202_device-info-align 第二轮（F-7）：固件升级地址（现状未消费字段，本增量接通）
    if (out_firmware_url != nullptr || out_firmware_version != nullptr) {
        cJSON* fw = cJSON_GetObjectItemCaseSensitive(root, "firmware");
        if (cJSON_IsObject(fw)) {
            cJSON* u = cJSON_GetObjectItemCaseSensitive(fw, "url");
            cJSON* v = cJSON_GetObjectItemCaseSensitive(fw, "version");
            if (out_firmware_url != nullptr && cJSON_IsString(u) && u->valuestring != nullptr) {
                *out_firmware_url = u->valuestring;
            }
            if (out_firmware_version != nullptr && cJSON_IsString(v) && v->valuestring != nullptr) {
                *out_firmware_version = v->valuestring;
            }
        }
    }
    cJSON_Delete(root);
}

// 单次 OTA 取址（REQ-11 的重试单元）：创建 HTTP → POST → 解析响应。
// 取得非空 ws 地址返回 true；客户端创建失败 / 请求失败 / 响应无 url 均返回 false（计入一次失败）。
// rssi：当前链路信号强度（dBm，未知为 0），用于按弱网口径分档设置请求超时。
bool FetchOtaConfig(::NetworkInterface* net_if, const std::string& url, const char* mac_str,
                    OtaService* self, framework::WebSocketConfig* out_cfg, int rssi,
                    std::string* out_firmware_url = nullptr,
                    std::string* out_firmware_version = nullptr) {
    auto http = net_if->CreateHttp();
    if (http == nullptr) {
        ESP_LOGE(kTag, "创建 HTTP 客户端失败，放弃本次建连");
        return false;
    }
    // 启用 keep-alive：避免模组侧 Connection:close 收尾竞态导致服务端响应在 FIN 时丢失
    http->SetKeepAlive(true);
    // 超时按链路质量分档：弱信号（RSSI ≤ -75dBm）放宽到 kOtaWeakTimeoutMs，
    // 避免弱网下 TCP 重传把「链路慢」误判成「服务不可达」。
    const int timeout_ms = framework::ResolveRequestTimeoutMs(kOtaTimeoutMs, kOtaWeakTimeoutMs, rssi);
    http->SetTimeout(timeout_ms);
    ESP_LOGI(kTag, "取址超时档位：%d ms（rssi=%d dBm%s）", timeout_ms, rssi,
             framework::IsWeakSignal(rssi) ? "，弱信号" : "");
    // 服务端 OTA 接口约定：POST 才返回 JSON（含 websocket.url / token）。必须携带
    // Device-Id / Client-Id，否则服务端直接报错。服务端不读 URL query，版本改走 header 下发。
    http->SetHeader("Device-Id", mac_str);
    http->SetHeader("Client-Id", mac_str);
    http->SetHeader("Device-Version", esp_app_get_description()->version);
    http->SetContent(std::string("{}"));
    ESP_LOGI(kTag, "调用 ota 接口：POST %s", url.c_str());  // 调试埋点：请求地址
    if (!http->Open("POST", url)) {
        ESP_LOGE(kTag, "ota 接口请求失败，放弃本次建连");
        return false;  // http 析构即关闭连接。
    }
    const std::string body = http->ReadAll();
    ESP_LOGI(kTag, "ota 响应长度 %u 字节", (unsigned)body.size());
    ESP_LOGI(kTag, "ota 返回结果：%s", body.c_str());  // 调试埋点：响应原文
    int voice_timeout_ms = 30000;
    bool has_binding = false;
    bool bound = false;
    std::string user_token;
    std::string wake_model;
    std::string wake_text;
    std::string wake_url;
    ParseOtaResponse(body, out_cfg, &voice_timeout_ms, &has_binding, &bound, &user_token,
                     &wake_model, &wake_text, &wake_url, out_firmware_url, out_firmware_version);
    // 用户 JWT 交给主题下载器：清单 / 资源下载两处 HTTP 请求据此加 Bearer 头（AC-12）。
    // 未下发时置空，服务端统一鉴权将真实拒绝，不加任何白名单豁免。
    app::SleepThemeDownloader::GetInstance().SetUserToken(user_token);
    // 设备凭证单点写入（F-11 · 20261109_device-http-auth）：OTA 是生产唯一写入方；
    // token 为空/缺失时不覆盖既有值（AC-91），此后 HTTP（AuthHttp）与 WS 同源取用。
    framework::auth::DeviceToken::SetToken(out_cfg->token);
    self->SetVoiceTimeoutMs(voice_timeout_ms);
    // 唤醒词热更新（AC-134/wake F-7，OTA 兜底通道）：三键交 WakeModelUpdate 编排——
    // 网络接口与板级聚合在受理入口现取注入（AGENTS「板级依赖受理入口现取」纪律）；
    // worker 内部再过 WakeModelNameValid 门控，键缺省 ⇒ 不动作（本地保持默认词零回归）。
    if (!wake_model.empty()) {
        auto& wake_update = app::WakeModelUpdate::GetInstance();
        wake_update.SetNetworkInterface(net_if);
        wake_update.SetBoard(self->GetBoard());
        wake_update.SetModelBase(wake_url);
        if (app::WakeModelNameValid(wake_model.c_str())) {
            wake_update.ApplyWakeWord(wake_model, wake_text);
        } else {
            ESP_LOGW(kTag, "ota 下发唤醒词模型名非法（%s），忽略", wake_model.c_str());
        }
    }
    if (has_binding) {
        // 绑定事实缓存刷新 + 状态机即时重判（REQ-30/D20）：OTA 早于 WS 建连，
        // 是"绑定在 running 第一步判定"的启动时序入口。
        Binding::SetBound(bound);
        ESP_LOGI(kTag, "ota 下发绑定状态：%s", bound ? "已绑定" : "未绑定");
        framework::EventBus::Instance().Post(
            kAppEventBase,
            static_cast<int32_t>(AppEventId::kBindStateSynced),
            nullptr, 0);
    }
    if (out_cfg->url.empty()) {
        ESP_LOGW(kTag, "ota 响应未含 websocket 地址");
        return false;
    }
    return true;
}

// OTA 取址作业：在共享下载 worker 上跑**单次**取址尝试（不持锁自旋）。
// 2026-11-21 合并共享 worker：原「任务内无限 for + vTaskDelay 退避」会永久霸占单一 worker、
// 饿死其他三个下载。改为单次尝试——失败则计算退避、经 SubmitDelayed 定时重投后立即归还
// worker；成功则装配 WS。退避状态保存在 OtaService::retry_delay_ms_（跨作业存活）。
void OtaFetchJob(void* arg) {
    auto* self = static_cast<OtaService*>(arg);

    // 现取网络接口（REQ-12）：链路已断则停止重投，交由后续 kNetworkUp 重新投递。
    ::NetworkInterface* net_if = self->GetNetworkInterface();
    if (net_if == nullptr) {
        ESP_LOGW(kTag, "网络接口不可用，停止 OTA 取址（待链路就绪后重新触发）");
        self->ReleaseOtaTask();
        self->ResetRetryDelay();
        return;
    }

    // 读取 MAC 拼 OTA 请求参数（对齐 xiaozhi OTA 接口约定）。
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_ETH) != ESP_OK) {
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
    }
    char mac_str[13] = {0};
    snprintf(mac_str, sizeof(mac_str), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

    const std::string url = std::string(CONFIG_OTA_URL) + "?version=" +
                            esp_app_get_description()->version + "&mac=" + mac_str;

    framework::WebSocketConfig cfg{};
    const int rssi = self->GetRssi();  // 弱网放宽单次 HTTP 超时
    if (!FetchOtaConfig(net_if, url, mac_str, self, &cfg, rssi) || cfg.url.empty()) {
        // 单次失败：退避后经共享服务定时重投（不占 worker），保留 ota_running_ 防重入。
        const int delay_ms = self->RetryDelayMs();
        ESP_LOGW(kTag, "取址失败，%d ms 后重投（上限 %d ms，rssi=%d dBm）",
                 delay_ms, kOtaRetryMaxDelayMs, rssi);
        self->AdvanceRetryDelay();
        if (SharedDownloadService::Instance().SubmitDelayed(
                static_cast<uint32_t>(delay_ms), &OtaFetchJob, self) != ESP_OK) {
            // 定时重投失败：释放防重入标记，等下次 kNetworkUp 兜底。
            ESP_LOGE(kTag, "退避重投失败，等待下次网络就绪");
            self->ReleaseOtaTask();
            self->ResetRetryDelay();
        }
        return;
    }

    // 取址成功：复位退避 + 防重入标记。
    self->ReleaseOtaTask();
    self->ResetRetryDelay();

    // 装配逻辑传输（specs/transport REQ-10 / ota REQ-14）：OTA 是传输生命周期的**唯一装配点**
    // ——小智应用不再创建传输。顺序约束（ota design §10.1）：先 Start 传输（其内部注册收数
    // 回调 + 订阅连接状态事件），再触发真实层起连，确保不漏早期连接事件与首批数据。
    framework::message::MessageChannel::Instance().Start(
        std::make_unique<framework::xiaozhi::WebsocketTransport>());

    auto& ws = framework::WebSocketService::Instance();
    ws.Start(net_if, cfg);

    ESP_LOGI(kTag, "ws 配置已注入并启动（url=%s）", cfg.url.c_str());
}

}  // namespace

esp_err_t OtaService::Start(framework::App* app) {
    app_ = app;
    // 20261202_device-info-align 第二轮（F-7）：订阅服务端主动下发的升级命令；
    // 回调在 WS 收数任务上下文，只做防重入判定 + 作业投递，下载/刷写走共享 worker。
    framework::message::MessageChannel::Instance().Subscribe(
        "ota_trigger", [this](const framework::message::IncomingMessage&) {
            OnOtaTriggerCommand();
        });
    // 订阅网络链路事件：只关心 kNetworkEventBase，与状态域 / 应用域并列消费。
    return framework::EventBus::Instance().Subscribe(framework::kNetworkEventBase,
                                                     framework::kAnyEventId, this);
}

void OtaService::OnOtaTriggerCommand() {
    auto& channel = framework::message::MessageChannel::Instance();
    if (!ClaimOtaTask()) {
        // 升级/取址取址进行中 → 拒绝（防重入），回报先行。
        channel.Send("ota_trigger_result", app::BuildOtaTriggerResult(false, "busy"));
        return;
    }
    channel.Send("ota_trigger_result", app::BuildOtaTriggerResult(true));
    if (SharedDownloadService::Instance().Submit(&OtaTriggerJob, this) != ESP_OK) {
        ReleaseOtaTask();
        channel.Send("ota_result", app::BuildOtaResult("failed", "job_submit"));
    }
}

void OtaService::OtaTriggerJob(void* arg) {
    auto* self = static_cast<OtaService*>(arg);
    auto& channel = framework::message::MessageChannel::Instance();
    ::NetworkInterface* net_if = self->GetNetworkInterface();
    if (net_if == nullptr) {
        self->ReleaseOtaTask();
        channel.Send("ota_result", app::BuildOtaResult("failed", "offline"));
        return;
    }
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_ETH) != ESP_OK) {
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
    }
    char mac_str[13] = {0};
    snprintf(mac_str, sizeof(mac_str), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    const std::string url = std::string(CONFIG_OTA_URL) + "?version=" +
                            esp_app_get_description()->version + "&mac=" + mac_str;
    framework::WebSocketConfig cfg{};
    std::string fw_url;
    std::string fw_version;
    const bool ok = FetchOtaConfig(net_if, url, mac_str, self, &cfg, self->GetRssi(),
                                   &fw_url, &fw_version);
    self->ReleaseOtaTask();
    self->ResetRetryDelay();
    if (!ok || fw_url.empty() || !app::IsHigherVersion(fw_version, esp_app_get_description()->version)) {
        channel.Send("ota_result", app::BuildOtaResult("no_update"));
        return;
    }
    if (app::FirmwareUpgrade::Upgrade(fw_url) != ESP_OK) {
        channel.Send("ota_result", app::BuildOtaResult("failed", "flash"));
    }
    // 成功路径在 FirmwareUpgrade::Upgrade 内回报 success 并重启（不返回）。
}

void OtaService::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    (void)payload;
    if (base != framework::kNetworkEventBase) return;
    if (id != static_cast<int32_t>(framework::NetworkDevice::kNetworkUp)) return;

    // 网络就绪：投递 OTA 取址作业到共享下载 worker（不阻塞事件回调）。
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    framework::NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    ::NetworkInterface* net_if =
        app::WithDeviceAuth(net);  // F-11：凭证包装接口（net 为空透传空）
    if (net_if == nullptr) {
        ESP_LOGW(kTag, "无可用网络接口，跳过 OTA / WS 启动");
        return;
    }

    ESP_LOGI(kTag, "网络就绪，启动 OTA 流程获取 ws 配置");
    // 防重入（REQ-13）：取址失败期间由退避重投持有标记，链路抖动重复投 kNetworkUp 不叠加。
    if (!ClaimOtaTask()) {
        ESP_LOGW(kTag, "已有 OTA 取址在跑，忽略本次链路就绪（防重入）");
        return;
    }
    ResetRetryDelay();
    if (SharedDownloadService::Instance().Submit(&OtaFetchJob, this) != ESP_OK) {
        ESP_LOGE(kTag, "OTA 取址作业投递失败（共享 worker 不可用）");
        ReleaseOtaTask();
    }
}

void OtaService::AdvanceRetryDelay() {
    retry_delay_ms_ = std::min(retry_delay_ms_ * 2, kOtaRetryMaxDelayMs);
}

::NetworkInterface* OtaService::GetNetworkInterface() const {
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    framework::NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    return app::WithDeviceAuth(net);  // F-11：凭证包装接口（net 为空透传空）
}


int OtaService::GetRssi() const {
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    framework::NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    // 板级未提供 WiFi 信号强度（以太网 / QEMU 板等）时返回未知（0）⇒ 按基础超时处理。
    return (net != nullptr) ? net->GetRssi() : framework::kRssiUnknown;
}

}  // namespace app
