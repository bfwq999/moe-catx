---
feature: app-manager
title: 应用生命周期管理 设计
status: done
---

# 设计（design）

> 宪法符合性门禁：通过（遵循 `xiaozhi-esp32-embedded2/AGENTS.md` 分层 `main→board→framework`；未引入自研基础设施；接口为 C++ 头文件契约，非 HTTP）。
> 本文件只回答"怎么实现"，仅引用 F/AC 编号，不抄需求描述。

## 0. 技术方案总览与设计思想
- **总体取向**：把散落在 `app::App::OnEvent` 的应用启停编排抽成「应用公共接口（`Application`）+ 应用管理器（`AppManager`）」两层；主应用只维护 `current`/`previous` 两个句柄，切换统一经 `Pause/Start/Resume`；状态机仍是"该去哪个态"的唯一事实源，管理器不感知迁入/退出语义、只据 `to==previous` 决定恢复或启动（F-4/F-5 统一处理）。
- **关键取舍**：① 不做多级应用栈（仅 current+单 previous 两槽）；② 不引入动态插件加载（应用实例静态持有并注册）；③ 检测开关保留为状态级判定（偏差①，因非应用态同样需开启）；④ 接口头命名 `app_interface.h` 避开 `application.h` 裸名冲突（偏差③）。
- **跨单元协作**：`app::App`（装配）↔ `AppManager`（编排）↔ `Application` 子类（`ClockApp`/`XiaozhiApp`，适配）↔ 框架状态机/事件总线；呈现层 `EnterDigitalHuman` 接管边沿与 AppManager 共存边界由 F-10/F-11 约束。

## 0.1 Project Structure（子工程）
- `xiaozhi-esp32-embedded2`（唯一子工程）：`main/app/`（应用框架层：app_interface.h / app_manager.h / app_manager.cc）、`main/clock/`、`main/xiaozhi/`、`main/application.cc`（app::App 装配）；接口契约见 `./xiaozhi-esp32-embedded2-api.md`，状态结构见 `./data-model.md`。

## SPEC 增量日志（需求↔设计回流）
- 2026-10-20 [需求→设计] F-1 由 clock-theme 运行入口态迁移并入、F-2~F-11 归并定稿；对端同步：spec.md 现状条目、checklists 闭环。
- 2026-10-15 [设计→需求] 显示层闭环（F-9/10/11）+ AC-11~AC-15 追加；对端同步：spec.md F-9~F-11。
- 2026-10-28 [重构] 目录结构 `spec/`+`plan/` → `specify/`，补齐 data-model/quickstart/xiaozhi-esp32-embedded2-api/review，unittest.md 改 integration-test.md（IP/IT 格式）；对端同步：本文件补 §0 总览/Project Structure/宪法符合性，spec.md 改引用路径。

## 1. 目录与文件布局

新增 `main/app/` 作为"应用框架层"，与现有 `main/state/` 平级：

```
main/
├── app/                         # 新增：应用生命周期框架层
│   ├── include/
│   │   ├── application.h        # app::Application 抽象基类（F-2）
│   │   └── app_manager.h        # app::AppManager（F-3/4/5/6/7）
│   ├── app_manager.cc           # AppManager 实现（F-4/5/6 算法）
│   └── CMakeLists.txt           # 若 main/ 用目录级 CMake（否则并入 main/CMakeLists.txt）
├── clock/
│   └── clock_app.h/.cc          # app::ClockApp : app::Application（F-8，适配 ClockView）
├── xiaozhi/
│   └── xiaozhi_app.h/.cc        # app::XiaozhiApp : app::Application（F-8，适配 XiaozhiService）
└── application.cc/.h            # app::App 持有 AppManager + 各 Application 实例并注册（F-3/8）
```

依赖方向保持 `main → board_<x> → framework` 不变；`main/app/` 仅依赖 `framework`（状态机/事件总线/MainState）与 `main` 内各应用。

## 2. Application 抽象基类契约（F-2）

```cpp
namespace app {

// 应用公共接口：所有应用（clock / xiaozhi / …）统一实现本接口，
// 由 AppManager 经 Pause/Start/Stop/Resume 编排（F-2/F-4/F-5）。
class Application {
public:
    virtual ~Application() = default;

    // 一次性初始化：注册期由 AppManager 或 app::App 调用一次（框架就绪后）。
    virtual esp_err_t Init() = 0;

    // 进入/激活：从非激活或后台切到前台时调用。
    virtual esp_err_t Start() = 0;

    // 退出：应用生命周期结束（区别于 Pause），释放/停止其资源与对外行为。
    virtual esp_err_t Stop() = 0;

    // 挂起：让出前台、转后台，保存上下文以便后续 Resume。
    virtual esp_err_t Pause() = 0;

    // 恢复：从后台回到前台（Resume 的前置必为 Pause）。
    virtual esp_err_t Resume() = 0;

    // 该应用对应的运行子态（注册表映射键，F-3）。
    virtual framework::MainState State() const = 0;
};

}  // namespace app
```

语义边界约定：
- `Start` 与 `Resume` 都能让应用进入前台，区别在来源：新应用用 `Start`，被暂停的后台应用回前台用 `Resume`。
- `Pause` 与 `Stop` 都能让应用离开前台，区别在是否保留恢复能力：`Pause` 保留（后台驻留），`Stop` 不保留（销毁/退出）。
- **Stop 由应用自身在决定退出时主动调用（如 xiaozhi 内部超时），管理器永不调用 Stop**（F-5）。

## 3. AppManager 契约（F-3/4/5/6/7）

```cpp
namespace app {

class AppManager {
public:
    // 注册：运行子态 → 应用实例（F-3）。重复注册同一态 ⇒ 覆盖。
    void Register(framework::MainState state, Application* app);

    // 状态变化入口（F-4/5/6）：由 app::App 在收到 kMainStateChanged 时调用。
    // from / to 取自 framework::MainStateChange。
    void OnStateChange(framework::MainState from, framework::MainState to);

    // 初始化：按默认运行入口态启动首个应用（F-7）。默认态由调用方从
    // AppStateMachine::RunningEntryState() 取得并传入。
    esp_err_t StartDefault(framework::MainState entry);

    Application* current() const { return current_; }
    Application* previous() const { return previous_; }

private:
    std::map<framework::MainState, Application*> registry_;
    Application* current_ = nullptr;    // 当前前台应用（F-3）
    Application* previous_ = nullptr;   // 上一个（被暂停的后台）应用（F-3）
};

}  // namespace app
```

### OnStateChange 算法（F-4/5/6）

```
next = registry_.lookup(to)            // Application* 或 nullptr

if (next != nullptr && next == previous_) {
    // 回到上一个应用（后台）＝前台应用已自行 Stop 退出（F-5）
    // 管理器不对其调用 Pause/Stop（Stop 由应用内部完成），仅恢复后台应用
    next->Resume();
    current_ = next;
    previous_ = nullptr;                // 退出应用不进 previous（F-5）
} else if (next != nullptr) {
    // 进入新应用（F-4）：暂停前台应用 + 启动新应用
    if (current_ != nullptr) current_->Pause();
    next->Start();
    previous_ = current_;
    current_ = next;
} else {
    // 进入非应用态（F-6）：暂停当前，不启动新应用
    if (current_ != nullptr) {
        current_->Pause();
        current_ = nullptr;
    }
    // previous_ 保持不变（返回应用态时按 Start 重新进入，不 Resume）
}
```

要点：
- 管理器**永不调用 Stop**；Stop 由应用内部触发（F-5）。
- 管理器对"切新应用"与"前台应用退出"**统一处理**：离开应用一律 `Pause(current)`，进入应用据 `to==previous` 走 `Resume` 或 `Start`，**不区分两者**（F-4 末段）。

注：`StartDefault(entry)` 等价于 `OnStateChange(kRunning, entry)` 的一个特化：直接 `registry_[entry]->Start()`，`previous_ = nullptr`（首次进入无后台应用）。

## 4. 现有应用接入方式（F-8）

按用户要求，**只保留一层**：`ClockApp` / `XiaozhiApp` 直接承载原 `ClockView` / `XiaozhiService` 的全部逻辑，不另设 view / service 子类（同名旧文件 `clock_view.*` / `xiaozhi_service.*` 已删除）。

- `app::ClockApp : public app::Application, public framework::Subscriber`（`main/clock/clock_app.{h,cc}`，合并原 `ClockView`）：
  - 直接承载钟面渲染（1Hz 刷新）+ 网络校时 + 表情互斥；`Init()` 订阅 `kAppEventBase`(emote) 与 `kNetworkEventBase`(校时)；
  - `Start()` / `Resume()` → `EnableForeground()`（进入钟面、起刷新）；`Pause()` / `Stop()` → `DisableForeground()`（离开、停刷新）；`State()` 返回 `app::kClock`；
  - 板级显示经基类 `Application::app_`（framework::App*）现取，不另存成员。
- `app::XiaozhiApp : public app::Application, public framework::Subscriber`（`main/xiaozhi/xiaozhi_app.{h,cc}`，合并原 `XiaozhiService`）：
  - 直接承载会话协议装配、运行/停止状态机（`StartChat`/`StopChat`）、下行业务分发与唤醒响应；
  - `Start()` / `Resume()` → `StartChat(pending_wake_word_)`；`Stop()` / `Pause()` → `StopChat()`；`State()` 返回 `app::kAiChatting`；
  - 内部空闲超时（`IdleTimerCb`）自行 `StopChat()` + 投 `kXiaozhiIdleTimeout` 迁回 `kClock` ⇒ 管理器 `Resume(clock)`（印证 F-5：Stop 应用内部触发、Resume 由迁回触发）；
  - 因需 `app::App` 派生取用点（`Ctx()` / `GetBoard()` / `GetVoiceTimeoutMs()`），单独持有 `App* main_app_` 成员（基类 `app_` 为 framework::App*，类型不同，故不沿用）。

编排收敛（F-8）：`app::App::OnEvent` 中现有 `StartChat/StopChat` 散落编排**移除**，改由各应用生命周期方法自行负责；`app::App` 只把 `kMainStateChanged` 转交 `AppManager::OnStateChange`（检测开关策略保留为 `app::App` 状态级判定，见偏差①）。

## 5. 与既有状态机 / 事件总线的关系

- **不动** `AppStateMachine` 迁移表与 `MainState` 枚举；状态机仍是"该去哪个态"的唯一事实源。
- `app::App` 仍通配订阅总线；在 `OnEvent` 收到 `kStateEventBase / kMainStateChanged` 时，仅调用 `app_manager_.OnStateChange(change->from, change->to)`，不再内联编排。
- `SetupEventListeners()` 中改为：`clock_app_.Init()` / `xiaozhi_app_.Init()` → `app_manager_.Register(kClock, &clock_app_)` 等。`AppManager::StartDefault` 作为等价特化保留（供无前序状态变化的场景）；本实现中入口应用由 `app::App` 收到 `kBootComplete → 入口态` 的 `kMainStateChanged` 时经 `OnStateChange` 启动（subscription 早于 `kBootComplete` 投递）。

## 6. 检测开关策略（F-8 细则，已被偏差①改写）

原设想"将 `DetectionEnabledFor(state)`（钟表/待机/睡眠/熄屏 ⇒ 开，其余 ⇒ 关）拆归各应用生命周期"**未落地** —— 详见偏差①：检测开关是"状态属性"而非单纯"应用属性"（`kIdle / kSleepMode / kScreenOff` 等非应用态同样需开启检测，且无对应 `Application` 实例），故保留为 `app::App` 的**状态级**判定 `SyncDetection(DetectionEnabledFor(to))`，未移入应用。核心意图（消除散落的 `StartChat/StopChat` 应用启停编排）已通过 `AppManager` 达成。

## 7. 测试计划（验证手段）

- **编译验证（主）**：embedded2 `idf.py build`（QEMU 目标，`CONFIG_BOARD_TYPE_QEMU=y`，默认 `build/` 目录）通过；`main/app/` 纳入 `main/CMakeLists.txt` 的 `SRCS` / `REQUIRES`（含 framework）。
- **逻辑单测（可选，推荐）**：利用框架既有 host 骨架（`ImmediateBus`）写一个 host 侧 GTest，覆盖 `AppManager::OnStateChange` 的三种分支（切换/退出恢复/非应用态）与句柄正确性（`current()` / `previous()` 符合 F-4/5/6）。
- **QEMU 冒烟**：启动后进入默认 `kClock` 钟表；REPL `wake` ⇒ 切 `kAiChatting`（clock 被 Pause、xiaozhi Start）；空闲超时回 `kClock`（xiaozhi Stop、clock Resume）；日志应呈现 "pause clock / start xiaozhi / stop xiaozhi / resume clock" 序列。

## 8. 本轮追加：应用切换的显示可见性（F-9/10/11，2026-10-15）

### 8.1 接口契约

**F-9（启动入口钟面可见）** —— `main/application.cc` 开发期总开关 `kDigitalHumanAutoEnter` 置 `false`：

- 该开关是 specs/specs/digital-human REQ-4 认可的**单开关回归路径**（"关闭即完全回到仅命令驱动行为"），不是新增机制；
- 关闭后 `digital_human_gate(auto_enter=false, ...)` 恒返回 `kNoop` ⇒ `App::SyncDigitalHumanForState` 对任何状态迁移无动作，数字人**不自动接管、不自动交还**；
- 启动 `kBooting → kClock` 由 AppManager 驱动 `ClockApp::Start → EnterClock → DrawFrame` 直接上屏钟面，开机所见即前台应用画面（F-9）；
- 数字人呈现能力本身不废除：REPL `human <emotion|on|off>` 命令路径与 `PushServerEmotion` 服务端表情临时呈现路径均保留（requirements 非目标段）。

**F-10/11（会话稳定 + 共存边界）** —— `App::EnterDigitalHuman("on")` 接管边沿增加**会话应用特判**：

- 接管边沿原实现：`fg = app_manager_.current(); if (fg) { fg->Pause(); human_paused_app_ = fg; }`（无条件停前台）。
- 缺口实证：开关关闭后，会话中收到服务端表情 ⇒ `PushServerEmotion → EnterDigitalHuman("on")` 边沿 ⇒ `fg == xiaozhi` ⇒ `XiaozhiApp::Pause() → StopChat()` ⇒ **会话被呈现层杀死**，3s 后交还 `Resume → StartChat("")` 以无唤醒词方式重启——违背 F-20。
- 修订：边沿处 `fg->State() == app::kAiChatting` 时**不调 `fg->Pause()`、不记 `human_paused_app_**（小猫即会话的呈现面，二者共存；会话应用的启停只归 AppManager，F-21）。交还（`"off"`）仍只 `Resume` 记录过的 `human_paused_app_`（未记录 ⇒ 不 Resume）。
- 临时接管的 3s 交还定时器（`emote_return_timer_`，F-20.5）逻辑不变；`human_paused_app_` 仅在真实发生 `Pause` 时记录。

### 8.2 关闭开关后的全链路行为核对

| 场景 | 流程 | 结果 |
| --- | --- | --- |
| 启动 | `kClock` Start → 钟面；gate 恒 kNoop | 钟面常显，无接管日志（F-9） |
| wake | AppManager：`clock->Pause` + `xiaozhi->Start`（`current_` 切换**前**）→ `StartChat` → `ShowEmote("neutral")` → `PushServerEmotion("neutral")="11"` → 边沿 `fg` 仍为 clock ⇒ Pause(clock)（幂等）+ 记 `human_paused_app_=clock` + 3s 定时器 + 倾听呈现 | 3s 后交还：`paused=clock ≠ current=xiaozhi` ⇒ 不 Resume，**会话不受影响**（F-20） |
| 会话中服务端表情 | `PushServerEmotion(emo)` → 边沿 `fg=xiaozhi` ⇒ **特判不 Pause** ⇒ 不记 paused ⇒ 3s 定时器 + PlayByName | 会话稳定运行；3s 后交还不 Resume（F-10/11） |
| 3s 内连续表情 | `was_takeover=true` ⇒ 幂等重绘 + PlayByName，不叠定时器 | 无泄漏、无叠加 |
| 空闲超时回退 | `Stop → StopChat → ReleaseEmote → PushServerEmotion("neutral")`（边沿 `fg=xiaozhi` 不 Pause）+ 投 `kXiaozhiIdleTimeout` → `kClock` ⇒ `clock->Resume()` | 钟面恢复；小猫 neutral 临时呈现至多 3s 尾巴（属 F-20.5 临时呈现语义，验收不判违规） |
| 离线分支 | `GiveOfflineFeedback("crying")`（wake 时 `fg` 仍为 clock ⇒ Pause(clock) 幂等）+ 30s revert → `ReleaseEmote → neutral`（`fg=xiaozhi` 不 Pause） | 会话不被停 |
| REPL `human on`（钟表态） | 边沿 `fg=clock` ⇒ Pause(clock) + 记 paused | 原命令驱动行为完整保留；`human off` ⇒ Resume(clock) |

注：`OnStateChange` 中 `next->Start()` 先于 `current_ = next` 执行，故 wake 链中 `StartChat` 内的接管边沿取到的前台仍是 clock——该时序是"临时接管不停会话"的既有防护（见原 EnterDigitalHuman 注释），特判在其之上再覆盖"当前台已是会话"的路径，两者合并后全链路无会话中断。

### 8.3 风险

- **3s 小猫尾巴**：空闲回钟表 / 唤醒失败回钟表后，小猫 neutral 至多残留 3s（表情临时呈现语义）。不阻断验收，记录为已知表现。
- **特判对 auto-enter=true 路径零影响**：该路径下 boot 即接管，边沿不会在 `current==xiaozhi` 时触发；开关为编译期常量，两条路径均参与编译（一次构建覆盖语法检查）。
- **既有冗余**：`XiaozhiApp::OnIncomingJson` 对 llm.emotion 同时调 `ShowEmote(emo)`（内部已转发 `PushServerEmotion`）与 `PushServerEmotion(emo)`（双调用，第二次幂等）。无害，本轮不动，记录备查。

### 8.4 可测试性设计（钩子，判定口径见 spec.md）

- 日志钩子（均已存在，无需新增）：`[state] 主轴状态变化 X -> Y`、`clock: 进入钟表态：开始 1Hz 刷新`、`wake: wake request / detection=`、`xiaozhi-svc` 会话启停日志、`[dhuman] 接管画面 / 交还`、`emote: emote=<name> (转发数字人)`。
- QEMU REPL（UART1）：`wake` / `human <emotion|on|off>` / `say`，用于在无真实服务端环境下驱动唤醒与呈现路径。
- QEMU monitor `screendump`（PPM 截图）：判"钟面可见 / 小猫可见"的像素依据（钟面=时间文本像素；小猫=与中性帧的差异）。

## 9. 实现偏差记录

- **偏差①（检测开关策略未移入应用，F-8 部分偏离）**：`app::App::OnEvent` 仍保留 `SyncDetection(DetectionEnabledFor(to))` 的**状态级**判定，未将唤醒检测开关拆归各应用生命周期。原因：检测开关是"状态属性"而非单纯"应用属性"——`kIdle / kSleepMode / kScreenOff` 等非应用态同样要求检测开启，而这些态没有对应 `Application` 实例；若强行移入应用会丢失这些态的检测能力。故保留状态级判定，核心意图（消除散落的 `StartChat/StopChat` 应用启停编排）已通过 `AppManager` 达成。
- **偏差②（host 单测未在本环境运行，T7 降级）**：环境无 C++ 编译器（`g++`/`cc1plus` 缺失），无法本地运行 `specs/specs/app-manager/artifacts/app_manager_test.cc`（用 `esp_err` 桩 + g++ 验证 `AppManager` 三分支）。替代验证：`idf.py build` 已真实编译全部新增/改造翻译单元（`application.cc` / `clock_app.cc` / `xiaozhi_app.cc` / `app_manager.cc`）并链接成功，强校验接口接线；逻辑单测改以代码审查 + QEMU 冒烟（AC-1/7/8）兜底。
- **偏差③（接口头命名）**：应用公共接口头若取 `application.h` 会与 `main/include/application.h`（`app::App` 入口类，REQ-33③）裸名冲突（两者同在 `INCLUDE_DIRS`），故接口头命名为 `app_interface.h`（落 `main/app/include/`）。
- **偏差④（本轮：冒烟脚本启动方式与日志源）**：`idf.py qemu` 自带 `-nographic -serial mon:stdio`（guest UART0 = QEMU stdio ⇒ 应用/系统日志全部落在 QEMU 进程 stdout），extra args 追加的 tcp serial 顺延为 guest UART1（REPL）；且并发会话修改 `main/digital_human/`（新增 `theme_verify_core.h` 等）会使 `idf.py qemu` 的自动重编失败（C++ lambda 被 `.c` include，非本轮引入）⇒ 冒烟脚本改为**直启 `qemu-system-xtensa`**（参数与 `idf.py qemu` 生成行逐字一致，仅 serial/monitor 端口用 AI 段 5595/5598），日志从 QEMU stdio 文件 tail 收集。影响：仅验证手段形态，不影响产品行为判定。
- **偏差⑤（本轮：AC-11 截帧判据调整）**：新固件启动画面为 **clock_skin EAF 时钟皮肤动画**（466×466 彩色画布，`/assets/clock/clock.bin`）而非早期文本钟面，"白字亮像素"判据无法区分钟面皮肤与小猫中性帧（两者均含彩色/亮像素）⇒ AC-11 判定调整为三合一：`时钟皮肤就绪`日志 + screendump 有实际渲染内容（亮像素 > 200）+ 全程无 `[dhuman] 接管画面` 日志。经 ASCII 化帧比对实证：启动帧为时钟皮肤动画帧（暖色糊状动画），小猫帧为清晰圆脸（`EXPRESSION ENTER E01 HAPPY` 时），二者可区分。
- **环境注记（非 spec 偏差）**：用户日常 QEMU 实例若启动于新构建之前，加载的是旧镜像（`kDigitalHumanAutoEnter=true`），会复现"启动进小猫"的旧行为；本轮已用当前构建镜像全量冒烟确认新固件行为正确（启动进时钟皮肤、无小猫自动接管）。用户需重启 QEMU 实例（`./run_qemu_5557.sh`，复用已重新生成的 `build/qemu_flash.bin`）生效。

## 10. 增量：手动进入钟表应用（kEnterClock，20261101_repl-enter-clock）

- **要解决的问题**：业务侧（REPL `human clock`，digital-human F-14）需要一条"手动进入钟表应用"的入口，此前进入钟表只有开机默认入口（F-7）与空闲超时迁回（F-5），无主动入口。
- **范围边界**：只新增 `AppEventId::kEnterClock` 事件 + `app::App::EnterClockApp()` 方法 + 状态机对该事件的处理；**不**改 AppManager 既有编排算法（F-4/5/6）、不改运行入口态（F-1）、不引入"进入任意应用"的通用入口。
- **关键取舍**：进入钟表复用既有的"事件 → 状态机 → AppManager Start/Resume"单一入口（与 `wake` 路径一致），不在 `EnterClockApp` 内直接调 `AppManager::StartDefault(kClock)`——直接调会绕开 `OnStateChange`，导致检测开关同步 / 数字人接管同步等 OnStateChange 副作用遗漏。数字人手动接管态下先 `EnterDigitalHuman("off")` 交还画面，确保钟表真进前台、不与数字人 RenderTask 抢帧缓冲。
- **与 digital-human 的衔接**：`EnterClockApp()` 由 digital-human 的 `DigitalHumanRepl::HandleRawLine` 在 `human clock` 分支调用；命令解析与回显归 digital-human F-14，机制归本组件 F-12。
- **自研合理性**：无新增自研基础设施——复用应用事件总线、`AppStateMachine`、`AppManager` 既有机制。
