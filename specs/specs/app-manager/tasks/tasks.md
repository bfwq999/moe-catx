---
feature: app-manager
title: 应用生命周期管理 任务清单
status: done
---

# 任务清单（tasks）

- [x] T1（F-2）新建 `main/app/include/app_interface.h`，定义 `app::Application` 抽象基类（Init/Start/Stop/Pause/Resume/State）。
- [x] T2（F-3）新建 `main/app/include/app_manager.h` + `app_manager.cc`，实现 `AppManager`（注册表 + current/previous 句柄 + OnStateChange 算法 + StartDefault）。
- [x] T3（F-8）新建 `main/clock/clock_app.h/.cc`（`app::ClockApp` 适配 `ClockView`，生命周期委托前台显隐 `EnableForeground/DisableForeground`）。
- [x] T4（F-8）新建 `main/xiaozhi/xiaozhi_app.h/.cc`（`app::XiaozhiApp` 适配 `XiaozhiService`，Start→StartChat / Stop/Pause→StopChat；**XiaozhiService 空闲超时改为先 `StopChat()` 再投 `kXiaozhiIdleTimeout` 迁回 `kClock`**）。
- [x] T5（F-3/7/8）改造 `app::App`：持有 `AppManager` + `ClockApp`/`XiaozhiApp` 实例；`SetupEventListeners` 内 Init+Register；`OnEvent` 收到 `kMainStateChanged` 转交 `AppManager::OnStateChange`，移除散落 `StartChat/StopChat` 编排（保留状态级 `SyncDetection`，见偏差①）。
- [x] T6（F-8）将 `main/app/`、`clock/clock_app.cc`、`xiaozhi/xiaozhi_app.cc`、`app/include` 纳入 `main/CMakeLists.txt` 的 `SRCS` 与 `INCLUDE_DIRS`。
- [x] T7（F-2~7 验证）host 侧单测 `specs/specs/app-manager/artifacts/app_manager_test.cc` 已编写（g++ 验证三分支），但本环境无 C++ 编译器未能运行；改为 `idf.py build` + QEMU 冒烟兜底（见偏差②）。
- [x] T8（AC-3/9/10 验证）`idf.py build` 已**通过**；QEMU 冒烟启动见钟面（时钟皮肤）、`wake` 切会话、空闲回钟表已执行并通过（2026-10-16 本轮冒烟 AC-11~15 全 PASS）。
- [x] T9（F-9）`main/application.cc` 开发期总开关 `kDigitalHumanAutoEnter` 置 `false`（digital-human REQ-4 认可的单开关回归路径），并更新开关注释为当前部署口径（仅 REPL `human` 与服务端表情临时呈现驱动）。
- [x] T10（F-10/11）`App::EnterDigitalHuman("on")` 接管边沿增加会话应用特判：前台 `fg->State() == app::kAiChatting` 时不 `Pause`、不记 `human_paused_app_`（会话启停只归 AppManager；小猫与会话共存）；交还仍只 Resume 记录过的应用。
- [x] T11（AC-11~15 验证）`specs/specs/app-manager/artifacts/` 落 QEMU 冒烟脚本（端口 5595/5598 + REPL `wake`/`human` 序列 + 日志/截帧断言），`idf.py build` 通过后逐条核对 AC-11~AC-15。
- [ ] T12（F-12）`AppEventId` 新增 `kEnterClock`（含 `ToString` 映射）+ `AppStateMachine::NextState` 处理：运行一级态 → `kClock`，非运行态安全忽略（AC-16）。
- [ ] T13（F-12）`app::App::EnterClockApp()`：数字人手动接管态先 `EnterDigitalHuman("off")` 交还，再经总线投递 `kEnterClock`（AC-17）。
- [ ] T14（AC-16/17 验证）`idf.py build` 通过 + QEMU REPL `human clock`（含 `human on`→`human clock` 接管交还链）实跑断言（IT-6）；状态机单测待 host 环境具备后补跑（同偏差②）。
