// 框架级 WebSocket 传输层服务实现（websocket2 上提到 framework，REQ-9）。
//
// 连接生命周期（建连 / 心跳保活 Ping 控制帧 / 断线指数退避重连）由本服务管理；
// 状态经 kWebSocketEventBase 广播、数据经 SetOnData 透传，框架不内嵌业务语义
// （xiaozhi 聊天/表情留待应用端，REQ-6/11）。应用端监听 websocket 事件翻译为
// app_net_state 云端会话轴（REQ-12）。

#include "ws_service.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <esp_log.h>
#include <esp_mac.h>

#include <freertos/event_groups.h>
#include <freertos/timers.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <esp_heap_caps.h>  // MALLOC_CAP_SPIRAM（连接任务栈优先放 PSRAM）

#include "event_bus.h"
#include "device_token.h"   // framework::auth::DeviceToken（WS 令牌同源读取，F-11 · AC-93）
#include "device/network.h"  // framework::NetworkDevice（kNetworkUp / kNetworkDown，REQ-45③ 网络态投影）
#include "task_launcher.h"  // 统一任务创建门面（F-9：fw_ws_conn 经 Launch，kPsramFirst 原值平移）

namespace framework {

// 注：kWebSocketEventBase 的唯一定义已移至头文件 ws_events.h（内联变量，REQ-11），
// 此处不再 DEFINE，避免跨库链接顺序问题导致未定义引用。

#define WS_TAG "FW-WS"

// 常驻连接任务栈深度（单位：字节 —— ESP-IDF 的 xTaskCreate 以字节计，非字）。Connect 内含
// WS/TLS 握手，较重，必须放在独立任务而非定时器守护任务（Tmr Svc，栈较小）中执行。
constexpr size_t kConnectTaskStackDepth = 16384;

// 把旧 WebSocket 回调置空并在锁外析构，避免与 esp-ml307 内部 recv 任务的
// OnDisconnected 重入死锁（design.md §4）。
static void DisposeWs(std::unique_ptr<WebSocket>& old) {
    if (old == nullptr) return;
    old->OnConnected(nullptr);
    old->OnDisconnected(nullptr);
    old->OnData(nullptr);
    old->OnPong(nullptr);
    old->OnError(nullptr);
    old.reset();  // 锁外析构
}

WebSocketService& WebSocketService::Instance() {
    static WebSocketService s;
    return s;
}

WebSocketService::~WebSocketService() {
    if (keepalive_timer_ != nullptr) xTimerDelete(keepalive_timer_, portMAX_DELAY);
    if (reconnect_timer_ != nullptr) xTimerDelete(reconnect_timer_, portMAX_DELAY);
    std::unique_ptr<WebSocket> old;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        old = std::move(ws_);
    }
    DisposeWs(old);
}

void WebSocketService::TriggerConnect() {
    // 轻量通知常驻连接任务执行握手，不阻塞调用方（与 OnEvent(kNetworkUp) 自动连接同路径）。
    ConnectAsync();
}

void WebSocketService::Start(NetworkInterface* net, const WebSocketConfig& cfg) {
    // 配置注入（锁内写：cfg_ 可能与 OTA 线程并发读写，避免 std::string 竞争，REQ-7/14）。
    // 必须先于定时器创建 —— 定时器周期取自 cfg_（keepalive / 重连基数）。
    {
        std::lock_guard<std::mutex> lk(mtx_);
        cfg_ = cfg;
    }
    net_if_ = net;
    if (!started_) {
        // 延迟初始化：仅在应用端主动 Start 时创建定时器 + 订阅网络事件（REQ-10）。
        // 幂等护栏：以下资源仅首次创建，重复 Start 不重建、不重复订阅（REQ-14）。
        keepalive_timer_ = xTimerCreate("fw_ws_ka", pdMS_TO_TICKS(cfg_.keepalive_interval_ms),
                                        pdTRUE, this, KeepAliveTimerCallback);
        // 重连定时器为**一次性**（非自动重载）：仅在需要重连时由 ScheduleReconnect 启动，
        // 连接成功后停止 —— 避免网络未就绪 / 从未断连时被周期性触发。
        reconnect_timer_ = xTimerCreate("fw_ws_rc", pdMS_TO_TICKS(cfg_.reconnect_base_delay_ms),
                                        pdFALSE, this, ReconnectTimerCallback);
        EventBus::Instance().Subscribe(kNetworkEventBase, kAnyEventId, this);
        // 常驻连接任务：所有 Connect 在此串行执行（栈足够），Tmr Svc 只做轻量通知。
        // 创建失败显式处理（2026-10-14）：静默失败曾致 RenderTask 缺席、画面永不动。
        // 本函数为 void，失败路径打错误日志并**不置 started_**（连接循环缺席即永不自愈，
        // 必须留痕；重启后片内恢复可再试）。
        // 栈优先放 PSRAM（WS/TLS 握手非实时音频路径，放 PSRAM 性能影响可忽略，与数字人
        // dhuman 渲染任务栈用 PSRAM 的既有策略一致），缓解启动期片内堆紧张导致的创建失败
        // （D-event 实测：音频任务常驻 64KB 片内栈后，片内余量不足以再开 16KB 片内栈）。
        // 回退护栏：PSRAM 不可用（CONFIG_SPIRAM_IGNORE_NOTFOUND 路径下无/坏 PSRAM 仍启动）
        // 时退回片内堆创建，保证尽力建立连接（连接是核心功能，不得像渲染那样降级放弃）。
        // 经统一门面 Launch（域=kPsramFirst，原值平移：PSRAM 优先、不足回退片内），失败上报由
        // 门面统一处理（F-9 / design §5.1）。
        framework::task::TaskSpec ws_spec{"fw_ws_conn", kConnectTaskStackDepth,
                                          tskIDLE_PRIORITY + 5, -1,
                                          framework::task::TaskDomain::kPsramFirst,
                                          framework::task::TaskCriticality::kOptional};
        if (!framework::task::Launch(ws_spec, ConnectTaskLoop, this, &connect_task_)) {
            ESP_LOGE(WS_TAG, "fw_ws_conn 任务创建失败（片内堆不足），WebSocket 连接循环缺席");
            return;
        }
        started_ = true;
        ESP_LOGI(WS_TAG, "initialized (lazy init done)");
    }
    if (net_if_ != nullptr) {
        ESP_LOGI(WS_TAG, "started, network interface available (url=%s)", cfg_.url.c_str());
    } else {
        ESP_LOGW(WS_TAG, "started but no NetworkInterface available, will not connect");
    }
    // 配置与资源就绪后触发首次连接：经常驻连接任务通知，不在调用方上下文做握手（REQ-14）。
    TriggerConnect();
}

void WebSocketService::Connect() {
    // 锁内取配置 / 接口快照：cfg_ 可能被 Start（OTA 线程）并发改写，复制一份本地使用，
    // 避免读 std::string 时与写方竞争（data race）。已连则跳过。
    WebSocketConfig cfg;
    NetworkInterface* net_if = nullptr;
    std::unique_ptr<WebSocket> stale;  // 已断开的旧连接：须在新建前彻底释放（见下）
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (ws_ != nullptr && ws_->IsConnected()) return;
        cfg = cfg_;
        net_if = net_if_;
        // 2026-11-21 重连栈竞态修复（真机 20:46 复盘）：旧连接断开后（OnDisconnected
        // 只置 is_open_=false + 重排，未释放 ws_），其 tcp_receive 仍占着 16KB 片内
        // 连续栈。若直接新建连接，新旧两个接收栈并存需 32KB，片内最大连续块仅 7.6KB
        // → 新 tcp_receive 创建失败（"16KB 片内栈不足"），重连失败；等旧栈 10s 后回收
        // 才在下一轮重连成功。故建新连接前先把已断开的旧 ws_ 摘出，锁外 Dispose（其内部
        // reset → 析构 → CloseTransport → Disconnect 等待旧接收任务退出并归还 16KB）。
        // 本函数运行于 fw_ws_conn 常驻任务（非 tcp_receive 回调上下文），主动等待不会死锁。
        if (ws_ != nullptr) {
            stale = std::move(ws_);
        }
    }
    // 锁外处置旧连接：确保旧 16KB 接收栈归还后，再建新连接（避免两栈并存撑爆片内连续块）。
    if (stale != nullptr) {
        ESP_LOGI(WS_TAG, "dispose stale ws before reconnect (release old rx stack)");
        DisposeWs(stale);
    }
    if (cfg.url.empty()) {
        ESP_LOGW(WS_TAG, "no websocket url configured, skip connect");
        return;
    }
    if (net_if == nullptr) {
        ESP_LOGW(WS_TAG, "no NetworkInterface, skip connect");
        return;
    }

    auto ws = net_if->CreateWebSocket(1);
    if (ws == nullptr) {
        ESP_LOGE(WS_TAG, "failed to create websocket");
        return;
    }

    // 鉴权 / 协议版本 / 设备标识头（对齐 embedded websocket_protocol）。
    // 令牌同源（F-11 · 20261109_device-http-auth）：经 ResolveTokenWithFallback——
    // 凭证单点（OTA setToken 后与 HTTP 自动注入同源）优先、为空回落配置传入值，
    // 两者皆空不带鉴权头（既有行为不变，不伪造空 Bearer，AC-93）。
    {
        std::string t = auth::ResolveTokenWithFallback(cfg.token);
        if (!t.empty()) {
            if (t.find(' ') == std::string::npos) t = "Bearer " + t;
            ws->SetHeader("Authorization", t.c_str());
        }
    }
    ws->SetHeader("Protocol-Version", std::to_string(cfg.version).c_str());
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_ETH) != ESP_OK) esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char mac_str[18];
    snprintf(mac_str, sizeof(mac_str), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    ws->SetHeader("Device-Id", mac_str);
    ws->SetHeader("Client-Id", mac_str);

    // 数据 / 连接状态回调（esp-ml307 recv 任务上下文，仅做轻量操作）。
    ws->OnData([this](const char* data, size_t len, bool binary) {
        // 诊断埋点：Debug 级记录下行文本帧（JSON）；二进制音频帧不记录，避免按帧刷屏。
        // 默认日志级别 Info 时不可见，需 Debug 级才显示。
        if (!binary) {
            // 诊断埋点：Debug 级记录下行文本帧前若干字节；不使用 %.*s 动态精度
            // （精简/ROM 版 printf 不支持时会整段回显、内容丢失），改用截断 buffer + %s。
            constexpr size_t kRecvLogMax = 512;
            size_t n = std::min<size_t>(len, kRecvLogMax);
            char buf[kRecvLogMax + 1];
            memcpy(buf, data, n);
            buf[n] = '\0';
            ESP_LOGD(WS_TAG, "recv(%u): %s%s",
                     static_cast<unsigned>(len), buf,
                     len > kRecvLogMax ? "..." : "");
        }
        if (on_data_ != nullptr) on_data_(data, len, binary);
        {
            std::lock_guard<std::mutex> lk(mtx_);
            last_incoming_time_ = std::chrono::steady_clock::now();
        }
    });
    ws->OnConnected([this, cfg]() {
        ESP_LOGI(WS_TAG, "connected");
        {
            std::lock_guard<std::mutex> lk(mtx_);
            is_open_ = true;
            last_incoming_time_ = std::chrono::steady_clock::now();
            reconnect_delay_ms_ = cfg.reconnect_base_delay_ms;
            if (reconnect_timer_ != nullptr) xTimerStop(reconnect_timer_, 0);
            if (keepalive_timer_ != nullptr) xTimerReset(keepalive_timer_, 0);
        }
        // 广播 WebSocket 连接成功事件，业务由应用端处理（REQ-11）。
        EventBus::Instance().Post(kWebSocketEventBase, static_cast<int32_t>(WebSocketEvent::kConnected),
                                   nullptr, 0);
    });
    ws->OnDisconnected([this]() {
        ESP_LOGI(WS_TAG, "disconnected");
        bool do_reconnect = false;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            is_open_ = false;
            if (auto_reconnect_) do_reconnect = true;
        }
        WebSocketStatusEvent ev{0};
        EventBus::Instance().Post(kWebSocketEventBase, static_cast<int32_t>(WebSocketEvent::kDisconnected),
                                   &ev, sizeof(ev));
        if (do_reconnect) ScheduleReconnect();
    });
    ws->OnPong([this](const char*, size_t) {
        std::lock_guard<std::mutex> lk(mtx_);
        last_incoming_time_ = std::chrono::steady_clock::now();
    });
    ws->OnError([](const NetworkError& err) {
        ESP_LOGE(WS_TAG, "error: %s", err.Name());
        WebSocketStatusEvent ev{static_cast<int>(err.code)};
        EventBus::Instance().Post(kWebSocketEventBase, static_cast<int32_t>(WebSocketEvent::kError),
                                   &ev, sizeof(ev));
    });

    ESP_LOGI(WS_TAG, "connecting to %s (version %d)", cfg.url.c_str(), cfg.version);
    auto result = ws->Connect(cfg.url.c_str());
    if (!result) {
        ESP_LOGE(WS_TAG, "connect failed: %s", result.error().Name());
        // 连接尚未建立即失败（DNS 解析 / TCP 建连 / 握手 / 超时）：esp-ml307 的
        // WebSocket::Connect 在这些阶段不会回调 OnDisconnected / OnError（connected_ 从未
        // 置真），若此处直接返回，一次 DNS 抖动就会导致永久不再重连。故与断线路径同等处理：
        // ① 广播 kError 供应用端把云端会话轴回落 C0（REQ-11/12）；
        // ② 允许自动重连时按既有指数退避重排（对齐 embedded Reconnect() 的兜底语义，REQ-13）。
        WebSocketStatusEvent ev{static_cast<int>(result.error().code)};
        EventBus::Instance().Post(kWebSocketEventBase, static_cast<int32_t>(WebSocketEvent::kError),
                                  &ev, sizeof(ev));
        bool need_reconnect = false;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            need_reconnect = auto_reconnect_;
        }
        if (need_reconnect) ScheduleReconnect();
        return;  // 局部 ws 析构关闭
    }


    // 握手成功：锁内装入新 ws。旧 ws 已在 Connect 开头释放（见 stale 处理），此处
    // old 正常为空；保留 move + Dispose 作防御（若握手期间另有路径写入 ws_，仍能
    // 锁外析构避免重入死锁），DisposeWs 对 nullptr 是 no-op。
    std::unique_ptr<WebSocket> old;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        old = std::move(ws_);
        ws_ = std::move(ws);
    }
    DisposeWs(old);
}

void WebSocketService::ForceClose(const char* reason) {
    std::unique_ptr<WebSocket> old;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        old = std::move(ws_);
        is_open_ = false;
        if (keepalive_timer_ != nullptr) xTimerStop(keepalive_timer_, 0);
        if (reconnect_timer_ != nullptr) xTimerStop(reconnect_timer_, 0);
    }
    DisposeWs(old);  // 锁外析构，触发 Close()（白名单路径：网络断开，REQ-3）
    // 诊断埋点：带上调用原因，区分本次断开是保活假连接自愈 / 网络断开 / 重连清理。
    ESP_LOGI(WS_TAG, "force close (real disconnect) reason=%s", reason);
}

void WebSocketService::ForceReconnect() {
    // 2026-11-28 修复：原 2026-11-13 假连接自愈注释宣称「ForceClose → OnDisconnected →
    // ScheduleReconnect」链路，但 DisposeWs 在析构前已把回调全部摘除、定时器也已停，
    // OnDisconnected 永不触发、ForceClose 后连接不会被重建（真机 20261128 日志：假连接
    // 挂了 50s 才被 TCP recv 报错兜出来重连）。此处显式调度重连，并复位退避基数。
    ForceClose();
    {
        std::lock_guard<std::mutex> lk(mtx_);
        reconnect_delay_ms_ = cfg_.reconnect_base_delay_ms;
    }
    ScheduleReconnect();
}

void WebSocketService::KeepAlive() {
    // 2026-11-28 重构：原实现全程持 mtx_ 并在假连接分支直接调 ForceClose——ForceClose
    // 内部再次 lock 同一把非递归互斥量，一旦假连接自愈真正触发即自锁死锁（死锁发生在
    // Tmr Svc，会冻结全部 FreeRTOS 定时器）；且自愈后无重连调度。现改为锁内只做判定与
    // ping，锁外经 ForceReconnect 完成强断 + 重连（见 ForceReconnect 注释）。
    bool dead_link = false;
    long idle_ms = 0;
    {
        std::lock_guard<std::mutex> lk(mtx_);
        if (ws_ == nullptr || !ws_->IsConnected()) return;
        auto now = std::chrono::steady_clock::now();
        idle_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                      now - last_incoming_time_).count();
        constexpr int kDeadLinkMultiplier = 3;
        // 假连接判定：连续 kDeadLinkMultiplier 个保活周期无任何入站（含 Pong / 业务数据），
        // 判定为半开僵死连接（如服务端已单方面关闭、网络静默断开）。底层库对这种静默半开
        // 不会触发 OnDisconnected，重连机制因此失效、连接永久挂起（云端会话轴由应用端
        // 监听断开事件回落，REQ-12）。
        if (idle_ms >= static_cast<long>(cfg_.keepalive_interval_ms) * kDeadLinkMultiplier) {
            dead_link = true;
        } else if (idle_ms >= cfg_.keepalive_interval_ms) {
            // 传输层心跳：WebSocket Ping 控制帧（非 xiaozhi JSON ping，REQ-6）。
            ws_->Ping();
            ESP_LOGD(WS_TAG, "keepalive ping sent (idle %ld ms)", idle_ms);
        }
    }
    if (dead_link) {
        ESP_LOGW(WS_TAG, "keepalive 检测到假连接 (空闲 %ld ms) -> 主动断开并重连", idle_ms);
        ForceReconnect();
    }
}

void WebSocketService::ScheduleReconnect() {
    std::lock_guard<std::mutex> lk(mtx_);
    if (!auto_reconnect_) return;
    if (reconnect_timer_ == nullptr) {
        reconnect_timer_ = xTimerCreate("fw_ws_rc", pdMS_TO_TICKS(reconnect_delay_ms_),
                                        pdFALSE, this, ReconnectTimerCallback);
    } else {
        xTimerChangePeriod(reconnect_timer_, pdMS_TO_TICKS(reconnect_delay_ms_), 0);
    }
    if (reconnect_timer_ != nullptr) xTimerReset(reconnect_timer_, 0);
}

void WebSocketService::KeepAliveTimerCallback(TimerHandle_t timer) {
    static_cast<WebSocketService*>(pvTimerGetTimerID(timer))->KeepAlive();
}

void WebSocketService::ReconnectTimerCallback(TimerHandle_t timer) {
    auto* self = static_cast<WebSocketService*>(pvTimerGetTimerID(timer));
    {
        std::lock_guard<std::mutex> lk(self->mtx_);
        if (!self->auto_reconnect_) {
            if (self->reconnect_timer_ != nullptr) xTimerStop(self->reconnect_timer_, 0);
            return;
        }
        if (self->ws_ != nullptr && self->ws_->IsConnected()) {
            // 已连，停止重连并重置退避基数。
            self->reconnect_delay_ms_ = self->cfg_.reconnect_base_delay_ms;
            xTimerStop(self->reconnect_timer_, 0);
            return;
        }
        // 本轮仍未连上：指数退避翻倍并封顶；下一次重排由 Connect 失败路径的 ScheduleReconnect
        // 按新的 reconnect_delay_ms_ 重新启动（定时器为一次性）。
        self->reconnect_delay_ms_ =
            std::min(self->reconnect_delay_ms_ * 2, self->cfg_.reconnect_max_delay_ms);
    }
    // 通知常驻连接任务执行一次重连（Tmr Svc 内只做轻量通知，不做握手）。
    self->ConnectAsync();
}

void WebSocketService::ConnectAsync() {
    // 轻量通知常驻连接任务执行 Connect（xTaskNotifyGive 可从任意任务/回调安全调用，
    // 不创建任务、栈开销极小 —— 彻底避免在 Tmr Svc 内做重活）。
    if (connect_task_ != nullptr) {
        xTaskNotifyGive(connect_task_);
    }
}

void WebSocketService::ConnectTaskLoop(void* arg) {
    auto* self = static_cast<WebSocketService*>(arg);
    for (;;) {
        // 等待通知（清除计数）后串行执行一次连接。Connect 内含阻塞握手，故必须在本任务
        // （栈足够）而非 Tmr Svc 中执行。
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        self->Connect();
    }
}

void WebSocketService::PendClose(void* arg, uint32_t) {
    static_cast<WebSocketService*>(arg)->ForceClose("network-down");
}

void WebSocketService::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    (void)payload;
    if (base != kNetworkEventBase) return;
    if (id == static_cast<int32_t>(NetworkDevice::kNetworkUp)) {
        ESP_LOGI(WS_TAG, "network up -> schedule connect");
        {
            std::lock_guard<std::mutex> lk(mtx_);
            auto_reconnect_ = true;
            reconnect_delay_ms_ = cfg_.reconnect_base_delay_ms;
        }
        // 轻量通知常驻连接任务执行建连，避免阻塞框架事件循环任务。
        ConnectAsync();
    } else if (id == static_cast<int32_t>(NetworkDevice::kNetworkDown)) {
        ESP_LOGI(WS_TAG, "network down -> force close");
        {
            std::lock_guard<std::mutex> lk(mtx_);
            auto_reconnect_ = false;  // 网络断开期间禁用重连
        }
        xTimerPendFunctionCall(&PendClose, this, 0, 0);
    }
}

bool WebSocketService::Send(const std::string& text) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (ws_ == nullptr || !ws_->IsConnected()) return false;
    // 诊断埋点（仅打印，不改行为/契约）：Debug 级记录上行 JSON 文本，观察收发全过程。
    // 默认日志级别 Info 时不可见；需 Debug 级（menuconfig 调日志级别或 esp_log_level_set）才显示。
    ESP_LOGD(WS_TAG, "send: %s", text.c_str());
    return ws_->Send(text);
}

bool WebSocketService::SendBinary(const void* data, size_t len) {
    std::lock_guard<std::mutex> lk(mtx_);
    if (ws_ == nullptr || !ws_->IsConnected()) return false;
    return ws_->Send(data, len, true);
}

}  // namespace framework
