#ifndef APP_OTA_OTA_SERVICE_H_
#define APP_OTA_OTA_SERVICE_H_

#include <atomic>

#include "app.h"           // framework::App（经其公开接口取板级网络接口）
#include "event_bus.h"     // framework::Subscriber / framework::EventBus
#include "event_bases.h"   // framework::kNetworkEventBase
#include "device/network.h"  // framework::NetworkDevice（kNetworkUp）
#include <network_interface.h>  // ::NetworkInterface（OTA 任务取板级网络接口）

namespace app {

// OTA / 云端配置服务（ota 流程 REQ-*）。
//
// 职责边界：
//   - 作为普通总线订阅者消费「网络链路就绪」事件（kNetworkEventBase / kNetworkUp）；
//   - 网络就绪后，经板级 NetworkInterface 创建 HTTP 客户端，请求服务端 OTA 接口，
//     取得 websocket 的 url / token；
//   - 将取得的配置经 WebSocketService::Start(net, cfg) 注入并启动 WS 传输层
//     （REQ-7/10/14：框架不读 NVS，配置随 Start 注入，Start 内部触发首次起连）；
//   - 同时作为**逻辑传输的唯一装配点**（REQ-14 / specs/transport REQ-10）：注入传输实现
//     （WebsocketTransport）到框架消息通道 MessageChannel，使小智等应用只面向通道收发；
//     顺序：先装配传输（注册收数回调 + 状态订阅），再触发真实层起连；
//   - 未取得 ws 地址（接口失败 / 响应无 url）时**按指数退避重试取址**（1s 基数 / 30s 封顶，
//     与 WS 传输层重连同口径），直至取得地址；重试期间不建连、不引入任何兜底地址；
//     网络接口不可用（链路已断）时停止重试，交由后续链路就绪事件重新触发。
//
// 实现要点：
//   - HTTP 请求（DNS + TLS 握手）可能阻塞较久，**不**在事件回调里同步执行，而是投递到
//     共享下载 worker（app::SharedDownloadService，app 层单例）执行，避免阻塞框架事件循环；
//   - 取址失败后**单次尝试即归还 worker**，由共享服务的 esp_timer 延迟重投（REQ-11），
//     retry_delay_ms_ 跨作业保存退避状态；不霸占 worker，其他三个下载不会被饿死
//     （2026-11-21 内存治理：四下载任务合并为单一 20KB 片内共享 worker）；
//   - 真正的 WS 握手仍经 WebSocketService 内部 daemon 任务（TriggerConnect 投递），
//     与网络断开自动重连共用同一连接生命周期管理。
class OtaService : public framework::Subscriber {
public:
    OtaService() = default;

    // 订阅网络链路事件（kNetworkEventBase 的全部 id）。必须在网络就绪前调用。
    esp_err_t Start(framework::App* app);
    // 20261202_device-info-align 第二轮（F-7）：服务端命令触发的固件升级入口
    void OnOtaTriggerCommand();
    static void OtaTriggerJob(void* arg);

    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

    // 语音静默超时（毫秒）：由 OTA 响应字段决定，缺省 30s（REQ-15，非硬编码）。
    int GetVoiceTimeoutMs() const { return voice_timeout_ms_; }
    void SetVoiceTimeoutMs(int ms) { if (ms > 0) voice_timeout_ms_ = ms; }
    // 板级网络接口取用点（供 OTA 任务使用，避开私有成员访问）。
    ::NetworkInterface* GetNetworkInterface() const;

    // 当前无线链路信号强度（RSSI，dBm）：板级未提供 / 未连接时返回
    // framework::kRssiUnknown（0）。取址超时按其分档（弱信号放宽），见 device/network_quality.h。
    int GetRssi() const;

    // 取址任务防重入（REQ-13）：链路抖动会重复投 kNetworkUp，同一时刻至多一个取址任务。
    // ClaimOtaTask() 以原子交换抢占，抢到返回 true（调用方据此起任务）；任务退出须 ReleaseOtaTask()。
    bool ClaimOtaTask() { return !ota_running_.exchange(true); }
    void ReleaseOtaTask() { ota_running_.store(false); }

    // 板级聚合取用点（20261118_wakenet-switch）：WakeModelUpdate 装载出口需要 Board*
    //（worker 经 board->GetWake()->SetWakeWordModel 热装载），受理入口现取注入。
    framework::Board* GetBoard() const { return app_ != nullptr ? app_->GetBoard() : nullptr; }

    // 取址重试退避（2026-11-21 合并共享 worker）：OTA 作业单次尝试后立即归还共享 worker，
    // 失败由共享服务的 esp_timer 延迟重投，退避状态保存在此（1s→30s 指数封顶，REQ-11）。
    int RetryDelayMs() const { return retry_delay_ms_; }
    void AdvanceRetryDelay();
    void ResetRetryDelay() { retry_delay_ms_ = 1000; }

private:
    framework::App* app_ = nullptr;   // 只借用，不持有（板级网络接口经其公开接口现取）
    int voice_timeout_ms_ = 30000;    // 语音静默超时默认值（REQ-15，待 OTA 覆盖）
    std::atomic<bool> ota_running_{false};  // 取址任务在跑标记（防重入，REQ-13）
    int retry_delay_ms_ = 1000;       // 取址退避当前值（跨延迟重投保存）
};

}  // namespace app

#endif  // APP_OTA_OTA_SERVICE_H_
