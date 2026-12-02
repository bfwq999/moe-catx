#ifndef APP_STATE_APP_NET_STATE_H_
#define APP_STATE_APP_NET_STATE_H_

#include <cstdint>
#include <esp_err.h>

#include "event_bus.h"     // framework::Subscriber
#include "event_types.h"   // framework::EventView
#include "wifi_state.h"    // framework::WifiState（W 轴设备事实，双轴派生用；REQ-29 按域命名）

namespace app {

// ── 云端会话（C 轴）与应用侧网络状态机（REQ-24 归属 + REQ-27 / REQ-28 形态）──
// 归属依据（原始需求 §13 边界表）：
//   EV_NETWORK_*（WiFi 等链路事实）由**网络模组**产出（设备管理器），驱动框架的
//   `framework::WifiState`（W 轴设备事实，留在 framework::DeviceCtx.wifi）；
//   EV_CLOUD_* 由**云端会话管理**（应用服务模块，非硬件设备）产出，驱动本文件的 C 轴。
// 双轴派生的总状态需同时读「框架 W 轴 + 应用 C 轴」，故连同其状态机一并归应用。

// 云端链路（C 轴真源）。
enum class CloudState : uint8_t {
    kCloudDown = 0,      // C0 未连接
    kCloudConnecting,    // C1 连接中（鉴权/握手）
    kCloudUp,            // C2 会话就绪
};

// 由 W/C 双轴按 §2.3.2 优先级实时派生的总状态（不落存储）。
enum class NetState : uint8_t {
    kNetDisconnected = 0,  // N0 未连接
    kNetConnecting,        // N1 连接中（W1 || C1）
    kNetConnected,         // N2 已连接（W2 && C2）
    kNetOffline,           // N3 离线降级（W2 && !C2）
};

const char* ToString(CloudState s);
const char* ToString(NetState s);

// 网络状态机上下文（C 轴真源 + 派生辅助，device-state-machine.md §6）。
// 由 `app::DeviceCtx` 持有为 `net` 字段（见 app_device_context.h）；
// W 轴真源不在此处 —— 它是设备事实，留在框架 `framework::DeviceCtx.wifi`。
struct NetCtx {
    CloudState cloud = CloudState::kCloudDown;  // C0..C2 真源
    uint8_t phase = 0;                          // N1 内部 0=WiFi 1=鉴权 2=会话
    int64_t enter_ms = 0;                       // 进入时间（超时/退避）
    uint8_t retry_cnt = 0;                      // 重试计数
};

struct DeviceCtx;  // app_device_context.h（派生自 framework::DeviceCtx）

// 网络轴（云端会话）状态机（REQ-27 / REQ-28 同构：类 + 可覆写 + 实例由上层持有 + 查询无参）。
//
// 与主轴的差异（刻意保留的不对称）：
//   - 总状态 `NetState` 由 W/C 双轴**实时派生**（不落存储），故 `GetState()` 是派生而非读字段；
//   - 应用侧**不继承框架基类**（状态类型不同、基类默认实现无从复用）；
//   - `NextState` 返回 `void`（在内部维护 C 轴真源与 phase / enter_ms / retry_cnt 内部量）。
class NetStateMachine : public framework::Subscriber {
public:
    // ctx 为上层持有的唯一上下文（app::DeviceCtx）；本类只引用不拥有（REQ-28②）。
    explicit NetStateMachine(DeviceCtx& ctx) : ctx_(ctx) {}

    NetStateMachine(const NetStateMachine&) = delete;
    NetStateMachine& operator=(const NetStateMachine&) = delete;

    // 按 §2.3.2 优先级由 W/C 双轴实时派生 N0–N3（无参：上下文唯一，REQ-28①）。
    NetState GetState() const;

    // 事件入口（唯一写回点）。
    esp_err_t PostEvent(const framework::EventView& ev);

    // 总线订阅适配：网络模组基的事件 → 本轴状态机。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

protected:
    // 迁移表：何时进 C1 / C2、重试与退避 —— 由子类覆写。
    // 默认实现（REQ-42④）：据**应用域云端会话事件**维护 C 轴真源
    //   （`kCloudUp` ⇒ C2、`kCloudDown` ⇒ C0）；其余事件保持当前真源
    //   （与主轴「未匹配保持当前态」的兜底语义一致）。
    // W 轴真源不在此处维护 —— 它是设备事实，在框架 `DeviceCtx.wifi`（REQ-24）。
    virtual void NextState(const framework::EventView& ev);

private:
    DeviceCtx& ctx_;
};

}  // namespace app

#endif  // APP_STATE_APP_NET_STATE_H_
