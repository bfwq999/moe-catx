#ifndef FRAMEWORK_APP_APP_H_
#define FRAMEWORK_APP_APP_H_

#include <esp_err.h>

#include "device/board.h"     // framework::Board（板级聚合根）
#include "device_context.h"   // framework::DeviceCtx（唯一上下文）
#include "event_bus.h"        // framework::EventBus / framework::Subscriber
#include "event_types.h"      // framework::kAnyEventId
#include "provision_service.h"  // framework::ProvisionService（框架级配网服务，REQ-47）
#include "state_machine.h"    // framework::StateMachine（主轴状态机机制）

namespace framework {

// 应用入口基类（REQ-32）：把「唯一上下文 + 主轴状态机 + 应用侧事件监听 + 板级」的装配
// 收拢为**一步** —— 上层只做「创建入口实例 + Init()」。
//
// 典型用法（main）：重载本类以扩展上下文 / 状态机 / 事件监听，然后 new + Init()：
//
//     class MyApp : public framework::App {
//     protected:
//         DeviceCtx* CreateContext() override { return &ctx_; }                       // 扩展上下文
//         StateMachine* CreateMainStateMachine(DeviceCtx&) override { return &sm_; }  // 扩展状态机
//         void SetupEventListeners() override { Listen(kSomeBase, &sub_); }           // 追加监听
//     private:
//         MyCtx ctx_{};    // 派生上下文（如 app::DeviceCtx）
//         MySm  sm_{ctx_}; // 派生状态机（如应用主轴状态机）
//         MySub sub_{};    // 应用侧订阅者
//     };
//
//     auto* entry = new MyApp();
//     entry->Init();
//
// 默认装配（不覆写任何扩展点时）：框架通用上下文 + 框架通用主轴状态机（在 Init() 内
// 初始化通用字段并**自订阅**，REQ-30④）+ 框架级配网服务（REQ-47，默认启用）+ 无应用侧
// 监听 + 框架板级工厂 CreateBoard()。
//
// 归属与生命周期（REQ-32⑤）—— 两个工厂式扩展点有**两种互斥**的返回语义：
//   - 返回 nullptr（默认实现）：由本类创建默认实例并**持有**，析构时释放；
//   - 返回实例指针           ：视作**借用**（应由子类自持，通常是自己的成员），本类只引用不释放。
// 两条路径互斥 ⇒ 任一时刻只存在一份上下文与一份主轴状态机（REQ-28① 不被破坏）。
//
// 分层（REQ-32⑥）：本层只依赖上下文 / 状态机 / 板级 / 总线 / 框架级服务，不含任何业务语义，
// 不引主工程头；依赖方向 main → board_<x> → framework 不变。
class App {
public:
    App() = default;
    virtual ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;

    // 唯一入口（REQ-32③）：装配顺序固定 —— 上下文 → 主轴状态机（含自订阅）→
    // 框架级配网服务（REQ-47）→ 应用侧事件监听 → 板级初始化。子类一般无需覆写；
    // 如需在装配前后插入动作，覆写后调用 framework::App::Init()。
    // 只应调用一次（重复调用返回 ESP_ERR_INVALID_STATE，避免状态机二次自订阅）。
    // 返回值：ESP_OK；重复调用 ESP_ERR_INVALID_STATE；状态机自订阅失败 → 其错误码；
    //         未选板型（CreateBoard() == nullptr）→ ESP_ERR_NOT_FOUND
    //         （此时唯一上下文与主轴状态机已装配完成，仅板级缺失）。
    virtual esp_err_t Init();

    // ── 装配结果取用（Init() 之后有效）──
    DeviceCtx& Ctx() { return *ctx_; }
    const DeviceCtx& Ctx() const { return *ctx_; }
    StateMachine& Sm() { return *main_sm_; }
    const StateMachine& Sm() const { return *main_sm_; }
    Board* GetBoard() const { return board_; }

    // test-only 装配点：组件级 UT 在不跑完整 Init()（避开 UT 构建特有崩溃）时，直接注入板级，
    // 使 GetBoard() / 应用取显示等能力可用。生产路径由 Init()→CreateBoardInstance() 设置 board_，
    // 本方法仅供 UT 显式装配（如注入一块带真实显示设备的测试板级，让被测应用组件级测渲染/显示）。
    void SetBoardForTest(Board* b) { board_ = b; }

protected:
    // ① 上下文扩展点：默认 nullptr = 使用框架通用 DeviceCtx（由本类创建并持有）；
    //    子类覆写以返回自己的派生上下文（如 app::DeviceCtx），生命周期由子类自持。
    virtual DeviceCtx* CreateContext();

    // ② 主轴状态机扩展点：默认 nullptr = 使用框架通用 StateMachine（由本类创建并持有）；
    //    子类覆写以返回自己的派生状态机，生命周期由子类自持。
    //    形参 ctx 为第①步装配出的**唯一**上下文，便于子类据此构造派生状态机。
    virtual StateMachine* CreateMainStateMachine(DeviceCtx& ctx);

    // ③ 事件监听扩展点（应用侧）：默认空实现。主轴状态机的自订阅已在第②步的
    //    Init() 内完成（通配订阅一次覆盖设备域与应用域），故此处只需订阅**应用侧**
    //    订阅者（如网络轴状态机、状态变化观察者），经 Listen() 登记。
    virtual void SetupEventListeners();

    // ④ 板级扩展点：默认走框架板级工厂 CreateBoard()（板级组件强定义 / 框架弱兜底）。
    //    板级实例归板级工厂所有，本类不释放。
    virtual Board* CreateBoardInstance();

    // ⑤ 板级就绪扩展点（REQ-48）：默认空实现。由 Init() 在「板级 Init() 成功 + 已把板级指针
    //    注入状态机」之后、「广播 kBootComplete」之前调用一次 —— 此时板级与全部子设备已就绪
    //    （显示等设备可经 GetBoard() 取用）、主轴状态机仍处 kBooting，覆写方可在启动域收尾前
    //    做一次性呈现（如开机文案上屏）。框架**不持有**任何显示文案：文案由覆写方自定
    //    （REQ-37① 口径不变）；不覆写时装配顺序与行为与既有完全一致。
    virtual void OnBoardReady();

    // 便捷取用总线：等价于 EventBus::Instance()，供派生类与框架内统一取用，
    // 避免各处重复书写单例取用点（REQ-43）。对称于 static Listen() 便捷订阅。
    EventBus& Bus() { return EventBus::Instance(); }

    // 便捷订阅：等价于 EventBus::Instance().Subscribe(base, kAnyEventId, sub)。
    // 应用侧订阅统一走此入口，避免各处重复书写总线取用点。
    static esp_err_t Listen(esp_event_base_t base, Subscriber* sub);

    // 框架级配网服务取用点（REQ-47）：服务已由本类持有并启动，子类可据此扩展 / 调试
    // （如查询是否处于配网态、注入自定义呈现）。生命周期归本类，子类不得释放。
    ProvisionService& Provision() { return provision_svc_; }

private:
    void ReleaseOwned();

    DeviceCtx* ctx_ = nullptr;          // 唯一上下文（借用或自有，见 owned_ctx_）
    StateMachine* main_sm_ = nullptr;   // 主轴状态机（借用或自有，见 owned_sm_）
    Board* board_ = nullptr;            // 板级（板级工厂归属，本类不释放）
    bool owned_ctx_ = false;            // ctx_ 由本类创建 ⇒ 析构时释放
    bool owned_sm_ = false;             // main_sm_ 由本类创建 ⇒ 析构时释放
    // 框架级配网服务（REQ-47）：默认装配即启用（消费状态变化事件，进 / 出配网态执行动作）。
    // 由本类持有 ⇒ 析构时随本类销毁（服务析构内自行回收仍处于配网态时的热点 / 配置页）。
    ProvisionService provision_svc_{};
};

}  // namespace framework

#endif  // FRAMEWORK_APP_APP_H_
