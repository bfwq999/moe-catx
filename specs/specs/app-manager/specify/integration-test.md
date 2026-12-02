# 跨单元集成测试设计（integration-test）：app-manager 组件

> 宪法符合性：通过（遵循 `xiaozhi-esp32-embedded2/AGENTS.md` 分层 `main→board→framework`；未引入自研基础设施；接口为 C++ 头文件契约，非 HTTP）。
> 本份只回答"这些单元接起来之后还对不对"。单元测试从 `spec.md` 每条 AC 派生（测试名带 AC 号，不另立清单）；本份专管跨单元耦合点的集成断言。

## 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生，测试名带 AC 号（如 `TEST(AppManagerLifecycle, AC4_InitialHandlesEmpty)`），`grep 'AC-4'` 可定位；本份不登记、不维护用例清单。本组件单元测试载体为 host 侧 gtest（`artifacts/app_manager_test.cc`），覆盖 AppManager 三分支与句柄正确性（AC-1~AC-10 中可单测部分）。
- **本份测什么**：跨单元耦合——`app::App` 与 `AppManager` 的接管时序、`AppManager` 与 `Application` 生命周期编排、`AppManager` 与 `ClockApp`/`XiaozhiApp` 的真实启停副作用、`EnterDigitalHuman` 接管边沿与 `AppManager` 会话应用的共存边界、端到端 wake→会话→回钟表循环稳定性。
- **不测什么**：LLM 产出内容质量 / 界面观感（归 ⑥ 用户验收测试）；单个单元内部分支与边界（归单元测试）。
- **谁跑**：③ IMPLEMENT 不跑；④ CONVERGE 闸门前实跑一次（QEMU 冒烟 + host gtest）。
- **子工程分节**：xiaozhi-esp32-embedded2（唯一）。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | `app::App`（装配） ↔ `app::AppManager` | `kMainStateChanged` 事件 → `OnStateChange(from,to)`；`StartDefault(entry)` 入口 | 已覆盖 | IT-1 |
| IP-2 | `app::AppManager` ↔ `app::Application`（ClockApp/XiaozhiApp） | 注册表 `Register(state,app)` + 生命周期 `Pause/Start/Resume/Stop` 调用 | 已覆盖 | IT-2 |
| IP-3 | `app::AppManager` ↔ 框架状态机/事件总线 | `MainState` 枚举、`kMainStateChanged` 事件源 | 已覆盖 | IT-3 |
| IP-4 | `app::EnterDigitalHuman`（呈现层） ↔ `app::AppManager` | 接管边沿取 `current()` 并特判 `State()==kAiChatting` | 已覆盖 | IT-4 |
| IP-5 | 端到端：wake→会话→空闲回退→再 wake 循环 | QEMU 真实固件装配 + REPL + 截帧 | 已覆盖 | IT-5 |
| IP-6 | `app::App::EnterClockApp` ↔ 状态机 `kEnterClock` ↔ `AppManager` 进入钟表（含数字人接管交还） | REPL/应用内手动进入钟表的统一事件入口 | 待实现（QEMU REPL + 状态机单测） | IT-6 |

> 缺口 = 0（五个集成点均已覆盖，IT 落到 QEMU 冒烟测试类 `QemuAppManagerIT` 与 host gtest `AppManagerWiringIT`/`AppManagerLifecycleIT`/`MainStateContractIT`）。

## IT 小节

### IP-1 app::App 装配 ↔ AppManager 接管 ｜ P1 ｜ `AppManagerWiringIT`

- 链路：`app::App::SetupEventListeners` → `Register(kClock,&clock_app_)` / `Register(kAiChatting,&xiaozhi_app_)` → `OnEvent(kMainStateChanged)` → `app_manager_.OnStateChange(from,to)` ｜ [← 20260921_clock-theme / app-manager F-3/F-7/F-8]
- 真实依赖：真实 `app::App` 装配 + 真实 `AppManager` + 真实 `ClockApp`/`XiaozhiApp` 实例（host gtest 用 `ImmediateBus` 事件桩；QEMU 用真实框架事件总线）。
- 断言：① 注册后 `lookup(kClock)`/`lookup(kAiChatting)` 均非空（AC-5）；② `kBootComplete→入口态` 迁移驱动 `OnStateChange` 启动默认应用且 `previous_==nullptr`（AC-9）；③ 入口态取值由 `main/include/boot_config.h` 单点定义、默认 `kClock`（AC-1/AC-2）。断言 3 条。
- 为什么单元测试抓不到：各应用单测只能各自验证自身生命周期，无法验证"app::App 把状态事件正确转交 AppManager 且默认入口按配置落地"——这是装配层与编排层的跨单元契约，需 `app::App`+`AppManager`+两应用三单元串起来。
- 测试类：host gtest `AppManagerWiringIT`（覆盖 AC-1/2/5/9）；QEMU 冒烟 `QemuAppManagerIT` 兜底 AC-9。

### IP-2 AppManager ↔ Application 生命周期编排 ｜ P1 ｜ `AppManagerLifecycleIT`

- 链路：`OnStateChange(from,to)` → 据 `to==previous_` 决定 `Resume`/`Start`；离开应用一律 `current_->Pause()`；`Stop` 永不调用 ｜ [← app-manager F-2/F-3/F-4/F-5/F-6]
- 真实依赖：真实 `AppManager` + 真实 `Application` 子类桩（host gtest 实现最简 `TestApp` 记录调用序列）；QEMU 用真实 `ClockApp`/`XiaozhiApp`。
- 断言：① 初始 `current()==nullptr && previous()==nullptr`（AC-4）；② 钟表→小智：`current` 收 `Pause`、`target` 收 `Start`、`current_==xiaozhi && previous_==clock`（AC-6）；③ 前台应用内部退出迁回 previous：`previous` 收 `Resume`、退出应用未收 `Pause/Stop`、`current_==previous && previous_==nullptr`（AC-7）；④ 进入无应用态：`current` 收 `Pause`、`current_==nullptr`、`previous_` 不变（AC-8）；⑤ 重复 `Register` 同态覆盖（边界，AC-5）。断言 5 条。
- 为什么单元测试抓不到：单测各应用只验证自己收到正确调用，无法验证"管理器在三种迁移分支下对双句柄与调用序列的整体正确性"——需 AppManager 编排 + 应用记录桩两端串起来。
- 测试类：host gtest `AppManagerLifecycleIT`（覆盖 AC-4/6/7/8 + 边界 AC-5）；QEMU 冒烟 `QemuAppManagerIT` 端到端兜底。

### IP-3 AppManager ↔ 框架状态机/事件总线 ｜ P1 ｜ `MainStateContractIT`

- 链路：`framework::MainState` 二级子态枚举（`kClock`/`kAiChatting`/`kIdle`…）作注册表键；`kMainStateChanged` 事件由框架状态机投出，AppManager 只消费不参与决策 ｜ [← app-manager F-1/F-3]
- 真实依赖：真实 `framework::MainState` 枚举与 `kMainStateChanged` 事件 base（host 编译真实头）。
- 断言：① `app::ToString(kClock)=="Clock"`（AC-1）；② 运行入口态由 `AppStateMachine::RunningEntryState()` 返回，AppManager 只消费不决策（F-1/F-3 不变量）；③ 旧 `kIdle` 仅保留常量、不作运行入口（F-1）。断言 3 条。
- 为什么单元测试抓不到：枚举字符串化与"管理器不感知语义"是不变量约束，单测应用层无从验证，需跨 AppManager + framework 枚举/事件两端。
- 测试类：host gtest `MainStateContractIT`（覆盖 AC-1）。

### IP-4 EnterDigitalHuman ↔ AppManager 会话共存边界 ｜ P1 ｜ `DigitalHumanCoexistIT`

- 链路：呈现层 `EnterDigitalHuman("on")` 接管边沿 → `fg=app_manager_.current()`；若 `fg->State()==app::kAiChatting` 则不 `Pause`、不记 `human_paused_app_`；交还(`"off"`)只 `Resume` 记录过的应用 ｜ [← app-manager F-10/F-11]
- 真实依赖：真实 `app::App` + 真实 `AppManager`（含真实 `XiaozhiApp` 会话启停）+ QEMU 真实固件 + REPL `human <emotion>` 驱动接管边沿。
- 断言：① 会话中 `human happy` 接管边沿：不出现 `StopChat=True`、不出现由接管引起的会话停止（AC-13）；② 接管边沿 `fg->State()==kAiChatting` 时不 `Pause` 会话、不记入 `human_paused_app_`（AC-14）；③ wake 后 6s 内无会话停止日志（AC-12）；④ 启动入口不被自动接管覆盖、无 `[dhuman] 接管画面`（AC-11）。断言 4 条。
- 为什么单元测试抓不到：会话启停的"是否被呈现层杀死"只有在真实固件装配下、接管边沿取到的 `current` 是真实会话应用、`XiaozhiApp::Pause()→StopChat()` 真实副作用才会暴露；host 单测无真实显示/会话链路，抓不到"临时接管不停会话"的端到端不变量。
- 测试类：QEMU 冒烟 `QemuAppManagerIT`（覆盖 AC-11/12/13/14）。

### IP-5 端到端循环稳定性 ｜ P1 ｜ `QemuLoopStabilityIT`

- 链路：REPL `wake` → AppManager 挂起钟表+启动会话 → 空闲超时 `XiaozhiApp` 自 `Stop`+投 `kXiaozhiIdleTimeout` → AppManager `Resume(clock)` → 再 `wake` 循环 ≥3 轮 ｜ [← app-manager F-5/F-10/F-11 / SC-2]
- 真实依赖：真实 QEMU 固件（直启 `qemu-system-xtensa`，端口纪律见 `quickstart.md`）+ 真实 REPL + 真实截帧（screendump PPM）。
- 断言：① ≥3 轮 wake→会话→回钟表均完成；② 无 Guru Meditation/abort/重启；③ 循环结束稳定停留钟表应用态钟面（亮像素 > 阈值）（AC-15 / SC-2）。断言 3 条。
- 为什么单元测试抓不到：循环稳定性依赖真实固件装配 + 真实会话超时 + 真实显示链路，host 单测无法构造"3 轮不复位"的真实运行态。
- 测试类：QEMU 冒烟 `QemuAppManagerIT`（覆盖 AC-15 / SC-2）。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做 |
| --- | --- | --- |
| host gtest 实跑（AC-1~AC-10 逻辑单测） | 本环境无 C++ 编译器（`g++`/`cc1plus` 缺失），见 `design.md` 偏差②；已用 `idf.py build` 真实编译全部翻译单元 + 代码审查 + QEMU 冒烟兜底 | 环境具备 g++ 后补跑 `artifacts/app_manager_test.cc`，并回填测试类通过状态 |
| 真实服务端 LLM 会话内容质量 | 内容质量归 ⑥ 用户验收测试，不进集成测试 | 不测 |
| 3s 小猫尾巴残留 | 已知表现（`design.md` 风险段），不阻断验收 | 不测（记录备查） |

- 执行：IT 一律以 QEMU 冒烟脚本 `artifacts/qemu_smoke.py` 实跑（`idf.py build` 前置）；host gtest 待环境具备后补跑。命令见 `quickstart.md`。
- 跳过 ≠ 通过：host gtest 整组跳过须如实登记（偏差②）；QEMU 冒烟已实跑（2026-10-16 loop 2，AC-11~15 全 PASS）。
- 数据卫生：QEMU 复用 `build/qemu_flash.bin` 持久化镜像，截帧落临时文件用后清理。

### IP-6 手动进入钟表（kEnterClock）｜ P1 ｜ `EnterClockAppIT`
- 链路：`EnterClockApp()` →（接管态先 `EnterDigitalHuman("off")`）→ 投 `kEnterClock` → `AppStateMachine::NextState`（运行态→kClock、非运行态保持）→ `AppManager::OnStateChange` Start/Resume 钟表 ｜ [← 20261101_repl-enter-clock]
- 真实依赖：真实 `app::App` + 真实状态机 + 真实 AppManager + 真实 ClockApp（host gtest 用 `ImmediateBus` 桩；QEMU 用真实总线）。
- 断言：① 运行态收到 `kEnterClock` ⇒ 目标态 kClock（AC-16）；② 非运行态收到 `kEnterClock` ⇒ 目标态不变（AC-16）；③ `EnterClockApp` 接管态先交还再 Post（AC-17）；④ `kEnterClock` 枚举 ToStr 非 Unknown。断言 4 条。
- 为什么单元测试抓不到：`EnterClockApp` 的接管交还分支 + 状态机映射 + AppManager 进入是跨单元耦合，需串起来验证"手动进入 ⇒ 真进钟表且接管被交还"。
- 测试类：host gtest `EnterClockAppIT` / QEMU REPL `HumanClockEnterClockIT` 兜底。
