# 接口设计（xiaozhi-esp32-embedded2-api）：app-manager 应用管理组件

> 宪法符合性：通过（遵循 `xiaozhi-esp32-embedded2/AGENTS.md` 分层 `main→board→framework`；未引入自研基础设施；接口为 C++ 头文件契约，非 HTTP）。
> 本份是 app-manager 在 embedded2 子工程的**接口契约唯一定义处**；`data-model.md` 承载状态结构，`spec.md` 承载需求与不变量。

## C-0 对外契约 / 内部模块边界
- app-manager 是 `main/` 内的「应用框架层」（`main/app/`），**不对外暴露网络接口**；契约形式为 C++ 头文件的类接口与生命周期语义。
- 对外耦合边界：仅依赖 `framework`（状态机/事件总线/`MainState`）；被 `main/application.cc`（`app::App`）装配消费。板级（`board_<x>`）与 framework 不依赖本层（依赖方向 `main→board→framework` 不变）。
- 内部模块：`AppManager`（编排者）↔ `Application` 抽象基类 ↔ `ClockApp`/`XiaozhiApp`（适配实现）。

## C-1 必填接口（用途 / 语义 / 覆盖 AC）

### C-1.1 `app::Application` 抽象基类（F-2）
- 用途：所有应用（clock/xiaozhi/…）统一生命周期契约，由 AppManager 经 Pause/Start/Stop/Resume 编排。落点：`main/app/include/app_interface.h`。
- 接口（纯虚）：
  - `virtual esp_err_t Init() = 0;` 一次性初始化（框架就绪后由 AppManager/app::App 调用一次）
  - `virtual esp_err_t Start() = 0;` 进入/激活前台
  - `virtual esp_err_t Stop() = 0;` 退出（释放资源）；**仅应用自身调用，管理器永不调用**
  - `virtual esp_err_t Pause() = 0;` 让出前台、转后台（保留恢复能力）
  - `virtual esp_err_t Resume() = 0;` 从后台回前台（前置必为 Pause）
  - `virtual framework::MainState State() const = 0;` 对应运行子态（注册表键）
- 语义边界：Start 与 Resume 都进前台，区别在来源（新应用/恢复）；Pause 与 Stop 都离前台，区别在是否保留恢复能力。Stop 归属应用内部（F-5）。
- 覆盖 AC：AC-3（六方法齐备 + 两适配类实现 + 各自 State 语义化 + 各自实现 Stop）。
- 变更记录：2026-09-26 新增；2026-10-20 归并至本组件 F-2；2026-10-20 接口头由 `application.h` 改名 `app_interface.h`（偏差③，避免与 `main/include/application.h` 裸名冲突）。

### C-1.2 `app::AppManager`（F-3/4/5/6/7）
- 用途：运行子态之间切换的统一编排者。落点：`main/app/include/app_manager.h` + `app_manager.cc`。
- 接口：
  - `void Register(framework::MainState state, Application* app);` 注册（同态覆盖，幂等）
  - `void OnStateChange(framework::MainState from, framework::MainState to);` 状态变化入口（由 app::App 在 kMainStateChanged 时调用）
  - `esp_err_t StartDefault(framework::MainState entry);` 按默认入口态启动首个应用（等价 `OnStateChange(kRunning, entry)` 特化，`previous_=nullptr`）
  - `Application* current() const;` / `Application* previous() const;`
- 算法不变量（OnStateChange）：
  - `to == previous_` ⇒ 仅 `next->Resume()`、`previous_=nullptr`（前台应用已自 Stop 退出，F-5）
  - `to` 有注册且 ≠ previous ⇒ `current_->Pause()` + `next->Start()`、`previous_=current_`、`current_=next`（F-4）
  - `to` 无注册 ⇒ `current_->Pause()`、`current_=nullptr`、`previous_` 不变（F-6）
  - 管理器**永不调用 Stop**；对"切新应用"与"前台退出"统一处理（F-4/F-5）
- 覆盖 AC：AC-1/AC-2（入口态经 `RunningEntryState` 取得并传入 `StartDefault`）、AC-4/AC-5（双句柄+注册表）、AC-6（切换）、AC-7（退出恢复）、AC-8（非应用态）、AC-9（默认应用）。
- 变更记录：2026-09-26 新增；2026-10-20 归并至本组件 F-3~F-7。

### C-1.3 应用适配实现（F-8）
- `app::ClockApp : app::Application, framework::Subscriber`（落点 `main/clock/clock_app.{h,cc}`）：`State()=kClock`；`Start/Resume→EnableForeground`（起 1Hz 刷新）；`Pause/Stop→DisableForeground`。
- `app::XiaozhiApp : app::Application, framework::Subscriber`（落点 `main/xiaozhi/xiaozhi_app.{h,cc}`）：`State()=kAiChatting`；`Start/Resume→StartChat(pending_wake_word_)`；`Stop/Pause→StopChat`；内部 `IdleTimerCb` 自 `StopChat()`+投 `kXiaozhiIdleTimeout` 迁回 `kClock`（印证 F-5）。
- 覆盖 AC：AC-3、AC-10（散落编排移除、超时自退出+投迁回事件）。
- 变更记录：2026-09-26 新增；2026-10-20 归并至本组件 F-8。

## C-2 编排（app::App 装配，F-8）
- `app::App::SetupEventListeners`：Init+Register 两应用；`OnEvent` 收到 `kMainStateChanged` 转交 `AppManager::OnStateChange`；检测开关保留状态级 `SyncDetection`（偏差①，未移入应用）。
- 覆盖 AC：AC-10。

## C-3 内部模块降级（呈现层共存边界，F-10/F-11）
- `app::App::EnterDigitalHuman("on")` 接管边沿特判：`fg->State()==kAiChatting` 时不 `Pause`、不记 `human_paused_app_`；交还只 `Resume` 记录过的应用。会话启停只归 AppManager。
- 覆盖 AC：AC-11/AC-12/AC-13/AC-14/AC-15。
- 变更记录：2026-10-15 同源追加；2026-10-20 归并至本组件 F-10/F-11。
