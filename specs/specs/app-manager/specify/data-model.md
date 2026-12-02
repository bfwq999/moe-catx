# 数据模型（data-model）：app-manager 组件（xiaozhi-esp32-embedded2）

> 宪法符合性：通过。本组件无持久化数据库；数据为固件运行期内存状态模型 + 编译期入口配置。字段/结构均回链 as-built 代码 `main/`。

## 1. 应用管理器状态（内存，运行期）

### E1 AppManager 注册表与句柄
- 落点：`main/app/include/app_manager.h` + `app_manager.cc`（F-3）
- `registry_`：`std::map<framework::MainState, Application*>`；键=运行子态，值=应用实例；`Register` 同态覆盖（幂等）。必填：是（管理器核心状态）。来源/回写：app::App 初始化期登记（F-3/7/8）。变更记录：2026-09-26 新增；2026-10-20 归并至本组件 F-3。
- `current_`：`Application*`，当前前台应用；初始 `nullptr`。必填。变更记录：同上。
- `previous_`：`Application*`，被暂停的后台应用（退出应用不进 previous）；初始 `nullptr`。必填。变更记录：同上。

## 2. 运行子态枚举（MainState 二级子态）

- 落点：`framework`（状态机 `MainState` 枚举）；AppManager 只消费不修改（F-1/F-3 不变量）
- `kClock`：钟表界面态（运行入口默认态）；字符串化 `"Clock"`（AC-1）。必填。
- `kAiChatting`：AI 会话态；`XiaozhiApp::State()` 返回（F-2/3）。必填。
- `kIdle`：旧空闲态；**仅保留常量、不再作运行入口**（F-1）。保留。
- 非应用态（升级中/恢复出厂等）：无注册应用的运行子态，管理器置 `current_=nullptr`（F-6）。

## 3. 运行入口态配置（BootEntry，编译期）

- 落点：`main/include/boot_config.h`（F-1，单点定义，全树只读）
- `kBootEntryClock`（默认）/ `kBootEntryAiChat`：开机默认进入的应用态枚举。必填：是。来源/回写：sdkconfig 经 `CONFIG_BOOT_ENTRY_CLOCK=y` 映射（AC-2）。默认值：钟表。
- 不变量：唯一映射点，其余代码只读该配置（F-1「唯一映射点」）。

## 4. 应用实例（Application 子类，运行期）

- 落点：`main/clock/clock_app.{h,cc}`、`main/xiaozhi/xiaozhi_app.{h,cc}`（F-2/F-8）
- 每实例承载：对应运行子态（`State()`）、生命周期方法（Init/Start/Stop/Pause/Resume）、内部状态（如 `XiaozhiApp::pending_wake_word_`、`human_paused_app_` 在 `app::App` 侧）。
- 不变量：`Stop` 由应用自身调用（如 `XiaozhiApp` 空闲超时），管理器永不调用 `Stop`（F-5）。

## 5. 迁移与回滚
- 本组件无数据库迁移（无 DDL）。配置为编译期常量；若改默认入口态，仅改 `boot_config.h` 枚举与 sdkconfig 默认值，无需运行时迁移。
- 变更记录：2026-09-26 初版；2026-10-20 归并至本组件；2026-10-20 F-1 由 clock-theme 迁移并入。
