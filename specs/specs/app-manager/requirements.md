---
feature: app-manager
title: 应用生命周期管理 背景与变更历史
status: done
subprojects: [xiaozhi-esp32-embedded2]
created: 2026-09-26
---

# 应用生命周期管理（背景与变更历史）

> 本文件仅保留**背景 / 范围 / 非目标 / 变更历史**等元信息，作为追溯留档。
> **需求条目（原 REQ-1~REQ-11）已于 2026-10-20 按 spec 规范改写为 `specify/spec.md` 的 F-1~F-11，本文不再承载需求正文（避免双宿主）。** 旧编号 → 新编号映射见文末。

## 背景

设备进入一级状态 `kRunning`（运行中）后即进入"应用状态"，其二级子态（运行子态）对应若干**应用**：钟表（`kClock`）、小智会话（`kAiChatting`）、待机（`kIdle`）等。当前这些"应用"以零散订阅者（`ClockView` / `XiaozhiService` / `EmoteView`）形式存在，`app::App::OnEvent` 里手工编排启停（如 `StartChat` / `StopChat`、检测开关随状态开合），新增应用需改动多处、易漏。

本特性抽取一个**应用公共接口**与**应用管理器**，把"应用切换"统一为对 `Pause/Start/Stop/Resume` 的调用，主应用只维护"当前应用"与"上一个应用"两个句柄，消除散落的编排逻辑。

## 范围

- 位于 `main/` 层（`main/app/`），不改动 `components/framework/` 的状态机机制与 `AppStateMachine` 迁移表。
- 覆盖应用：至少 `clock`、`xiaozhi`；抽象接口对后续新增应用可扩展。
- 不处理设备级一级状态（Booting/Provisioning/ScreenOff/Fault 等）的迁移，仍由既有状态机负责；管理器只消费 `kRunning` 二级子态之间的切换。
- **2026-10-20 追加（同源迁移）**：应用运行入口态（钟表 / AI 会话）的定义与开机入口模式配置自 clock-theme 并入本组件（见 `spec.md` F-1），归属应用状态设计。

## 非目标（边界）

- 不动 `AppStateMachine` 的迁移表与 `MainState` 枚举（二级子态定义维持不变）。
- 不做多级应用栈（仅 `current` + 单 `previous` 两槽，符合"维持一个上一个应用句柄"）。
- 不引入动态插件加载；应用实例在 `app::App` 内静态持有并注册。
- 不废除数字人（小猫）呈现能力本身：REPL `human` 命令驱动与服务端表情临时呈现均保留；本组件仅要求其**不自动接管**启动入口与会话画面（F-9/F-10）。

## 旧编号 → 新编号映射（REQ → F）

> 2026-10-20 spec 规范重写时，原 `requirements.md` 的 REQ-1~REQ-11 归并为 `spec.md` 的 F-1~F-11。旧 AC 编号同步重排为 AC-1~AC-15。

| 旧编号 | 新编号 | 标题 |
| --- | --- | --- |
| REQ-1 | F-2 | 应用公共接口（Application 抽象基类） |
| REQ-2 | F-3 | 应用管理器句柄（current/previous） |
| REQ-3 | F-3 | 注册表（运行子态 → 应用实例） |
| REQ-4 | F-4 | 切换语义（挂起当前 + 启动新应用） |
| REQ-5 | F-5 | 退出 / 恢复语义（退出由应用内部触发） |
| REQ-6 | F-6 | 非应用态处理 |
| REQ-7 | F-7 | 入口默认应用 |
| REQ-8 | F-8 | 现有应用接入与编排收敛 |
| REQ-9 | F-9 | 启动入口的显示可见性 |
| REQ-10 | F-10 | wake 进入会话的显示可见性与会话稳定性 |
| REQ-11 | F-11 | 呈现层与会话应用的共存边界 |
| （clock-theme F-1） | F-1 | 应用运行入口态（钟表 / AI 会话） |

旧 AC → 新 AC：AC-1→AC-3、AC-2→AC-4、AC-3→AC-5、AC-4→AC-6、AC-5→AC-7、AC-6→AC-8、AC-7→AC-9、AC-8→AC-10、AC-9→AC-11、AC-10→AC-12、AC-11→AC-13、AC-12→AC-14、AC-13→AC-15（原 REQ-9/10/11 的 AC-9~AC-13 对应新 AC-11~AC-15；运行入口态 AC-1/AC-2 迁移为新 AC-1/AC-2）。

## changelog

- 2026-09-26：初版（constitution 判定为新建 spec，落 `specs/specs/app-manager/`）。
- 2026-09-26：根据反馈修正生命周期语义——**退出由应用内部触发（如小智超时自行退出），管理器永不调用退出**；**恢复由"外部原因导致的二级状态迁移"触发**，管理器对"切新应用"与"前台应用退出"统一为 `Pause(current)+Start/Resume(target)`，不区分两者（仅据 `to==previous` 决定 Resume/Start）。同步修订 REQ-1/4/5、design 算法、AC-1/5/8、tasks T4。
- 2026-10-15：同源追加（用户要求"启动后进入钟表状态，wake 后进入 xiaozhi"落实到显示层）——新增 REQ-9（启动入口钟面可见，不被呈现层自动覆盖）/ REQ-10（wake 进入会话：真开会话且稳定维持，表情可经数字人临时呈现但不停会话）/ REQ-11（呈现层不得直接停用会话应用，只可暂停非会话前台应用）。数字人自动接管开关关闭的决策同步回写 specs/specs/digital-human。
- 2026-10-16：本轮 VERIFY 全 PASS（`idf.py build` 通过；QEMU 冒烟 `specs/specs/app-manager/artifacts/qemu_smoke.py` 单轮 AC-9~12 + 三轮循环 AC-13 全绿，见 .loop-state.json loop 2）。状态 implementing → done。
- 2026-10-20：按 spec 规范重写——需求正文归并为 `specify/spec.md` F-1~F-11（F-1 由 clock-theme 运行入口态迁移并入），并补全配对 `unittest.md`（现 `specify/integration-test.md`）；本文降级为元信息 + 编号映射留档。
