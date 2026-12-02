# docs/app-manager.md — 应用生命周期管理（应用框架层）

> 配套 `AGENTS.md`「应用框架层」分文档。本文是**应用开发者接入规范**：所有在 `main/` 下新增 / 改造「前台应用」的开发者**必须遵守**本文约定的接口、生命周期语义与共存边界。
> 权威需求与验收口径见 `specs/specs/app-manager/`（`specify/spec.md` F-1~F-11 / `requirements.md` / `review/review.md`）；本文只沉淀**必须遵守的工程纪律**，不重复需求描述。

## 0. 定位与分层

- 应用管理的目标：把散落在 `app::App::OnEvent` 的应用启停编排，统一收口为 **「应用公共接口（`Application`）+ 应用管理器（`AppManager`）」** 两层。主应用只维护 `current_`（前台）/ `previous_`（被暂停的后台）两个句柄，切换统一经 `Pause/Start/Resume`。
- 分层落点：`main/app/` 属于 `main/` 内的「应用框架层」，**不对外暴露网络接口**，契约形式为 C++ 头文件。依赖方向维持 `main → board_<x> → framework` 不变；`main/app/` 仅依赖 `framework`（状态机 / 事件总线 / `MainState`），被 `main/application.cc`（`app::App`）装配消费；框架与板级不反向依赖本层。
- 不变量：**状态机（`AppStateMachine`）仍是「该去哪个态」的唯一事实源**；`AppManager` 只消费运行子态之间的切换，不感知「迁入 / 退出」语义。

## 1. 核心文件落点（以代码实况为准）

| 文件 | 职责 |
| --- | --- |
| `main/app/include/app_interface.h` | `app::Application` 抽象基类（应用公共接口） |
| `main/app/include/app_manager.h` + `app_manager.cc` | `app::AppManager`（编排者） |
| `main/clock/clock_app.{h,cc}` | `app::ClockApp : app::Application`（钟表，态 `kClock`） |
| `main/xiaozhi/xiaozhi_app.{h,cc}` | `app::XiaozhiApp : app::Application`（小智会话，态 `kAiChatting`） |
| `main/sleep/sleep_app.{h,cc}` | `app::SleepApp : app::Application`（睡眠态，态 `kSleepMode`） |
| `main/include/boot_config.h` | 开机入口态配置（**唯一映射点**，全树只读） |
| `main/application.cc` | `app::App` 装配：`SetupEventListeners` 注册应用 + `OnEvent` 转交 `OnStateChange` |

> **命名纪律**：应用公共接口头取 `app_interface.h`（**不是** `application.h`），以免与 `main/include/application.h`（`app::App` 入口类）裸名冲突。

## 2. 应用公共接口 `app::Application`（强制契约）

所有应用（clock / xiaozhi / sleep / 新增应用）**必须**继承并实现以下纯虚方法，并暴露其对应的运行子态：

```cpp
namespace app {

class Application {
public:
    virtual ~Application() = default;
    virtual esp_err_t Init() = 0;                       // 一次性初始化（注册期调用一次，框架就绪后）
    virtual esp_err_t Start() = 0;                      // 进入 / 激活前台（新应用）
    virtual esp_err_t Stop() = 0;                       // 退出（释放资源）—— 仅应用自身调用
    virtual esp_err_t Pause() = 0;                      // 让出前台、转后台（保留恢复能力）
    virtual esp_err_t Resume() = 0;                     // 从后台回前台（前置必为 Pause）
    virtual framework::MainState State() const = 0;     // 对应运行子态（注册表键）

    virtual void ReleaseHeavyResources() {}             // 内存预算钩子（20261025）：默认空操作
    void SetApp(framework::App* app) { app_ = app; }    // 注入入口，供取板级 / 显示能力
protected:
    framework::App* app_ = nullptr;                     // 借用，不持有
};

}  // namespace app
```

### 生命周期语义边界（必须遵守）

| 方法对 | 相同点 | 区别 |
| --- | --- | --- |
| `Start` vs `Resume` | 都让应用进入前台 | 来源不同：`Start` = 进入**新**应用；`Resume` = 被暂停的后台应用**回**前台 |
| `Pause` vs `Stop` | 都让应用离开前台 | 是否保留恢复能力：`Pause` 保留（后台驻留）；`Stop` 不保留（退出 / 销毁） |

- **`Stop` 归属硬约束（F-5）**：`Stop` **由应用自身在决定退出时主动调用**（如 `XiaozhiApp` 内部空闲超时），**`AppManager` 永不调用 `Stop`**。任何应用都不得在自身 `Pause` 路径里调用 `Stop`，也不得要求管理器代为退出。
- 生命周期方法须**可重入安全**：重复进入同一态不得重复起节拍 / 重复建链路（由应用自身保证）。
- 实现约定参照现有应用：`Start/Resume` 进入前台（起刷新 / 起会话），`Pause/Stop` 离开前台（停刷新 / 停会话），`State()` 返回该应用专属的运行子态常量。

## 3. 应用管理器 `app::AppManager`（编排者）

```cpp
namespace app {

class AppManager {
public:
    void Register(framework::MainState state, Application* app);  // 注册：同态覆盖（幂等）
    void OnStateChange(framework::MainState from, framework::MainState to);  // 状态变化入口
    esp_err_t StartDefault(framework::MainState entry);          // 按入口态启动首个应用
    Application* current() const;     // 当前前台应用
    Application* previous() const;    // 上一个（被暂停的后台）应用
private:
    std::map<framework::MainState, Application*> registry_;
    Application* current_ = nullptr;
    Application* previous_ = nullptr;
};

}  // namespace app
```

### `OnStateChange(from, to)` 算法（三分支，F-4/5/6）

```
if (next == current_) return;            // 已是前台，忽略（含 StartDefault 后幂等状态变化）
if (next != nullptr && next == previous_) {
    // 回到上一个应用（前台已自 Stop 退出，F-5）：仅 Resume 后台应用，不调 Pause/Stop
    next->Resume();
    current_ = next; previous_ = nullptr;          // 退出应用不进 previous
} else if (next != nullptr) {
    // 进入新应用（F-4）：暂停前台 + 启动新应用
    if (current_ != nullptr) current_->Pause();
    next->Start();
    previous_ = current_; current_ = next;
} else {
    // 进入非应用态（F-6）：暂停当前、current_ 置空、previous_ 不变
    if (current_ != nullptr) { current_->Pause(); current_ = nullptr; }
}
```

要点：
- 管理器**永不调用 `Stop`**；对「切新应用」与「前台应用退出」**统一处理**（离开前台一律 `Pause`，进入据 `to==previous` 走 `Resume` 或 `Start`）。
- 退出与迁移须**原子耦合**：应用内部 `Stop` 后**必须**投迁移事件迁回后台应用态，避免 `current_/previous_` 句柄悬空。
- `StartDefault(entry)` 等价特化：`registry_[entry]->Start()`、`previous_=nullptr`（首次进入无后台应用）；实际入口应用由 `app::App` 收到 `kBootComplete → 入口态` 的 `kMainStateChanged` 经 `OnStateChange` 启动。

## 4. 呈现层共存边界（会话应用特判，硬约束 F-10/11）

- **会话应用的启停只归 `AppManager`**：呈现层（数字人 / 小猫）**不得直接停用会话应用**（`XiaozhiApp`，态 `kAiChatting`）。
- `App::EnterDigitalHuman("on")` 接管边沿已实现特判：

```cpp
Application* fg = app_manager_.current();
if (fg != nullptr && fg->State() != app::kAiChatting) {
    fg->Pause();
    human_paused_app_ = fg;
    // 内存预算：接管前先让被暂停前台交还大块常驻资源（如时钟皮肤 ~1.3MB）
    fg->ReleaseHeavyResources();
}
// fg 为会话态时不 Pause、不记 human_paused_app_（小猫即会话的呈现面，二者共存）
```

- 交还（`"off"`）只 `Resume` 记录过的 `human_paused_app_`，且**仅当被暂停者仍是当前前台**（`paused == app_manager_.current()`）才 Resume，避免与会话应用争抢帧缓冲。
- **新增 / 改造呈现层路径时**：凡涉及「暂停前台应用」的边沿，**必须**保留上述会话态特判，不得让临时接管 / 交还动作停掉会话。

## 5. 运行入口态配置（boot_config.h 唯一映射点，F-1）

- 开机默认进入的应用态由 `main/include/boot_config.h` 的 `app::kBootEntryAiChat` 常量决定（当前硬编码 `false` ⇒ 默认进入钟表态；`true` ⇒ 默认进入 AI 会话态）。
- **唯一映射点约束**：该开关（及对应的入口态判定）全树**只此一处定义**，其余代码**只读**该常量，不得散落同类判断；两条分支路径都参与编译（普通 `if` 读取，一次构建即覆盖语法检查）。
- 入口应用的实际启动仍由状态机 `RunningEntryState()` + `AppManager::OnStateChange` 统一驱动，本常量只决定「入口态初值」。

## 6. 如何新增一个应用（强制接入步骤）

新增任何前台应用（如闹钟、音乐、游戏…）**必须**按以下步骤接入，否则会破坏单一前台编排：

1. **定义运行子态**：在应用域（`[kUserStateBase, ...)`）新增 `constexpr framework::MainState` 常量（如 `app::kAlarm`），**不要**改动 `AppStateMachine` 迁移表与既有 `MainState` 枚举（框架不感知业务语义，仅应用覆写 `NextState` 处理该态迁移）。
2. **实现 `app::Application` 子类**：在 `main/<module>/` 新建 `<module>_app.{h,cc}`，继承 `app::Application`，实现全部纯虚方法（`Init/Start/Stop/Pause/Resume/State`），`State()` 返回第 1 步的常量。按需重写 `ReleaseHeavyResources()`（若有大块常驻资源）。
3. **生命周期语义自洽**：在自身 `Start/Resume` 进入前台、`Pause/Stop` 离开前台；若应用会自行退出（如超时），在内部调 `Stop()` 并**投迁移事件**迁回目标后台态（通常是 `kClock`）。**绝不在 `Pause` 路径调 `Stop`。**
4. **在 `app::App::SetupEventListeners` 注册**：先 `xxx_app_.Init()`，再 `app_manager_.Register(<态常量>, &xxx_app_)`。注册须幂等（同态覆盖），不依赖注册顺序。
5. **状态驱动启停**：应用启停一律由状态机迁移 → `kMainStateChanged` → `AppManager::OnStateChange` 驱动；**不要在 `app::App::OnEvent` 里内联编排应用启停**（如直接 `StartChat/StopChat`），也不要在 `app::App` 中散落检测开关随状态开合的手工调用（检测开关保留为 `app::App` 的**状态级**判定 `SyncDetection`，因非应用态同样需开启）。
6. **呈现层共存**：若该应用会被数字人接管，确认其不属于「会话应用特判」豁免范围；非会话前台照旧允许被 `EnterDigitalHuman` 暂停（无需特殊改动）。

## 7. 约束与雷区（清单）

- **不要**在 `AppManager` 里调用 `Stop`；退出只由应用内部触发。
- **不要**在 `app::App::OnEvent` 内联编排应用启停；切换统一经 `AppManager::OnStateChange`。
- **不要**改动 `AppStateMachine` 迁移表 / `MainState` 枚举；新增运行子态走应用域 `constexpr` 常量。
- **不要**引入多级应用栈或动态插件加载；应用实例在 `app::App` 内**静态持有并注册**（仅 `current_` + 单 `previous_` 两槽）。
- **不要**让呈现层直停会话应用（`kAiChatting`）；接管边沿的会话态特判不得删除。
- **不要**散落开机入口态判断；`boot_config.h` 是唯一映射点。
- **不要**反转依赖方向：`main/app/` 可依赖 `framework`，但框架 / 板级不得反向 `#include` 主工程头。
- **不要**改动 `managed_components/`、IDF 自身或第三方组件来绕过上述约束。

## 8. 验证方式

- **编译**：在 `xiaozhi-esp32-embedded2/` 内 `idf.py build`（QEMU 目标）通过；`main/app/` 已纳入 `main/CMakeLists.txt` 的 `SRCS` / `REQUIRES`（含 framework）。
- **逻辑单测**：`specs/specs/app-manager/artifacts/app_manager_test.cc` 覆盖 `OnStateChange` 三分支（切换 / 退出恢复 / 非应用态）与句柄正确性（host gtest）。
- **QEMU 冒烟**：启动进入默认 `kClock`；REPL `wake` ⇒ 切 `kAiChatting`（clock 被 Pause、xiaozhi Start）；空闲超时回 `kClock`（xiaozhi Stop、clock Resume）；日志应呈现 `pause clock / start xiaozhi / stop xiaozhi / resume clock` 序列（端口纪律见 `docs/qemu.md`）。

## 9. 权威来源与溯源

- 需求清单（F-1~F-11 / AC-1~AC-15）：`specs/specs/app-manager/specify/spec.md`
- 背景 / 范围 / 历史编号映射（REQ→F）：`specs/specs/app-manager/requirements.md`
- 设计（接口契约 / 算法 / 偏差记录）：`specs/specs/app-manager/specify/design.md`
- 接口契约（`*-api.md`）/ 数据模型（`data-model.md`）/ 集成测试（`integration-test.md`）
- 代码审核与验证留档：`specs/specs/app-manager/review/review.md`
