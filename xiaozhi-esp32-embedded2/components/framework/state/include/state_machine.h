#ifndef APP_STATE_STATE_MACHINE_H_
#define APP_STATE_STATE_MACHINE_H_

#include <esp_err.h>
#include "device_context.h"
#include "event_bus.h"
#include "event_types.h"
#include "state_change.h"

namespace framework {

class Board;  // 前向声明：状态机经 App::Init() 注入板级指针（REQ-45①，避免头耦合 device/board.h）

// 设备级主轴状态机（REQ-27）。
//
// 形态：**可继承的类型** —— 取代原「函数指针迁移处理器 + 注册接口」机制。
//   - 应用以子类继承并覆写 NextState() 扩展（业务）状态迁移；
//   - 基类默认实现只处理「设备域事实 → 设备级信息」投影与「未匹配保持当前态」兜底，
//     不含任何应用语义（REQ-27③）。
//
// 实例归属：由**上层持有**（不设全局单例，承接 REQ-9「由主工程持有实例」的既定约束）。
//
// 上下文：系统只有一份设备上下文，由上层创建并经构造注入；本类**只引用不拥有**，
//   故查询接口一律**无参**（REQ-28）。
//
// 总线：本类自身即总线订阅者（Subscriber），并经**全局唯一总线**（EventBus::Instance()，
//   REQ-30）自订阅与广播状态变化事件 —— 原「回调出口 + 独立发布器」两层已并入此处
//   （REQ-25 机制的等价简化）；原「注入总线出口」的装配环节已删除（见 REQ-30）。
class StateMachine : public Subscriber {
public:
    // ctx 为上层持有的唯一上下文（通常是 app::DeviceCtx 实例）；本类只引用。
    explicit StateMachine(DeviceCtx& ctx) : ctx_(ctx) {}

    StateMachine(const StateMachine&) = delete;
    StateMachine& operator=(const StateMachine&) = delete;

    // 初始化：初始化通用字段（默认进入 BOOTING，由启动流程驱动后续迁移）
    //   + **自订阅**（REQ-30④）——以通配 (kAnyEventBase, kAnyEventId) 一次注册
    //     设备域与应用域**全部** base，使框架无需知道应用 base 符号（REQ-27③）。
    // 总线为全局唯一单例，故不再有「绑定总线」这一独立装配步骤（见 REQ-30）。
    esp_err_t Init();

    // 事件入口（device-state-machine.md §6）：迁移 + 变化检测 + 广播。
    // 本处是 ctx.main 的**唯一写回点**，故状态变化广播的触发点唯一且完备（REQ-25⑤）。
    esp_err_t PostEvent(const EventView& ev);

    // 总线订阅适配（REQ-27⑤）：本类经通配自订阅（REQ-30④）收到**全部** base（含应用域）
    //   → PostEvent；状态变化事件（kStateEventBase）一律忽略 —— 防回灌 / 自激（REQ-25④）。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

    // ── 查询（REQ-28①：无参 —— 上下文唯一，由本实例持有）──
    MainState GetMain() const { return ctx_.main; }
    ChargerState GetCharger() const { return ctx_.charger; }

    // 板级取用（REQ-45①）：由 framework::App::Init() 在板级就绪后注入（状态机先于板级构造，
    //   故经注入而非构造参数）；供 NeedsProvisioning() 查询网络设备，并供派生状态机经继承取用。
    Board* GetBoard() const { return board_; }
    void SetBoard(Board* board) { board_ = board; }

    // 仲裁器：合成最终对外视图（骨架返回 (int)main，真实 UI 聚合在业务层）。
    int ResolveView() const { return static_cast<int>(ctx_.main); }

    // 上下文访问（REQ-28③）：上层业务字段位于派生类型（app::DeviceCtx），经派生引用访问；
    // 框架只暴露基类引用。
    DeviceCtx& Ctx() { return ctx_; }
    const DeviceCtx& Ctx() const { return ctx_; }

protected:
    // 启动完成后的「运行」入口态（REQ-40③）：默认进入一级状态 kRunning；
    // 应用可覆写为 kRunning 的二级业务态（如 app::kIdle），框架不感知其语义。
    virtual MainState RunningEntryState() const { return MainState::kRunning; }

    // 启动分支虚拟化查询点（REQ-45①）：默认回落 NVS 凭据口径；应用侧覆写以查询网络设备
    //   （如以太网直连返回 false ⇒ 直接 running，根治「能联网却卡 A2」）。
    virtual bool NeedsProvisioning() const;

    // 状态名解析（诊断日志，REQ-25 诊断埋点）：框架默认回落 framework::ToString
    //   （扩展区 Running 二级子态统一渲染为 "RunningSubState"）；应用可覆写为 app::ToString，
    //   给出详细业务态名（Idle / AiChatting / Clock …）。经虚函数机制，框架诊断日志以基类指针
    //   调用时自动走到应用版，且框架不反向依赖 main（REQ-23）。
    virtual const char* StateName(MainState s) const;

    // 迁移表（REQ-27①②③）：应用覆写本方法处理业务语义，末行调用基类实现兜底：
    //     return StateMachine::NextState(ev);
    // 基类默认实现（框架级、不含应用语义）：
    //   - 启动域（REQ-40①；**REQ-42 后二分**）：kSystemEventBase 的 kBootComplete ⇒ 据
    //     配网凭据事实分支退出 kBooting：无 WiFi 凭据 → kProvisioning，已配网 →
    //     RunningEntryState()（默认 kRunning）；绑定判定已归应用且改到**云端就绪后**
    //     （REQ-42③），启动分支不再判绑定；
    //   - 设备域事实 → 设备级信息投影：kPmuEventBase（充电状态 / 电量）、
    //     kNetworkEventBase（W 轴链路）、kBoardEventBase（kFault → kFault）；
    //   - 其余一律保持当前态（兜底）。
    virtual MainState NextState(const EventView& ev);

private:
    DeviceCtx& ctx_;
    Board* board_ = nullptr;  // 由 App::Init() 在板级就绪后注入（REQ-45①）；默认 nullptr
};

}  // namespace framework

#endif  // APP_STATE_STATE_MACHINE_H_
