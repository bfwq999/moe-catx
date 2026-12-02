# docs/state-machine.md — 状态机机制

> 配套 `AGENTS.md`「状态机」分文档。本文只讲**机制**：`MainState` 两级模型、`StateMachine` 类、自订阅、迁移表覆写、启动分支、状态变化事件、上下文唯一、业务扩展方式。**业务状态语义（AI 聊天、睡眠、闹钟…）不在此范围**，由 `main/` 在扩展区定义。

## 1. 主状态两级模型（REQ-23）

`components/framework/state/include/main_state.h`：

- **一级（设备级）**：枚举 `framework::MainState` 成员，设备「当前在干什么」的粗粒度互斥态：`kPowerOff` / `kBooting` / `kRunning` / `kProvisioning` / `kScreenOff` / `kDeviceBindingMode` / `kLowPower` / `kFault`。
- **二级（运行子状态）**：仅在一级为 `kRunning` 时有效，落于扩展区 `[kUserStateBase = 0x100, ...)`，由应用以 `constexpr framework::MainState` 常量表达（如 `app::kIdle` / `app::kAiChatting`），框架不感知其业务语义。

工具函数：

```cpp
bool IsFrameworkState(MainState s);   // < kUserStateBase
bool IsRunningSubState(MainState s);  // >= kUserStateBase
MainState PrimaryStateOf(MainState s);// 二级态上溯为 kRunning，一级态原样返回
```

底层类型取 `int32_t`（二级状态扩展区超出 `uint8_t` 容量）。

## 2. 状态机是可继承的类（REQ-27 / REQ-28）

`components/framework/state/include/state_machine.h` + `state_machine.cc`：

```cpp
class StateMachine : public Subscriber {
public:
    explicit StateMachine(DeviceCtx& ctx);   // ctx 由上层持有，本类只引用不拥有
    esp_err_t Init();                         // 初始化通用字段 + 通配自订阅
    esp_err_t PostEvent(const EventView& ev); // 唯一写回点：迁移 + 变化检测 + 广播
    void OnEvent(esp_event_base_t, int32_t, const void*) override;
    MainState GetMain() const;               // 查询无参（上下文唯一）
    ChargerState GetCharger() const;
    int ResolveView() const;                 // 仲裁器：合成最终对外视图
protected:
    virtual MainState RunningEntryState() const { return MainState::kRunning; }
    virtual MainState NextState(const EventView& ev);  // 迁移表：应用覆写扩展
private:
    DeviceCtx& ctx_;
};
```

关键约定：

- **实例由上层持有**：不设全局单例（承接 REQ-9「由主工程持有实例」）。`main/main.cc` 的 `app::App` 以成员声明 `AppStateMachine sm_{ctx_}`；单例的是总线，不是状态机/上下文。
- **自订阅（REQ-30④）**：`Init()` 中以 `(kAnyEventBase, kAnyEventId)` 一次注册设备域与应用域全部 base，框架无需枚举各设备 base、也无需知道应用 base 符号。
- **查询无参（REQ-28）**：系统只有一份 `DeviceCtx`，`GetMain()` / `GetCharger()` / `ResolveView()` 一律无参。
- **`PostEvent` 是 `ctx_.main` 的唯一写回点**（REQ-25⑤）：状态变化广播的触发点唯一且完备。

## 3. 迁移表覆写约定（REQ-27）

应用以子类继承并覆写 `NextState(const EventView&)`，处理业务语义，末行调用基类实现兜底：

```cpp
framework::MainState AppStateMachine::NextState(const framework::EventView& ev) {
    // 处理 Board::EventId 语义事件 / 应用服务事件 …
    return framework::StateMachine::NextState(ev);  // 末行交回框架基类兜底
}
framework::MainState AppStateMachine::RunningEntryState() const {
    return app::kIdle;   // 已开通时的运行入口态：kRunning 的二级业务态（框架默认是 kRunning）
}
```

框架基类默认迁移（**零应用语义**）只做「设备域事实 → 设备级信息」投影：

- `kSystemEventBase/kBootComplete`：据**配网凭据**事实（`framework::Provision`）分支退出 `kBooting`（REQ-42 后为**二分**）：
  - 无 WiFi 凭据 → `kProvisioning`；
  - 已配网 → `RunningEntryState()`（默认 `kRunning`，应用可覆写为 `kIdle`）。
  - 注：「是否已绑定」**不在启动分支判定** —— 绑定事实已归应用（`app::Binding`），且判定**时机在云端会话就绪之后**（REQ-42③），由应用侧在 `kCloudUp` 时判 `Binding::IsBound()`，未绑定则进 `kDeviceBindingMode`。
- `kPmuEventBase`：`kChargerIn/Out` → `ctx_.charger`；`kBatt` → `ctx_.soc`。
- `kNetworkEventBase`：`kNetworkUp/Down` → `ctx_.wifi`（W 轴设备事实，REQ-24）。
- `kBoardEventBase/kFault` → `kFault`。
- 其余一律保持当前态（兜底）。

> 启动域分支的「无凭据 → 配网；已配网 → 运行入口态」判定在框架（据 `Provision` 的**凭据**事实，REQ-40 / REQ-42）；应用只经 `RunningEntryState()` 覆写入口态。绑定（`kDeviceBindingMode`）的进入不在启动分支，而在云端就绪后由应用判定（REQ-42③）。

> 配网停留态的**出口**由**框架级服务事件域**驱动（wifi-provisioning REQ-11 / REQ-12）：配网服务已上提为框架能力（`components/framework/provision/`，由 `framework::App` 默认装配启用），其出口事件投 `kProvisionEventBase`（`ProvisionEventId::kProvisionOk` / `kProvisionFail`，见 `event/include/provision_event.h`）；应用主轴状态机订阅该 base —— 成功 ⇒ 运行入口态、失败 ⇒ 停留重试。应用域 `kAppEventBase` 不再承载配网出口事件（继续承载 OTA / 绑定 / 云端会话等应用服务语义）。

## 4. 状态变化事件（REQ-25）

状态机在 `PostEvent` 的唯一写回点检测「状态是否真的变了」，并在变化时直接投成状态变化事件：

- base = `kStateEventBase`（状态层声明，与设备域分离；业务按「状态」而非「事件」组织行为）。
- id = `kMainStateChanged`（见 `state/include/state_change.h`）。
- 载荷 `MainStateChange{ from, to, primary_from, primary_to }`：变化前后 + 一级/二级两侧取值一次给全，使「只关心一级」与「只关心二级」的订阅方都不会漏事件。

**硬约束（REQ-25④）**：状态机虽因通配自订阅也会收到 `kStateEventBase`，但 `StateMachine::OnEvent` 对其**早返回**（`if (base == kStateEventBase) return;`），从机制上杜绝自激/递归。该 base 只订阅到业务订阅者。

## 5. 上下文唯一（REQ-28 / REQ-35）

`components/framework/state/include/device_context.h` 定义唯一设备上下文 `DeviceCtx`（设备信息真源：主状态、充电、电量、WiFi/蓝牙/静音等开关、音乐叠加层、进入时间）。

应用侧派生（`main/state/include/app_device_context.h`）：

```cpp
struct DeviceCtx : framework::DeviceCtx {   // 与基类同名、分处 app / framework 两命名空间
    uint8_t chat_phase = 0;
    framework::MainState main_saved = kIdle;
    NetCtx net;                              // 网络轴（云端会话）上下文
};
```

派生指针可隐式传给框架状态机 API（形参 `framework::DeviceCtx&`）。应用侧二级状态名 `app::ToString()` 先判业务态再回落框架基态名。

## 6. 网络轴 / 云端会话（REQ-24，简述）

按原始需求边界表：`EV_NETWORK_*`（含 WiFi）由**网络模组**产出，驱动框架 W 轴设备事实 `framework::WifiState`（`ctx.wifi`）；`EV_CLOUD_*` 由**云端会话管理**（应用服务模块）产出，驱动应用 C 轴 `app::CloudState`。双轴派生的 `app::NetState` 需同时读两层字段，与应用网络轴上下文 `app::NetCtx`、状态机 `app::NetStateMachine` 一并归主程序（不继承框架基类）。详见 `main/state/include/app_net_state.h`。

## 7. 约束 / 雷区

- **不要引入状态机单例 / 全局上下文**：单例的是总线，不是状态机/上下文。
- **迁移逻辑只在 `NextState`**：不要绕开状态机直接改 `ctx_.main`（会丢失状态变化广播）；`PostEvent` 是 `ctx_.main` 唯一写回点。
- **末行必须交回基类**：应用 `NextState` 覆写完业务语义后调 `framework::StateMachine::NextState(ev)` 兜底，否则未匹配事件会丢状态。
- **状态变化事件不得回灌**：业务订阅 `kStateEventBase` 即可，状态机自身已机制性早返回，不要再让状态机消费自己产出的状态变化事件。
- **业务态用 `constexpr framework::MainState`**：值须 `>= kUserStateBase`，与框架枚举成员同类型、可直接比较/switch。
