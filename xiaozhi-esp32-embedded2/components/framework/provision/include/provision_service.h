#ifndef FRAMEWORK_PROVISION_PROVISION_SERVICE_H_
#define FRAMEWORK_PROVISION_PROVISION_SERVICE_H_

#include <esp_err.h>
#include <esp_http_server.h>
#include <string>

#include "event_bus.h"   // framework::Subscriber（订阅状态变化域）
#include "freertos/timers.h"  // TimerHandle_t（退出自愈超时定时器，REQ-22）

namespace framework {

class App;   // 前置声明：只借用入口基类取板级（避免与 app.h 循环包含）

// 配网服务（wifi-provisioning REQ-11；由应用侧上提为框架能力，REQ-47）。
//
// 定位：作为**普通总线订阅者**消费「主轴状态变化」事件 —— 进入配网态时开启配网入口
// （配置热点 + 配置页），离开配网态时回收（停配置页 + 关热点）。
// 状态机仍只管状态与迁移：本服务不新增状态、不改迁移表，只承担 entry / exit 动作
// （对应参考工程 WifiBoard::StartWifiConfigMode() 的业务部分，但动作不再嵌在状态机里）。
//
// 归属与装配（REQ-47）：
//   - 由 framework::App 默认装配持有，并在其 Init() 内、SetupEventListeners() 之前启动
//     （订阅必须早于 kBootComplete 广播，否则会漏掉「无凭据启动 → 直接进配网态」这一次迁移）；
//   - 出口事件投**框架级服务事件域** kProvisionEventBase（event/include/provision_event.h），
//     不再引主工程应用事件域（依赖方向 main → board_<x> → framework 不变）；
//   - 板级无关：开热点只经 NetworkDevice 接口（不触达无线栈），呈现只经 Board::GetDisplay()。
//
// 不存在「直接监听状态」的第二套机制：state 变化只是总线上的一个事件
// （kStateEventBase / kMainStateChanged），与设备事件 / 应用事件并列、用同一套 (base, id) 过滤消费。
class ProvisionService : public Subscriber {
public:
    ProvisionService() = default;
    // 析构时若仍处于配网态 ⇒ 回收（停配置页 + 关热点），避免宿主销毁后残留资源。
    ~ProvisionService() override;

    ProvisionService(const ProvisionService&) = delete;
    ProvisionService& operator=(const ProvisionService&) = delete;

    // 订阅状态变化域（kStateEventBase 的全部 id）。
    // **时序要求**：必须在「启动完成」事件之前调用（由 framework::App::Init() 保证）。
    esp_err_t Start(App* app);

    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

private:
    void Enter();    // 进入配网态：开热点 + 起配置页 + 呈现入口信息
    void Exit();     // 离开配网态：停配置页 + 关热点（成功 / 跳过 / 失败共用）
    void Present();  // 呈现热点名与配置页地址（日志 + 板级 display）

    // 配置页的四个端点（静态回调，经 user_ctx 回到本实例）。
    static esp_err_t IndexHandler(httpd_req_t* req);    // GET /      配置页（可选列表 + 手动输入）
    static esp_err_t SaveHandler(httpd_req_t* req);     // POST /save 保存凭据并驱动出口
    static esp_err_t ScanHandler(httpd_req_t* req);     // GET /scan  扫描到的 WiFi 列表（REQ-13）
    static esp_err_t StatusHandler(httpd_req_t* req);   // GET /status 轮询连接状态（AJAX，避免整页刷新清空输入）

    App* app_ = nullptr;              // 只借用，不持有（板级经其公开接口现取）
    httpd_handle_t httpd_ = nullptr;  // 配置页服务（进配网时起、离配网时停）
    bool active_ = false;             // 是否正处于配网态（进出配对的幂等守卫）

    std::string last_connect_error_;  // 配网态内最近一次 WiFi 连接失败原因（REQ-15/REQ-16）
    bool connecting_ = false;         // 配网态内是否正处于「连接 WiFi 中」（驱动配置页「正在连接」提示）
    int sta_retry_count_ = 0;         // STA 断线重连计数（上移自 board，REQ-20：达上限即判失败）
    bool exiting_ = false;            // 配网出口门控：已发起 StopConfigAp、待自愈 post-heal kNetworkUp 才切 Running（REQ-22）
    TimerHandle_t exiting_timer_ = nullptr;  // 退出自愈超时兜底定时器（REQ-22）

    // 退出配网自愈超时兜底（REQ-22）：超时仍无 post-heal kNetworkUp ⇒ 尽力重连 + 投 kProvisionOk 切 Running。
    static void ExitingTimerCb(TimerHandle_t timer);
    void OnExitingTimeout();

    // 构建配置页 HTML：error 非空→红色失败提示行；error 空且 connecting_→蓝色「正在连接」提示（REQ-15/REQ-16）。
    std::string BuildConfigPage(const std::string& error);
};

}  // namespace framework

#endif  // FRAMEWORK_PROVISION_PROVISION_SERVICE_H_
