#ifndef FRAMEWORK_WS_WS_SERVICE_H_
#define FRAMEWORK_WS_WS_SERVICE_H_

#include <cstdint>
#include <chrono>
#include <functional>
#include <mutex>
#include <string>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/timers.h>

#include "event_bus.h"        // framework::Subscriber / EventBus
#include "event_bases.h"      // framework::kNetworkEventBase / kAnyEventId
#include "device/network.h"   // framework::NetworkDevice（kNetworkUp/kNetworkDown，REQ-3）
#include "ws_config.h"
#include "ws_events.h"

// 来自 78/esp-ml307：WebSocket 传输类与底层网络接口（REQ-1/9）。
#include <web_socket.h>
#include <network_interface.h>

namespace framework {

// 框架级 WebSocket 传输层服务（websocket2 上提到 framework，REQ-9）。
//
// - 单例 `Instance()`：构造期**不**做任何连接/订阅（延迟初始化，REQ-10）。
// - 应用端主动调用 `Start(net, cfg)` 才初始化（注入配置 + 建定时器 + 订阅网络事件 + 首次起连）。
// - 连接生命周期（建连 / 心跳保活 / 指数退避重连）由本服务管理，不内嵌业务语义
//   （xiaozhi 聊天/表情留待应用端在其上叠加，REQ-6）。
// - 连接状态经 `kWebSocketEventBase` 广播（Connecting/Connected/Disconnected/Error），
//   原始数据经 `SetOnData` 回调透传；应用端订阅事件处理业务（REQ-11）。
// - 框架**不**直接投应用域事件（kCloudUp/kCloudDown），由应用端监听 websocket 事件翻译
//   （保持框架不感知应用业务，REQ-12）。
class WebSocketService : public Subscriber {
public:
    static WebSocketService& Instance();

    WebSocketService(const WebSocketService&) = delete;
    WebSocketService& operator=(const WebSocketService&) = delete;

    // 启动传输层（应用端主动调用，REQ-10/14）：一次性完成「配置注入 + 延迟初始化 + 首次起连」。
    // - cfg 由调用方注入（框架不读 NVS，REQ-7/10）；net 来自
    //   board->GetNetwork()->GetNetworkInterface()，可为 nullptr（直连设备不建连）。
    // - 幂等：重复调用只更新配置与网络接口；定时器 / 总线订阅 / 常驻连接任务**仅首次创建**。
    // - 调用时机：网络链路就绪且 url 已具备之后（REQ-16）；内部触发一次连接，
    //   握手不在调用方上下文执行（仍经常驻连接任务）。
    void Start(NetworkInterface* net, const WebSocketConfig& cfg);

    // 显式触发一次连接（经常驻连接任务投递，避免阻塞调用方）：Start 之后仍可随时调用，
    // 与 kNetworkUp 自动起连、断线指数退避重连共用同一 ConnectAsync() 路径（REQ-15）。
    void TriggerConnect();

    // 主动断开当前（可能已半开假死的）连接并**显式调度重连**（2026-11-28 假连接自愈加固）。
    // 背景：ForceClose 会摘掉全部回调并停掉保活/重连定时器，OnDisconnected 永不触发、
    // 重连不会自动发生（原 2026-11-13 自愈注释宣称的 ForceClose → OnDisconnected →
    // ScheduleReconnect 链路不成立）。本方法补上显式 ScheduleReconnect，并把退避基数复位
    // （主动重连不继承历史退避）。供应用层在 hello 超时等「链路已不可用」场景调用。
    // 注意：Dispose 阶段会同步等待底层接收任务退出（≤500ms 量级），调用方不应持锁调用。
    void ForceReconnect();

    // 业务数据回调（原始字节；应用端设此以处理收数，本服务只透传，REQ-6/11）。
    using DataCallback = std::function<void(const char* data, size_t len, bool binary)>;
    void SetOnData(DataCallback cb) { on_data_ = std::move(cb); }

    // 发送（文本 / 二进制帧）；连接未就绪返回 false。
    bool Send(const std::string& text);
    bool SendBinary(const void* data, size_t len);

    // framework::Subscriber：消费 kNetworkEventBase（链路就绪建连、链路断开强制断开）。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

private:
    WebSocketService() = default;
    ~WebSocketService() override;

    // 连接生命周期全部在常驻连接任务（connect_task_）内串行执行：避免在定时器守护任务
    // （Tmr Svc，栈较小）内做重握手致栈溢出；外部一律经 ConnectAsync() 轻量通知触发
    // （见 design.md §4）。
    void Connect();
    void ForceClose(const char* reason = "unknown");  // reason 仅用于诊断日志，区分断开触发源
    void KeepAlive();
    void ScheduleReconnect();
    void ConnectAsync();                       // 轻量通知常驻连接任务执行 Connect（可从任意任务/回调调用）
    static void ConnectTaskLoop(void* arg);    // 常驻连接任务体：串行执行 Connect
    static void KeepAliveTimerCallback(TimerHandle_t timer);
    static void ReconnectTimerCallback(TimerHandle_t timer);
    static void PendClose(void* arg, uint32_t);

    NetworkInterface* net_if_ = nullptr;   // 板级网络接口（构造期不访问）
    std::unique_ptr<WebSocket> ws_;        // 受 mtx_ 保护
    std::mutex mtx_;
    TaskHandle_t connect_task_ = nullptr;  // 常驻连接任务（Connect 在此串行执行，栈足够）

    WebSocketConfig cfg_;
    DataCallback on_data_;

    bool is_open_ = false;
    bool auto_reconnect_ = true;
    bool started_ = false;                 // 是否已 Start（延迟初始化护栏）
    int reconnect_delay_ms_ = 1000;
    std::chrono::time_point<std::chrono::steady_clock> last_incoming_time_{};

    TimerHandle_t keepalive_timer_ = nullptr;
    TimerHandle_t reconnect_timer_ = nullptr;

    static constexpr char kTag[] = "FW-WS";
};

}  // namespace framework

#endif  // FRAMEWORK_WS_WS_SERVICE_H_
