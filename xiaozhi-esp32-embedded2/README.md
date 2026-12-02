# xiaozhi-esp32-embedded2

全新的 ESP-IDF 固件工程（与 `xiaozhi-esp32-embedded` 互不干扰）。

本工程把 `specs/原始需求/device-state-machine.md` 的**设备 / 事件 / 状态**三件套拆成清晰的
三层：**框架（设备与事件总线）→ 板级（设备实现）→ 应用（状态机与业务）**。
业务服务（小智 xiaozhi 的 AI 聊天、OTA、配网、云端会话、音乐、闹钟、睡觉模式等）
后续在主工程 `main/` 中实现并依赖框架组件。

## 分层与依赖方向（REQ-13 / REQ-15）

| 层 | 位置 | 承载 |
| --- | --- | --- |
| 框架 | `components/framework/` | 事件总线（`EventBus` 抽象 + IDF `esp_event` 实现，**进程内唯一单例**：全局取用点 `EventBus::Instance()`，REQ-30）、设备抽象（`Device` / `Board` / D1–D10）、事件 base 发牌、板级声明宏、`CreateBoard()` 弱兜底、**状态机机制与设备级通用状态**（业务态由应用在 `MainState` 扩展区定义）、**W 轴（WiFi 链路）设备事实**（`framework::WifiState` + `DeviceCtx.wifi`，REQ-24）、**应用入口基类**（`framework::App`：默认装配 + 四个扩展点，REQ-32） |
| 板级 | `components/board_qemu/`、`components/board_waveshare_amoled_175c/` | 设备适配器实现、**板级输入源自持 + 板内归一**（物理信号 / 控制台命令 → 语义事件 `framework::Board::EventId` 并直接广播，REQ-31）、`CreateBoard()` 强定义 |
| 应用 | `main/` | 业务态扩展（框架扩展区定义 `constexpr framework::MainState` 状态常量）+ 业务上下文派生（`app::DeviceCtx : framework::DeviceCtx`，与基类同名分处两命名空间，REQ-35）、**云端会话（C 轴）状态与网络轴状态机**（`app::CloudState` / `NetState` / `NetCtx` / `NetStateMachine`，REQ-24）、状态相关方向判定（如熄屏态唤起 = 亮屏，REQ-31）、应用**服务**事件域（`kAppEventBase`）、**重载应用入口**（`app::App : framework::App`：经扩展点换成派生上下文 / 派生状态机并追加应用侧监听，REQ-32） |

依赖方向（强制）：`main → board_<x> → framework`；框架与板级**不得**依赖 `main/`。

## 目录结构

```
.
├── CMakeLists.txt            # 工程根：选板变量 BOARD + COMPONENTS 过滤 + 合并选中板默认值（REQ-19）
├── sdkconfig.defaults        # 项目级默认配置（目标芯片等；**不含板特有参数**）
├── components/
│   ├── framework/            # 框架组件：**定义设备、事件总线与状态机机制（含设备级通用状态）**（板级无关，REQ-12 / REQ-13 / REQ-22）
│   │   ├── CMakeLists.txt
│   │   ├── event/                     # 事件层：**声明与实现就近聚合**（REQ-16）
│   │   │   ├── include/               #   声明（INCLUDE_DIRS: event/include，引用为裸名）
│   │   │   │   ├── event_base.h       #   esp_event base 类型（复用 IDF esp_event_base.h）
│   │   │   │   ├── event_types.h      #   EventView（base + id + 载荷视图）
│   │   │   │   ├── event_bus.h        #   EventBus 抽象 + Subscriber + EventBus::Instance() 取用点 + 载荷辅助
│   │   │   │   ├── immediate_bus.h    #   同步实现（可直接实例化的独立实现，供测试用）
│   │   │   │   ├── esp_event_bus.h    #   IDF esp_event 实现（全局默认）
│   │   │   │   └── event_bases.h      #   设备事件 base 统一发牌（DECLARE）
│   │   │   ├── event_bases.cc         #   设备事件 base 唯一定义（DEFINE）
│   │   │   ├── esp_event_bus.cc       #   EspEventBus 实现
│   │   │   └── event_bus.cc           #   **全局唯一总线单例**（EventBus::Instance()，REQ-30）
│   │   ├── device/                    # 设备层（与 include/ 平级）
│   │   │   ├── device_base.h          # Device：Base() / Emit（经全局唯一总线投递；无状态依赖）
│   │   │   ├── board.h                # D0 主板：板级输入语义事件 kVoiceListening / kScreenToggle /
│   │   │   │                          #   kPowerOff / kFactoryReset / kSkip / kConfirm + kFault（REQ-31 / REQ-41③）
│   │   │   ├── board_declare.h        # 板级公共 API：FRAMEWORK_DECLARE_BOARD 宏
│   │   │   ├── board.cc               # CreateBoard() 弱兜底（声明与实现同处 device/）
│   │   │   ├── touch.h … lamp.h       # D1–D10 抽象设备（Imu/Pmu/Network/Rtc 产硬件事实事件）
│   │   │   └── devices.h / device_manager.h
│   │   ├── state/                     # 状态层（REQ-22：状态机机制 + 设备级通用状态，声明与实现就近聚合）
│   │   │   ├── include/               #   声明（裸名）：main_state / wifi_state / charger_state /
│   │   │   │                         #     music_state / device_context / state_machine（类化，REQ-27）/
│   │   │   │                         #     state_change（REQ-25；回调出口与发布器已并入 StateMachine）
│   │   │   │                         #   wifi_state.h 只含 W 轴 framework::WifiState（设备事实，REQ-24 / REQ-29 按域命名）
│   │   │   └── state_machine.cc / provision.cc / wifi_state.cc / charger_state.cc / music_state.cc / state_change.cc
│   │   └── app/                       # 入口层（REQ-32：应用入口基类，声明与实现就近聚合）
│   │       ├── include/               #   声明（裸名）：app.h
│   │       │   └── app.h              #   framework::App：Init() 固定顺序装配（上下文 → 状态机 →
│   │       │                          #     应用侧监听 → 板级）+ 四个扩展点（CreateContext /
│   │       │                          #     CreateMainStateMachine / SetupEventListeners / CreateBoardInstance）
│   │       └── app.cc                 #   默认装配编排 + Listen() 便捷订阅 + 自有实例释放
│   ├── board_qemu/                # 板级组件：QEMU 虚拟板
│   │   ├── CMakeLists.txt         #   进构建即已选中：无条件注册板级源（WHOLE_ARCHIVE）
│   │   ├── Kconfig                #   板特有参数定义（CONFIG_BOARD_QEMU_*）
│   │   ├── sdkconfig.defaults     #   板特有参数取值（构建时合并进主 sdkconfig）
│   │   ├── include/               #   声明头（INCLUDE_DIRS: include，引用为裸名）
│   │   │   ├── config.h           #   取值层：CONFIG_* → BOARD_* 宏
│   │   │   └── qemu_devices.h     #   各设备适配器类声明（实现分散到同名 .cc）
│   │   └── qemu_board.cc          #   实现与声明分离：.cc 留组件根
│   └── board_waveshare_amoled_175c/  # 板级组件：Waveshare 1.75C 真机板（同上含 include/ 声明头）
└── main/                     # 主工程（应用）：应用入口 + 业务扩展（AppStateMachine）+ 服务事件域
    ├── CMakeLists.txt
    ├── main.cc               # 入口函数（REQ-33④：**零类定义**）：只做「new app::App() + Init() + 取用打印」，
                              #   装配（实例创建 / 订阅 / 板级初始化）由 framework::App::Init() 编排；
                              #   总线为全局单例，无需创建与注入；按键不由装配方触发，REQ-31⑤
    ├── include/              # 顶层声明头（INCLUDE_DIRS: include，引用为裸名；REQ-36 统一入 include/）
    │   ├── application.h       #   应用入口类（REQ-32 / REQ-33② / REQ-34）：`app::App : framework::App` ——
    │   │                       #   以成员持有唯一上下文（app::DeviceCtx）/ 派生状态机（AppStateMachine）/
    │   │                       #   网络轴状态机 / 状态变化订阅者，并在三个扩展点中交回框架。
    │   │                       #   命名约束：文件名**不得**为 app.h（框架入口基类头即 app.h，REQ-33③）
    │   └── app_events.h        #   应用**服务**事件域（只保留 base 作扩展点：输入语义事件已归设备域，
    │                           #   REQ-31④；后续 OTA / 配网 / 音乐 … 在此追加 id）
    ├── application.cc        # 实现与声明就近聚合（REQ-36：声明入 include/、实现留 main/ 根）
    ├── app_events.cc
    ├── ota/                  # 应用**功能模块**（每个功能模块独立建目录；当前为 OTA / 云端配置，
    │                        #   后续云端会话 / 音乐 … 各自建 main/<module>/ 目录）
    │   ├── include/          #   声明（INCLUDE_DIRS: ota/include，引用为裸名）
    │   │   └── ota_service.h  #  app::OtaService：网络就绪后取 ws 配置并启动 WS（ota 流程 REQ-*）
    │   └── ota_service.cc    #   经板级 NetworkInterface 请求服务端 OTA 接口，解析 websocket.url/token
    └── state/                # 应用侧状态扩展（REQ-22：业务态 + 业务上下文；REQ-24：网络轴/云端会话）
        ├── include/            #   声明（INCLUDE_DIRS: state/include，引用为裸名；REQ-26）
        │   ├── app_states.h        #   6 个业务态：constexpr framework::MainState 常量 + app::ToString
        │   ├── app_device_context.h #  struct DeviceCtx : framework::DeviceCtx { chat_phase; main_saved; NetCtx net; }
        │   ├── app_state_machine.h #   应用主轴状态机：AppStateMachine（继承框架 StateMachine，覆写 NextState；
        │   │                       #   板级语义事件 → 二级业务态 + 基类兜底，REQ-31③ / REQ-33①）
        │   ├── app_net_state.h     #   云端会话 C 轴：CloudState / NetState / NetCtx / NetStateMachine（REQ-28⑤）
        │   └── app_state_change_listener.h #  状态变化订阅者（REQ-25：业务按状态组织行为的 entry / exit action 落点）
        ├── app_states.cc       #   实现与声明就近聚合（与 framework/state/ 同约定，REQ-16 / REQ-26 / REQ-33①）
        ├── app_state_machine.cc
        ├── app_net_state.cc
        └── app_state_change_listener.cc
```

> **板级 = 独立组件，板特有配置随组件走（REQ-12 / REQ-19）**：每个板级是 `components/` 下的一个
> 独立 ESP-IDF 组件（与 `framework` 平级），框架组件**不含任何板级代码 / 板级目录 / 板型选项**。
>
> **新增一块板的最小改动**：① 新建 `components/board_<x>/`（`CMakeLists.txt` + `Kconfig` +
> `sdkconfig.defaults` + `include/config.h` + `include/<x>_devices.h` + `<x>_board.cc` 等 `.cc`，
> 文件末尾 `FRAMEWORK_DECLARE_BOARD(<X>Board)`；**声明头一律入 `include/`，`.cc` 留组件根**）；
> ② 把工程根 `CMakeLists.txt` 的 `BOARD` 改为 `<x>`。**框架组件零改动、主工程 sdkconfig 零改动。**
>
> **启用哪块板（REQ-19）**：由工程根 `CMakeLists.txt` 的单一变量 `BOARD` 决定
> （可用 `XIAOZHI_BOARD` 环境变量临时覆盖）。它派生出两件事：
> - `COMPONENTS` 过滤——**只把选中板组件纳入构建**（未选中板不编译，其 `Kconfig` 也不加载，
>   故板间参数符号天然隔离）；
> - `SDKCONFIG_DEFAULTS` 追加——**只合并选中板的板级默认值**进主 sdkconfig，
>   主工程 `sdkconfig` / Kconfig **不承载任何板特有参数**。
>
> 板特有参数的「定义→取值→使用」链路：`components/board_<x>/Kconfig`（`CONFIG_BOARD_<X>_*`）
> → `components/board_<x>/sdkconfig.defaults`（取值）→ 构建时合并进 sdkconfig →
> `components/board_<x>/include/config.h` 映射为 `BOARD_*` 宏供板级代码使用。
>
> 链接语义：被选中板级组件以 `WHOLE_ARCHIVE` 注册，保证其 `CreateBoard()` 强定义确定性
> 覆盖框架 `device/board.cc` 的弱兜底。

## 设计要点

- **事件总线（REQ-14 / REQ-30）**：`framework::EventBus` 抽象 + `EspEventBus`（IDF `esp_event`）实现；
  总线为**进程内唯一单例**，经 `EventBus::Instance()` 全局取用（首次取用时惰性创建，定义见
  `components/framework/event/event_bus.cc`），设备投递、状态机订阅 / 广播与装配方订阅均直接取用它，
  **不再注入总线指针**（原 `Device::AttachBus` / `Board::AttachBus` / `StateMachine::AttachBus` 链路已删除）。
  另有 `ImmediateBus` 作为纯标准库同步实现（可直接实例化的独立实现，供测试用）。
  `EspEventBus` 直接复用 IDF 能力：`esp_event_post_to` 在**库内部拷贝载荷**（订阅者无需
  关心生产者对象存活）、同一事件可注册**多个 handler**（多订阅者各自完整收到）、
  事件循环带专属 task（订阅回调**串行**执行、无并发）、`esp_event_isr_post_to` 提供
  中断安全投递、`esp_event_dump()` 提供 rx/dropped 可观测性。
- **事件标识为 base + id 两级（REQ-14③）**：设备域每台产事件的设备一个 base
  （框架统一发牌，`event/include/event_bases.h` + `event/event_bases.cc`），应用域一个
  `kAppEventBase`（主工程声明，`main/include/app_events.h` + `main/app_events.cc`）。
  订阅「某设备全部事件」= `Subscribe(base, kAnyEventId, sub)`。
- **设备只报硬件事实（REQ-15）**：**子设备**的事件是「充电器插入」「链路断开」「姿态抖动」
  这类**事实**；设备层不依赖任何状态类型。
- **板级输入在板内消化（REQ-31）**：按键**不再**经「逻辑键被按下」硬件事实事件中转 ——
  板级自持输入源（真机 GPIO / 触摸中断、QEMU 控制台 REPL），在**板级实现内部**把
  「物理信号 → 语义事件」归一并经 protected `Board::EmitInput()` 直接广播
  （`kBoardEventBase` 上的 `kVoiceListening` / `kScreenToggle` / `kPowerOff` / `kFactoryReset`
  / `kSkip` / `kConfirm`；后两项是配网 / 绑定停留态的跳过 / 确认输入，REQ-41③）。
  板级**仍不感知状态**（REQ-15①）：只按「哪个键 / 哪种手势 / 哪条控制台命令」决定语义。
- **状态相关的方向判定在主工程（REQ-31③）**：如「熄屏态下唤起键应亮屏回 idle 而非进入 AI
  聊天」由 `AppStateMachine::NextState` 读当前主状态判定（原主工程「语义归一」中间层 ——
  逻辑键码路由文件与订阅者 —— 已随 REQ-31 删除）。应用**服务**语义（OTA / 配网 / 云端会话 / 音乐 / 睡觉 …）仍走
  主工程应用事件域 `kAppEventBase`。
- **状态机是可继承的类（REQ-27 / REQ-28）**：`framework::StateMachine`（`components/framework/state/`）
  自身即总线订阅者（在 `Init()` 内以通配 `(kAnyEventBase, kAnyEventId)` **自订阅**，一次覆盖设备域与应用域），
  且**实例由应用持有**（`main/main.cc` 的 `app::App` 入口类以成员声明 `AppStateMachine sm_{ctx_}`，
  REQ-32；框架不设状态机单例 ——
  **单例的是总线，不是状态机 / 上下文**：`StateMachine::GetInstance()` 与全局 `DeviceCtx` 仍被禁止）；
  应用以子类覆写 `virtual MainState NextState(const EventView&)` 扩展业务状态，末行
  `return framework::StateMachine::NextState(ev);` 交回框架基类兜底。
  框架基类的**默认迁移实现**只做「设备域事实 → 设备级信息」投影（`kChargerIn/Out` → `charger`、
  `kNetworkUp/Down` → `wifi`、`kBatt` → `soc`、`kFault` → `kFault`）与「未匹配保持当前态」，
  **零应用语义**。网络轴（云端会话）同构：`app::NetStateMachine`（应用侧自定义类，不继承框架基类）。
  UI / LED / 服务仍可各自订阅**同一事件**并各自完整收到（多订阅者广播）。
- **上下文唯一 ⇒ 查询不传参（REQ-28）**：系统只有一份 `app::DeviceCtx`，由主工程创建并注入状态机
  （状态机只引用不拥有），故 `sm.GetMain()` / `sm.GetCharger()` / `sm.ResolveView()` /
  `net_sm.GetState()` 一律**无参**。
- **状态变化事件（REQ-25）**：状态机在 `PostEvent` 的**唯一写回点**检测「状态是否真的变了」，并在
  **直接**投成 `kStateEventBase / kMainStateChanged` 事件（经 `EventBus::Instance()`；载荷 `MainStateChange`
  含变化前后 + 一级/二级两侧取值）—— 原「回调出口 + 独立发布器」两层已并入类内。
  业务因此可按「状态」而非「事件」组织行为（entry / exit action 落点示例见
  `main/state/include/app_state_change_listener.h`），取代「把所有业务塞进唯一全局迁移处理器」或
  「各业务模块各自重放事件推导状态」。
  **硬约束**：该 base 只订阅到业务订阅者；状态机虽因通配自订阅也会收到它，但 `StateMachine::OnEvent`
  对其**早返回**，从机制上杜绝自激 / 递归（REQ-25④）。事件与状态是两个维度 ——
  瞬态信号（按键 / 电池上报 / 定时到点）仍走事件订阅。
- **网络/云端状态归属（REQ-24）**：按原始需求 §13 边界表——`EV_NETWORK_*`（含 WiFi）由**网络模组**产出，
  驱动框架的 W 轴设备事实 `framework::WifiState`（`framework::DeviceCtx.wifi`）；`EV_CLOUD_*` 由
  **云端会话管理**（应用服务模块）产出，驱动主程序的 C 轴 `app::CloudState`。双轴派生的
  `app::NetState` 需同时读两层字段，故与网络轴上下文 `app::NetCtx`、状态机 `app::net_sm_*` 一并归主程序。
- **状态机的迁移表由子类覆写**（REQ-27）：设备级主轴 `AppStateMachine::NextState()`、
  网络轴 `app::NetStateMachine::NextState()`；未匹配时框架基类 / 默认实现保持当前态（恒等行为），
  框架不含任何 xiaozhi 业务实现。
- **状态机入参**：`StateMachine::PostEvent(EventView{base, id, payload})` —— `EventView`
  与总线订阅回调同构；载荷类型由 `(base, id)` 约定（产生方设备头内定义）。
- **应用入口基类（REQ-32）**：`framework::App`（`components/framework/app/`）把「唯一上下文 +
  主轴状态机（含自订阅）+ 应用侧事件监听 + 板级」的装配收拢为**一步**，`main` 只做
  「创建入口实例 + `Init()`」。四个扩展点供应用重载：`CreateContext()`（换成派生上下文）、
  `CreateMainStateMachine()`（换成派生状态机）、`SetupEventListeners()`（追加应用侧订阅者，
  经 `App::Listen()`）、`CreateBoardInstance()`（自定义板级）。扩展点**返回 `nullptr` = 用框架
  默认**（基类创建并持有、析构释放），**返回实例 = 借用**（子类自持）—— 两条路径互斥，
  故任一时刻只有一份上下文与一份主轴状态机（REQ-28① 不被破坏）。
  应用侧示例见 `main/main.cc` 的 `app::App : framework::App`。
- **无平台双态**：本工程只在 ESP-IDF（含 QEMU 虚拟板）下构建，代码中**不使用**
  `#ifdef ESP_PLATFORM` 之类的"双平台"分支（那会让类型与真机不一致、并使条件编译掉的
  实现产生"语法校验通过"的假绿）。验证以 `idf.py build` 为准。

## 构建与验证

```bash
. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'   # 编译/运行 QEMU 只需 IDF 环境
idf.py set-target esp32s3
idf.py menuconfig        # 板特有参数在 “Board: <板名> (board_<board>)” 菜单下；选板不在这里
idf.py build             # 权威验证：必须通过并产出 build/embedded2.bin
```

切换板级：改工程根 `CMakeLists.txt` 的 `BOARD`，或临时用环境变量覆盖
（`XIAOZHI_BOARD=waveshare_amoled_175c idf.py build`），随后重新 `idf.py build`，
并断言工厂唯一：

```bash
xtensa-esp32s3-elf-nm -C build/embedded2.elf | grep CreateBoard   # 期望：唯一且类型为 T（强符号）
```

> IDE / 单文件快速检查：`idf.py build` 会生成 `build/compile_commands.json`，
> 交给 clangd 或直接复用其中的真实编译参数；不要另造一套「无 ESP 平台」的校验参数
> （那会跳过条件编译掉的实现，产生误导性的通过结果）。
