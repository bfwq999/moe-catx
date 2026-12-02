# docs/event.md — 事件系统机制

> 配套 `AGENTS.md`「事件」分文档。本文只讲**机制**：事件总线怎么取用、事件标识怎么定、怎么投递、怎么订阅、有哪些约束。**业务事件语义（OTA / 配网 / 音乐 …）不在此文档范围**，由 `main/` 在应用事件域追加。

## 1. 设计目标（REQ-14 / REQ-30）

- 设备与业务只依赖**事件总线抽象**，不依赖具体平台机制（默认实现为 IDF `esp_event`，测试可用纯标准库实现）。
- 进程内**只应存在一条总线**：首次取用时惰性创建，全局经 `EventBus::Instance()` 取用；**不再通过装配阶段注入总线指针**（原 `Device::AttachBus` / `Board::AttachBus` / `StateMachine::AttachBus` 链路已删除）。
- 多订阅者：同一事件的每个订阅者各收到一次回调与一份载荷拷贝；回调在总线实现的分发上下文中**串行**执行（EspEventBus 为事件循环专属 task），约定回调不得阻塞、不得长耗时。
- 非阻塞语义：队列满时 `Post` 返回 `ESP_ERR_TIMEOUT` / `ESP_FAIL`，**不得阻塞生产者**（尤其设备回调 / 中断）。

## 2. 事件标识：base + id 两级（REQ-14③）

事件用 `(base, id)` 两级标识取代原「单一 16 位 id 空间」：

- `base`：表达来源 / 域（设备域各设备一个 base；应用域一个 base）。
- `id`：在 base 内从 0 起的具体事件。

订阅方视角为 `EventView{ base, id, payload }`（`event/include/event_types.h`）：

```cpp
struct EventView {
    esp_event_base_t base = nullptr;
    int32_t id = 0;
    const void* payload = nullptr;   // 仅本次回调期间有效；类型由 (base, id) 约定，须可平凡拷贝
};
```

通配符（对齐 esp_event 语义）：

- `kAnyEventId = -1`：`Subscribe(base, kAnyEventId, sub)` 订阅该 base 的**全部**事件（REQ-14③）。
- `kAnyEventBase = nullptr`：`Subscribe(kAnyEventBase, kAnyEventId, sub)` 订阅**所有域的全部事件**；状态机借此一次注册覆盖设备域与应用域（REQ-30④）。

## 3. 事件 base 统一发牌（event/include/event_bases.h + event/event_bases.cc）

`esp_event_base_t` 是 `const char*`，按**指针**比较，故 base 必须全局唯一、不能各编译单元各写一份。框架在 `event_bases.h` 统一 **DECLARE**、在 `event_bases.cc` 统一 **DEFINE** 全部**设备域** base：

| base | 来源 / 域 | 产事件设备 |
| --- | --- | --- |
| `kBoardEventBase` | D0 主板（板级输入语义事件 / 设备级故障，REQ-31） | `Board` |
| `kImuEventBase` | D2 IMU | `ImuDevice` |
| `kPmuEventBase` | D3 电源管理 | `PmuDevice` |
| `kNetworkEventBase` | D6 网络模组 | `NetworkDevice` |
| `kRtcEventBase` | D7 RTC / 定时 | `RtcDevice` |
| `kSystemEventBase` | 系统/启动域（自检完成等，框架启动流程） | `framework::App` |

不在上表的 base：

- 应用**服务**事件 base（`kAppEventBase`）由**主工程**声明与定义（OTA / 配网 / 云端会话 / 音乐 / 睡觉等应用语义不进框架）。
- 状态变化事件 base（`kStateEventBase`）由状态层声明（见 `docs/state-machine.md`）。

> 业务 / 板级**不得自造同义 base 变量**，避免两个「同名不同址」的 base。

## 4. 事件总线抽象与实现

`EventBus` 抽象（`event/include/event_bus.h`）：

```cpp
class EventBus {
public:
    static EventBus& Instance();                       // 进程内唯一单例取用点
    virtual esp_err_t Post(esp_event_base_t base, int32_t id,
                           const void* payload = nullptr, size_t size = 0) = 0;
    virtual esp_err_t Subscribe(esp_event_base_t base, int32_t id, Subscriber* sub) = 0;
    virtual esp_err_t Unsubscribe(esp_event_base_t base, int32_t id, Subscriber* sub) = 0;
    virtual esp_err_t PostFromIsr(esp_event_base_t base, int32_t id,
                                  const void* payload = nullptr, size_t size = 0);  // 默认退回 Post
};
```

两个实现：

- **`EspEventBus`**（`event/esp_event_bus.cc`，进程内默认且唯一）：基于 IDF `esp_event`。事件循环带专属 task（订阅回调串行、无并发）；`esp_event_post_to` 在库内**拷贝载荷**；同一事件可注册多个 handler（多订阅者各自完整收到）；`esp_event_isr_post_to` 提供中断安全投递（`CONFIG_ESP_EVENT_POST_FROM_ISR` 启用时；ISR 路径载荷上限 4 字节）。
- **`ImmediateBus`**（`event/include/immediate_bus.h`）：纯标准库同步实现，`Post` 时遍历全部匹配订阅者并同步逐个回调。用途：单元测试与不需要事件循环 task 的场景（正常运行用 `EspEventBus`）。

类型安全辅助（`event_bus.h`）：

```cpp
template <typename T>
esp_err_t PostPayload(EventBus& bus, esp_event_base_t base, int32_t id, const T& payload);
// 编译期护栏：T 必须可平凡拷贝（多订阅者按值拷贝，避免指针共享生命周期无主）

template <typename T>
const T* PayloadAs(const void* payload);   // 消费方按 (base,id) 约定取载荷类型
```

## 5. 订阅者（Subscriber）

```cpp
class Subscriber {
public:
    virtual void OnEvent(esp_event_base_t base, int32_t id, const void* payload) = 0;
};
```

- 回调在总线分发上下文中串行执行；**不得阻塞、不得长耗时**（会拖住该 bus 上的其它订阅者）。
- 状态机、`app::App`、业务模块均实现 `Subscriber` 以收事件。

## 6. 如何投递事件

设备侧经 `Device::Emit`（仅 `Base() != nullptr` 的产事件设备可用）：

```cpp
// 框架 device/device_base.h
template <typename T>
esp_err_t Emit(int32_t id, const T& payload);   // 带载荷，自动 PostPayload 经总线
esp_err_t Emit(int32_t id);                      // 无载荷重载
```

板级输入语义事件经 `Board::EmitInput`（板级实现内部调用，外部不能代为投递按键语义）：

```cpp
// 框架 device/board.h：板级输入归一后的语义事件
esp_err_t EmitInput(EventId id);                // id ∈ {kVoiceListening, kScreenToggle, kPowerOff, kFactoryReset}
esp_err_t EmitFault(int32_t code);              // 设备级故障（载荷 FaultInfo）
```

应用侧/装配方经总线单例或 `framework::App::Listen(base, sub)`（等价于 `Subscribe(base, kAnyEventId, sub)`）。

## 7. 如何订阅

```cpp
EventBus::Instance().Subscribe(base, id, sub);                 // 精确 (base, id)
EventBus::Instance().Subscribe(base, kAnyEventId, sub);        // 通配该 base 全部事件
EventBus::Instance().Subscribe(kAnyEventBase, kAnyEventId, sub); // 通配全部域
framework::App::Listen(base, sub);                             // 应用侧便捷入口
```

## 8. 诊断埋点

`EspEventBus` 与 `ImmediateBus` 的 `Post` 均打印 `evt` 日志：`base=... id=... size=...`，便于追踪事件流（仅打印，不改任何行为/契约）。

## 9. 约束 / 雷区

- **载荷必须可平凡拷贝**：多订阅者值语义，禁止传指针共享生命周期（`PostPayload` 编译期静态断言）。
- **回调不得阻塞**：否则拖住专属事件 task，影响同 bus 其它订阅者。
- **`OnEvent` 内不要做重活**：UI / 协议等跨任务动作应投递回主任务，不要直接在回调里执行。
- **base 必须全局唯一**：只在 `event_bases.h`/`event_bases.cc` 发牌；应用 base 只在 `main/include/app_events.h` 定义，严禁同义重复 base。
- **ISR 投递**：仅 `EspEventBus` 在 `CONFIG_ESP_EVENT_POST_FROM_ISR=y` 时可用，且载荷 ≤ 4 字节；否则退化为普通 `Post`（不应在中断上下文使用）。
