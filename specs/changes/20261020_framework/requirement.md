# framework（设备/事件/状态框架）需求台账（合并总工单 20261020_framework）

> 本工单聚合 framework 组件（`specs/specs/framework/`）2026-09-13 ~ 2026-09-18 共 48 条同源需求条目（REQ-1~REQ-48，含编号避让空号 REQ-18）的多轮推进记录 + 1 个迁移对齐补录轮，按时间顺序分节保留原文关键条款与验收事实（照搬旧 `specs/framework/` 四文件的需求/验收记载，不丢失追溯）；完成报告见 `20261020_framework_report.md`。组件现状（F-n 能力域 / AC / 设计 / 任务）以 `specs/specs/framework/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/framework/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表，REQ 编号与取代/增补关系全部原样存续）；AC-1~AC-67 原号保留（AC-10 撤销、AC-24 被取代、AC-32 未分配），本轮新增 AC-68~72 向后追加。各节「组件现状入口」指向迁移后的 F-n 归属。旧文中指向 `main/state/`、`main/services/`、`components/framework/boards/`、`app_entry`、`device_ctx_t`、`net_state` 等历史路径/名称的判据为当时轮次的原文事实，现判据一律以 `specs/specs/framework/plan/quickstart.md` 为准。
>
> 涉及子工程口径：本组件全部轮次涉及子工程均为 **embedded**（`xiaozhi-esp32-embedded2`）；迁移轮本身只动 `specs/` 规格资产。

## 20260913_framework-initial 框架首建与板级结构（REQ-1~12，首轮收敛 done→因追加回 implementing）

- 需求 ID：`20260913_framework`（旧工程首轮，台账编号为本迁移时补记）
- 创建时间：2026-09-13
- 状态：首轮收敛时 `review→done`（REQ-1~12 复盘全绿）；同日追加 REQ-13~21 后回 `implementing`
- 涉及子工程：embedded（`xiaozhi-esp32-embedded2`）
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-1 工程骨架、F-3 设备层与板级/选板、F-4 状态机机制——归属几经调整后的最终形态见后续节）

#### 背景 / 目标（原文留档）

`xiaozhi-esp32-embedded` 已在 `specs/原始需求/device-state-machine.md` 完成分层状态机设计（A 主状态 / C2 网络双轴 / ChargerState / MusicState、统一事件总线、设备管理器）。现需另起全新固件工程 `xiaozhi-esp32-embedded2`，把「设备 / 事件 / 状态」三件套抽成 `components/framework/` 独立组件，只搭框架与接口骨架；具体业务服务后续在 `main/` 实现并依赖该框架组件。

#### 范围（原文留档）

- 在范围内：工程骨架（根 CMakeLists / sdkconfig.defaults / main / components）；framework 组件的设备管理、事件总线、分层状态机接口与骨架；按 device-state-machine.md §2/§3/§13/§6 定义全部枚举与核心接口签名；迁移表由主工程注册；最小 main 演示闭环。
- 不在范围内：任何具体业务服务（AI 聊天、OTA、配网、云端会话、音乐、闹钟、睡觉、绑定）；具体硬件驱动；板级 keymap 具体映射、真实分区表、资源生成。

#### 原始需求关键条款（原文留档）

- **REQ-1（独立工程）**：系统须能作为独立 ESP-IDF 固件工程 `xiaozhi-esp32-embedded2` 存在，与 `xiaozhi-esp32-embedded` 互不干扰、不复制其业务代码。
- **REQ-2（框架成组件）**：设备/事件/状态框架须作为独立 ESP-IDF 组件 `components/framework/` 提供（可独立编译、对外暴露公共头）。
- **REQ-3（设备管理层）**：须提供设备管理器 / Board 聚合 + D1–D10 抽象设备接口 + 输入路由 keymap 概念，仅接口与骨架、不实现硬件驱动。
- **REQ-4（统一事件总线）**：须提供 `dev_sm_post_event` / `net_sm_post_event` 与按来源分组的事件类型清单（覆盖 §3 的 11 组事件 + 网络子事件）。〔入口签名后被 REQ-13/27 演化取代，编号存续〕
- **REQ-5（分层状态机）**：A 主状态机 / C2 网络双轴 / ChargerState / MusicState + `device_ctx_t` + 仲裁器 `dev_sm_resolve_view`；迁移表由主工程注册，框架仅提供分发机制。
- **REQ-6（只搭框架）**：仅建框架/结构，不含 xiaozhi 具体业务服务实现。
- **REQ-7（最小演示）**：`main/` 最小入口演示「初始化框架 + 投递事件 → 状态机分发」闭环（含示例迁移处理器）。
- **REQ-8（设备按台拆基类 + 事件归属设备）**：每设备单独抽基类、事件与设备绑定内聚到基类；框架**只定义设备事件不定义应用事件**；事件为单一 16 位 id 空间、按 id 分发、不做来源标签维度。〔id 空间口径后被 REQ-14 改为 (base,id) 两级，编号存续〕
- **REQ-9（boards 内置框架组件）**：框架内提供 `components/framework/boards/`（不单独成组件）：Kconfig `choice BOARD_TYPE` + 条件编译 + 同一时刻唯一 `CreateBoard()` 强实现；首批 QEMU 虚拟板与 Waveshare 1.75C 两板型；每板实现 `Board` 抽象 + 设备适配器聚合 + `InputRouter`。〔「内置不独立」被 REQ-12 取代，选型/唯一强定义语义转由 REQ-19 再改〕
- **REQ-10（事件由设备内部产生）**：设备事件须由设备自身翻译投递——`EventBus` 出口经 `Device::AttachBus` 注入、protected `Emit`/`EmitXxx()` 内部投递；`InputRouter::RouteKey` 只归一语义 id、`Board::HandleKey` 板内投递；**不得对外暴露事件构造工厂**（原 public `static MakeXxx()` 移除）。〔AttachBus 注入口径后被 REQ-30 取代〕
- **REQ-11（框架目录分层）**：设备层从 `include/framework/device/` 上移为与 `include/` 平级的 `device/`；状态层下沉 `src/state/include/*.h` + `src/state/*.cc`；仅动物理目录与引用路径，接口/枚举/语义零变更。
- **REQ-12（每板独立成组件）**：每板抽为独立 ESP-IDF 组件（与 framework 平级），「新增一块板 = 新增一个板级组件 + 项目级清单登记一项」；framework 回归板级无关；未选中板不编译、不暴露 include（两板同名 `config.h` 互不干扰）；被选中板可靠提供唯一 `CreateBoard()` 强定义（不被弱兜底遮蔽）；`FRAMEWORK_DECLARE_BOARD` 上收为框架公共 API。**取代 REQ-9 的「内置不独立」归属决定**。

#### 当轮验收与changelog事实（原文留档）

- REQ-9 轮：AC-12~AC-17 全 PASS（Kconfig 选型 / 条件编译 / 两板齐全 / 唯一 CreateBoard / boards 无 ESP 驱动头 / 弱兜底），两板级 + `src/*.cc` + `main/main.cc` 均过 IDF 交叉 `xtensa-esp-elf-g++ -fsyntax-only`（exit 0）。
- REQ-10 轮：AC-18 全 PASS；修复 REQ-9 接口被覆盖与 main.cc 装配链路。（REQ-10 原误记 REQ-9，与并行 boards 增量冲突，已更正，对应 AC-18。）
- REQ-11 轮：AC-20/AC-21/AC-22 全 PASS + `idf.py build` 产出 `build/embedded2.bin`。
- REQ-12 轮：AC-12~AC-17 + AC-23（框架板级无关）全 PASS，回归 AC-6/AC-19~22；`nm` 断言 CreateBoard 唯一强符号 `T`；实现中修正 IDF 两趟执行组件 CMakeLists、早期趟无 `CONFIG_*` 致 `REQUIRES framework` 丢失的构建期缺陷（两分支均声明），已回写 design.md。
- 首轮 converge：AC 口径修正一处——AC-20 `device/*.h` 计数 14→15（REQ-12 上收 `board_declare.h`）。

## 20260913_framework-restructure 三项架构调整 + 事件层/平台单态 + 壳目录清理（REQ-13~17、REQ-19~21；REQ-18 空号）

- 需求 ID：同上（同日追加多轮，台账补记并入本节）
- 创建时间：2026-09-13
- 状态：REQ-13~15 轮 VERIFY PASS 后 `implementing→done`；REQ-16/17、REQ-20/21 各轮 VERIFY PASS；REQ-19 他线并行未收敛 → 整体保持 `implementing`
- 涉及子工程：embedded
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-1 目录分层与单一平台、F-2 事件总线、F-3 板级/选板、F-4 状态机归属演化）

#### 原始需求关键条款（原文留档）

- **REQ-13（framework 只定义设备与事件总线）**：状态层全部内容（A/C2/Charger/Music 枚举、`device_ctx_t`、状态机接口与实现、迁移注册）**从框架迁出归 `main/`**；框架内不得残留任何状态类型；仅动物理归属，接口签名/枚举/语义不变。〔归属决定后被 REQ-22 部分取代，编号存续〕
- **REQ-14（总线带载荷多订阅者）**：① 事件自带载荷、订阅者不回源查询生产者内部状态；② 同一事件多订阅者各自完整收到；③ 按来源/域过滤订阅；④ 队列化与背压、丢弃可观测；⑤ ISR 投递路径；⑥ **复用 ESP-IDF `esp_event`** 不自造队列与分发循环；保留不依赖 ESP 平台的总线抽象。〔「平台抽象」部分被 REQ-17 删除〕
- **REQ-15（设备只报硬件事实，语义归一归主工程）**：删除 `InputRouter` 与携带状态参数的设备行为入口（`HandleKey(key, MainState)`）；框架设备事件仅表达硬件事实；板级只做「物理信号→逻辑键码」归一不感知状态；应用语义事件由 `main/` 判定后产生。〔②③④被 REQ-31 部分取代：板级可承载输入归一后的语义事件；①「设备层不依赖状态类型」继续有效〕
- **REQ-16（事件层目录自足）**：事件层组织为 `framework/event/`（声明 `event/include/` + 实现 `event/*.cc` 就近聚合）；事件头**裸名**引用；全树零 `framework/event/**` 旧路径残留；接口/语义/既有 AC 口径不变。
- **REQ-17（单一目标平台）**：ESP-IDF 为唯一目标平台：删除非 ESP 兼容分支（`esp_err_t`/`esp_event_base_t` shim、`#ifdef ESP_PLATFORM` 分支）；`esp_event` 实现不得被条件编译排除；**验证以真实 `idf.py build` 为准**，不得依赖「模拟无 ESP 平台」语法校验（该路径跳过条件编译掉的实现产生假绿——实证：`REQUIRES esp_event` 缺失时主机侧校验全过、只有真构建暴露）。
- **REQ-19（板级配置内聚 + 主 CMakeLists 选板）**：① 板特有不可变硬件常量直接写死各板 `config.h`（`BOARD_*` 宏），不再经 Kconfig/sdkconfig 参数化；IDF 内置选项（flash 大小/分区表指向/OPENETH）留各板 `sdkconfig.defaults`，各板自带 `partitions.csv`；② 选中板 defaults 合并进主 sdkconfig，主工程不再承担板特有参数（`choice BOARD_TYPE` 移除）；③ 启用哪块板由**工程根 CMakeLists 单一变量**决定，未选中板完全不参与构建；④ 切板不要求手工编辑主 sdkconfig；⑤ 宏名书写错误编译期暴露。**部分取代 REQ-12 选型机制、取代 REQ-9① 的 Kconfig 选板方式**。（注：本条初稿误编 REQ-13/REQ-18，与既有条目冲突已更正；对应 AC-33~AC-37。）
- **REQ-20（删 include/ 壳目录）**：删除 `components/framework/include/`（仅剩转发头 `framework.h`），4 处引用直接 `#include <esp_err.h>`；INCLUDE_DIRS 三减二；编号取 REQ-20 避开并行 REQ-19（AC-38；并明确避开并行方声明的 AC-33~AC-37）。
- **REQ-21（删 src/ 壳目录）**：`src/board.cc` → `device/board.cc`（与 `device/board_declare.h` 声明同处），删 `src/`；弱兜底+板级强定义链接语义不变；编号 REQ-21/AC-39 避开 REQ-19/AC-33~37。

#### 当轮验收与changelog事实（原文留档）

- REQ-13~15 轮 VERIFY（PASS）：AC-24（状态层迁出：main/state 7 头 5 cc、框架内状态符号 0 命中）/ AC-25（`Subscriber`+`EventBus{Post/Subscribe/Unsubscribe}`+`trivially_copyable` 编译期护栏；`EspEventBus` 命中 `esp_event_loop_create`/`esp_event_post_to`/`esp_event_handler_instance_register_with`/`esp_event_isr_post_to`）/ AC-26（只报硬件事实全项）/ AC-27（5 设备 base 发牌 + `kAppEventBase`）/ AC-28（分层回归 + 双板 build + nm 唯一 T）/ AC-29（口径迁移：AC-2/3/6/9/11/19~22 就地改新口径重跑；AC-4 的 InputRouter 子项与 **AC-10 撤销**、由 AC-26 / AC-25+AC-27 取代）全 PASS。**运行期（QEMU/真机）观测按用户要求不做（「只要能编译通过就行」）**，REQ-14② 多订阅者语义以代码审查+结构断言判定。偏差 2 项回写：`REQUIRES esp_event` 须为接口依赖（构建期发现）、注释字面量致 AC 假红修正。
- REQ-16/17 轮 VERIFY（PASS）：双板 `idf.py build` 各成功、nm 唯一 T；AC-30（事件层 6 声明/2 实现、CMake 含 `event/include`）/ AC-31（`grep ESP_PLATFORM` 返回空、`<esp_err.h>` 直接引入、README 无模拟校验路径）。**流程偏差如实记录：代码先于 spec 落地**。
- REQ-20/21 轮 VERIFY（PASS）：双板 build + nm 唯一 T；`test ! -e include` / `test ! -e src` 成立、旧引用零残留。编号冲突史：REQ-20 初稿误编 REQ-18、编辑中一度把并行方 `status: implementing` 误改 done 已即时改回——**REQ-18 遂成空号**。

## 20260914_framework-state-return 状态层回归 + 两级状态 + 网络轴拆分 + 状态变化事件 + 类化 + 总线单例 + 入口基类 + 落位命名（REQ-22~36）

- 需求 ID：同上（同日多轮追加/收敛，台账合并成节）
- 创建时间：2026-09-14
- 状态：REQ-24/25/26/27/28/29/30/32/33/34/35/36 各轮 VERIFY PASS；REQ-19 并行线未收敛 → 整体保持 `implementing`（各轮均记「状态保持 implementing（REQ-19 未收敛）」）
- 涉及子工程：embedded
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-1 落位命名、F-2 总线、F-4 状态机最终形态、F-5 App 入口）

#### 原始需求关键条款（原文留档）

- **REQ-22（状态层回归框架 + 业务态扩展）**：状态机机制 + 设备级通用状态回归 `framework/`；框架 `MainState` 只留 7 设备级基态 + `kUserStateBase(0x100)`（底层 `int32_t`）；业务态由主程序以 `constexpr framework::MainState` 在扩展区定义；`DeviceCtx` 只留通用字段、业务字段派生追加；**部分取代 REQ-13**「状态层迁出」归属决定。状态由 done 置回 implementing。
- **REQ-23（主状态二级化）**：新增一级 `kRunning`（一级共 8）；6 业务态明确为 `kRunning` 二级（仍单一类型无转换）；框架提供 `IsRunningSubState()` / `PrimaryStateOf()`；`ToString` 补 `"Running"`；不新增上下文字段。增补 REQ-22。
- **REQ-24（网络/云端归属拆分）**：框架只留 W 轴 `WifiState` + `DeviceCtx.wifi`；`CloudState`/`NetState`/`NetCtx`/`net_sm_*` 迁主工程 `main/state/app_net_state.{h,cc}`（namespace app，网络轴唯一上下文并入 `app::device_ctx_t`）；`SmSubscriber` 不再分流网络轴；取值语义与派生优先级（W1‖C1 > W2∧C2 > W2∧¬C2 > 其余）不变。依据 device-state-machine.md §13 边界表。**部分取代 REQ-5/REQ-22④**。
- **REQ-25（状态变化事件）**：状态**实际变化**时以事件广播——同一总线同一过滤机制；前后相同不广播；载荷含 from/to + primary_from/primary_to；**不回灌状态机自身**（机制杜绝自激）；触发点唯一且完备；框架不因广播依赖应用语义。⑧（2026-09-15 明确）状态消费者是普通事件监听者：经 `kAnyEventBase`/`kAnyEventId` 或按域订阅、回调内过滤，**不存在「直接监听状态」第二套机制**。
- **REQ-26（应用侧声明头入 include/）**：`main/state/` 声明头迁 `main/state/include/`、`.cc` 留原地；`INCLUDE_DIRS "." "state/include"`；裸名引用；全树零旧路径；仅动目录与路径。REQ-25 的 AC-45 落位口径就地改判。
- **REQ-27（状态机类化）**：`framework::StateMachine` 可继承类取代「函数指针+注册」；迁移由子类覆写 `NextState()`；框架默认实现限定「设备域事实→设备级信息投影 + 未匹配保持当前态」，**零应用语义**；实例上层持有（不引入全局单例）；状态机自身即订阅者（删 sm_subscriber）。REQ-25 的 sink/publisher 并入类内（机制等价简化）。取代 REQ-5 接口签名。
- **REQ-28（上下文唯一，查询不传 ctx）**：状态机持有唯一上下文引用，查询接口无参；所有权归上层；**同构适用应用网络轴**（`app::NetStateMachine` 类化不传 ctx，`net_sm_*` 一并移除）。取代 REQ-22③⑤「形参传 ctx」口径。
- **REQ-29（W 轴文件按域命名）**：框架 `net_state.{h,cc}` → `wifi_state.{h,cc}`；保护宏 `APP_STATE_WIFI_STATE_H_`；全树同步、框架内零 `net_state` 残留（含注释路标）；**应用侧 `app_net_state` 不在改名范围**；仅命名与路径（历史 AC 旧路径由 AC-49 就地改判）。
- **REQ-30（总线全局唯一单例）**：`framework::EventBus::Instance()` 返回抽象类型引用、首次取用惰性创建（Meyers 静态 EspEventBus）；**删除注入链**（`Device::AttachBus`/`bus_`/`Board::AttachBus`/`StateMachine::AttachBus`）；状态机 `Init()` 内**通配自订阅** `(kAnyEventBase, kAnyEventId)`；「不设单例」口径仅约束状态机与上下文、不约束总线；REQ-25④ 防回灌改由通配自订阅下 `OnEvent` 早返回机制杜绝。**取代 REQ-10 注入装配口径、REQ-27⑤ 措辞**。
- **REQ-31（输入语义事件直接广播，删 key 硬件事实层）**：删 `LogicalKey`/`KeyEvent`/`kKeyPressed`/`HandleKey()`/`EmitKeyPressed()`；`Board::EventId` 收敛为 `kVoiceListening`/`kScreenToggle`/`kPowerOff`/`kFactoryReset`/`kFault`，protected `EmitInput()` 板内投递；板级自持输入源（真机 GPIO/触摸、QEMU REPL）只做「键→语义」归一、不感知状态；删 `main/input_router.{h,cc}` 与 `KeyRouter`，四项语义事件移出应用域；装配方不触发按键。**部分取代 REQ-15②③④**；归属依据：依赖方向下板级不可能引主工程头。
- **REQ-32（应用入口基类 App）**：`framework::App` 把「唯一上下文/主轴状态机/事件监听/板级」装配收拢为 `Init()` 一步；四个可覆写扩展点（`CreateContext`/`CreateMainStateMachine`/`SetupEventListeners`/`CreateBoardInstance`）；装配顺序固定；扩展与默认**二选一**保证上下文唯一；子类自持扩展实例、基类持默认实例、板级不释放；`main.cc` 薄化。取代 REQ-30④ 装配位置口径、REQ-27④/28② 持有落位口径。
- **REQ-33（入口与状态机类文件化）**：`app::AppStateMachine` 落 `main/state/{include/}app_state_machine.{h,cc}`；入口类落 `main/app_entry.{h,cc}`（文件名**不得**取 `app.h`——与框架基类同名将自指短路）；`main.cc` 只留 `app_main`；仅物理落位零变更。〔文件名随后由 REQ-34 就地改判〕
- **REQ-34（入口文件更名 application）**：`app_entry.{h,cc}` → `application.{h,cc}`；类名/命名空间/内容逐字不变；保护宏 `APP_APPLICATION_H_`；全树旧名零残留（含注释）。
- **REQ-35（类型统一 PascalCase）**：`app::device_ctx_t` → `app::DeviceCtx`（与框架同名分处两 ns，对齐 `app::App : framework::App` 先例）；删框架内零引用兼容别名；全树旧名零残留；只改自定义类型名（变量/字段仍 snake_case、IDF 类型不动、`xiaozhi-esp32-embedded` 不在范围）；零语义变更。
- **REQ-36（主工程顶层头入 main/include/）**：`main/app_events.h`/`main/application.h` 迁 `main/include/`、`.cc` 留根；`INCLUDE_DIRS "include" "state/include"`（撤销裸 `"."`）；裸名引用不变；旧路径零残留；仅目录与路径调整。

#### 当轮验收与changelog事实（原文留档，构建数字为本轮存档）

- REQ-24 轮：AC-44 全 PASS；QEMU+1.75C build 成功（`embedded2.bin` **0x260d0**、nm 唯一 T）。偏差 4 项回写（NetCtx 不含 wifi、形参 `app::device_ctx_t*`、NetSmSubscriber 归 main、DemoNetTransitionHandler）。
- REQ-25 轮：AC-45 十一组结构断言全 PASS（四文件齐备 / `kStateEventBase` DECLARE+DEFINE 唯一 / `StateChangeId`+`MainStateChange` 四字段 / Sink / 触发点唯一恰 1 / from==to 早返回 / Primary 两侧 / PostPayload / `if (base == kStateEventBase) return;` 防回灌 / 零新增字段 / 分层不破）；双板 build（**0x262b0**，CreateBoard@**42006e24** 双板同址）。偏差 6 项（含任务编号重排 T75~79/V29~V30/C12 避让并行、一次并行构建冲突重试即过、运行期强判定列可选不阻塞）。
- REQ-26 轮：AC-46 全 PASS（4 声明头 0 顶层头 / `INCLUDE_DIRS "." "state/include"` / 裸名 / 旧路径三处零残留 / 接口未变）；QEMU **0x262b0**@42006e24、1.75C 取证式 **156800**@**42006e68**。**发现既有缺陷：`XIAOZHI_BOARD=… idf.py build` 在 `sdkconfig` 已存在时不重新合并板 defaults，被选中板源从不参与编译——历史「双板各构建一次」疑似假绿**（指向 REQ-19 轮把有效切板判定固化进 AC）。
- REQ-27/28 轮：AC-47/AC-48 全 PASS（类形态 / 旧机制七类符号全树 0 / 默认实现设备投影 11 项 + `return ctx_.main` 兜底 / 继承 override+基类兜底 / 实例归属 / 无参查询 / 网络轴同构 / 防回灌保持）；QEMU **0x262b0**@**42006de4**；1.75C 有效判定（重建 sdkconfig）板宏 38、波浪编译单元 19、@**42006e28 ≠ QEMU 确认真切板**。偏差 7 项含**回溯修正 REQ-25 的 V30**（双板同址 42006e24 = 未真正切板假绿；该轮功能与板级无关结论不受影响）、演示假业务（RTC→Idle）随类化删除属有意行为变更。
- REQ-29 轮：AC-49 全 PASS（改名落位 / 框架内 `net_state` 含注释残留 0 / CMake / 两处 include / 保护宏 3 / 三态计数 / 应用侧未误改）；QEMU **0x262b0 / 156336**@**42006de4** 与上轮完全一致（改名零产物影响）；1.75C 有效判定 @42006e28。偏差 5 项含**自伤教训**：新注释写「（原 `net_state`）」字面量自身命中零残留断言，已去掉。
- REQ-30 轮：AC-50 全 PASS（`Instance()` 声明+定义+SRCS 登记+`kAnyEventBase` 新增 / AttachBus 计数 0 / 总线实例全树唯一 / Emit 两重载经取用点 / 通配自订阅 / 防回灌 / 零语义符号齐）；QEMU **0x265a0 / 157088**@**42006f60**；1.75C @**42006fe8**≠QEMU、bin 157552。偏差 7 项：`kAnyEventBase` 为设计遗漏新增（IDF 约束 ANY_BASE 注册须配 ANY_ID，`esp_event.c` :790/:797/:917/:992 源码取证）；4 处注释旧接口字面量致假红改中文；取用点计数口径修正；`Init()` 返回自订阅结果；README 两处 REQ-27 前陈旧表述顺带更正。
- REQ-31 轮：追加原文见上节；REQ-32 轮 AC-52 TP-46~49 全 PASS（app 层落位/类形态四扩展点/默认装配二选一/main 薄化）；QEMU **156928**@**42006e6c**、1.75C **157408**@**42006ef4**。偏差 8 项含两项断言口径精确化：入口层 `MainState` 须带词边界 `\bMainState\b`；**`nm | grep CreateBoard` 因新增 `App::CreateBoardInstance` 不再唯一，统一改 `grep "framework::CreateBoard()"` 精确匹配**（nm 精确口径诞生轮）。
- REQ-33 轮：AC-53 TP-51~54 全 PASS；**156928**@42006e6c / 1.75C **157408**@42006ef4 同拆分前逐字节同址（零语义双证）。偏差含 `.loop-state.json` round 追加误插 `notes` 数组的锚点教训。
- REQ-34 轮：AC-54 TP-56~58 全 PASS（保护宏 3、app_entry 全树 0 含注释、`main/app.h` 不存在约束成立、形态零变更、产物同址）。
- REQ-35 轮：AC-55 TP-59~61 全 PASS（别名删计数 0；旧名清单 13 文件/23 处归零含 11 处注释；标识符/IDF 类型/另一子工程零牵连；产物 **156928**@42006e6c 双板同前）。偏差①：首次编辑 old/new 写反致别名复制两份（编译期必报重定义），即时修正。
- REQ-36 轮：AC-56 TP-62~64 全 PASS（顶层头 0 / INCLUDE_DIRS 无裸 `.` / 5 处注释路标补齐 / 产物同址双证）；与并行 REQ-35 交叉处理（口径声明不改写其 AC 正文、编号避让 T104~105/V47~48/C21）。

## 20260915_framework-display-storage 显示通路 + 统一存储 + NVS 对齐（REQ-37~39）

- 需求 ID：同上
- 创建时间：2026-09-15
- 状态：implementing（当轮 changelog 原文口径）
- 涉及子工程：embedded
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-8 QEMU 显示通路、F-6 统一存储）

#### 原始需求关键条款（原文留档）

- **REQ-37（QEMU 显示通路上屏）**：QEMU 虚拟板设备启动成功后虚拟屏实际显示可读 **"hello world"**；显示设备（D4/`DisplayDevice`）只提供绘制原语（`Clear`/`DrawText`/`DrawTextCentered`/`Refresh`）**不持有文案**，内容由应用在调用时传入（⑦ 2026-09-15 明确）；① 启动即自动上屏（框架启动路径驱动、非板级自绘）；② 字形可辨认、对比足够；③ 通路真实、显示参数取自板级配置不写死；④ 就绪结论进日志、不可用**降级不阻断**；⑤ 框架/主工程不依赖 QEMU 专有显示、双板构建继续通过；⑥ 范围防蔓延：不含表情/时钟/UI 引擎/资源分区/字幕联动/背光真实语义/`Render(view_id)` 视图语义。
- **REQ-38（统一存储 nvs+file）**：框架新增 `framework/storage/`——`nvs` 后端（磁盘名固定 `nvs` 分区、namespace 固定 `"nvs"`；`NvsBackend` 不设外部 Open、由 `Storage::Init()` 直接 `nvs_open("nvs", NVS_READWRITE)`；blob Get/Set/Erase 不支持流式；**NVS 硬依赖失败 abort 不降级**）+ `file` 后端（littlefs 真实文件：Open/Read/Write/Seek/Close/Remove/Exists）；门面 `Storage`（Init 幂等、file 挂载失败降级不阻断）；CMake INCLUDE_DIRS 增三处、REQUIRES 增 `nvs_flash`/`littlefs`。关键裁定：`esp_mmap_assets` 是 file 后端之上的只读资源**消费者**、不是第三后端。职责拓宽声明（REQ-13 收窄→含横切存储），依赖方向不变。
- **REQ-39（NvsBackend 与 nvs.h 对齐）**：模板 `Set<T>`/`Get<T>` 覆盖 i8..u64 八整型经类型特征转发；`SetStr`/`GetStr`；blob 改名 `SetBlob`/`GetBlob`；`EraseAll`；setter/erase 自动 commit；硬依赖/namespace/门面不变；范围不含 purge/find/stats/迭代器。

#### 当轮说明（原文留档）

- REQ-37 同源判定：改动对象是 `components/board_qemu` 显示适配器落地，属本 spec 登记的「后续增量：设备驱动落地」（旧 tasks C2），回本 spec 追加不新建 spec。
- REQ-38/39 验证手段：真实构建 `idf.py build` 双板为准（REQ-17 口径）。

## 20260916_framework-lifecycle 启动分支归框架 + 停留态出口闭合 + 绑定归应用（REQ-40~42）

- 需求 ID：同上
- 创建时间：约 2026-09-15/16（**迁移发现**：REQ-40 在旧 requirements.md 需求条目列有条目、changelog 栏无独立日期存档行——留痕为旧文档案缺口；REQ-41/42 有 09-16 存档行）
- 状态：REQ-41 轮 VERIFY PASS、REQ-42 轮 VERIFY PASS；整体保持 `implementing`（REQ-19 未收敛）
- 涉及子工程：embedded
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-7 配网/绑定事实、启动分支与链路可达）

#### 原始需求关键条款（原文留档）

- **REQ-40（配网/绑定分支归框架）**：启动完成后的分支判定从应用状态机上收 `framework::StateMachine::NextState` 处理 `kSystemEventBase/kBootComplete`：无 WiFi 凭据→`kProvisioning`；有凭据未绑定→`kDeviceBindingMode`；已开通→运行入口态；框架新增 `framework::Provision`（state 层，经 Storage::nvs() 读、**公开 NVS 键常量**避免键名两处漂移）；运行入口态经 `RunningEntryState()` 覆写扩展（框架不感知业务态语义）；不落地配网/绑定服务本身。
- **REQ-41（停留态出口闭合）**：`kProvisioning`(A2)/`kDeviceBindingMode`(A12) 补出口：应用域 `AppEventId{kProvisionOk,kProvisionFail,kBindOk}`；`kProvisionOk` ⇒ 已绑定进运行入口态/未绑定进绑定模式；`kBindOk` ⇒ 运行入口态；`kProvisionFail` ⇒ 停留重试；板级输入 `Board::kSkip`（+`kConfirm`）从停留态进运行入口态（离线降级）；写入侧必须复用 `framework::Provision` 公开键（`wifi_cred`/`bound_flag`）；`kNetworkUp` 仍只投影 W 轴不改主轴；本轮以演示桩+板级命令驱动，不落地真实配网/绑定交互。诊断存档：QEMU「kNetworkUp 后停 Provisioning」不是缺陷——真缺口是 A2/A12 无出口事件且 QEMU 以太网无配网手段。
- **REQ-42（绑定事实归应用 + 判定时机改云端就绪后）**：① 框架 `Provision` 收窄只留 `HasWifiCredential()`+`kWifiCredKey`，**删 `IsDeviceBound()`/`kBoundKey`**，启动分支退化为二分（无凭据→配网；有凭据→运行入口态）；② 绑定事实归 `main/state/{include/binding.h,binding.cc}` `app::Binding`（沿用原键名免既有数据失效；真相源将来是云端响应、本轮读本地标记但**时机必须在云端就绪后**）；③ 仅「运行中」（`PrimaryStateOf==kRunning`）在 `kCloudUp` 时判定，停留态不被打断；④ 应用域新增 `kCloudUp`/`kCloudDown`，网络轴据此维护 C 轴真源（W2∧C2⇒N2 仍成立）；⑤ 不变项：`kDeviceBindingMode` 仍框架一级态、`kBindOk` 出口、`kProvisionOk`/skip 出口、W 轴只投影。决策依据：「是否已绑定」是设备↔云端账号关系、真相源在云端，本地 NVS 只是缓存。

#### 当轮验收与changelog事实（原文留档）

- REQ-41 轮 AC-61 六组断言全 PASS；构建 QEMU `embedded2.bin` **0x5b770** + 1.75C 有效双板；行为闭合（QEMU 端口 **5597**，避开 5555/5557）：日志 `Booting -> Provisioning` → `Provisioning -> DeviceBindingMode` → `DeviceBindingMode -> RunningSubState`，A2→A12→`app::kIdle` 闭合；`kNetworkUp` 仍只投影。偏差 3：QEMU 板无 REPL（桩改自动投递）、`ToString` 扩展区回落 `RunningSubState`、`kNetworkUp` 未改造成出口（设计裁定）。
- REQ-42 轮 AC-62 断言 1–7 全绿；QEMU 日志 `Booting->Provisioning->RunningSubState` →（cloud up）`DeviceBindingMode` →（bind ok）`RunningSubState`，云端就绪前不进绑定态；双板构建（QEMU **0x5b7c0**）。偏差 5：`binding.cc` 需全限定命名空间、注释字面量污染断言、`gen_qemu_flash.sh` 的 `source`+`exec` 坑、1.75C 有效判定口径。

## 20260917_framework-bus-chain Bus() 便捷取用 + W/C 轴三态可达 + 配网双源判定（REQ-43~45）

- 需求 ID：同上
- 创建时间：2026-09-17
- 状态：REQ-43/44/45 轮 VERIFY PASS；整体保持 `implementing`（REQ-19 未收敛）
- 涉及子工程：embedded
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-5 Bus() 成员、F-7 链路三态可达）

#### 原始需求关键条款（原文留档）

- **REQ-43（App 的 Bus() 便捷成员）**：`framework::App` 增实例方法 `EventBus& Bus()`（返回 `EventBus::Instance()` 薄封装，对称 `static Listen()`）；`main/application.cc` 4 处与 `app.cc` 的 `Init()` 广播一律改经 `Bus()`（`static Listen()` 内部保留唯一底层取用点，因 static 无 `this`）；单例与不注入约束（REQ-30①②③）不变。
- **REQ-44（W 轴三态可达）**：`NetworkDevice::EventId` 追加 `kNetworkConnecting`、protected `EmitNetworkConnecting()`；`state_machine.cc` 投影 `kWifiConnecting`；QEMU 板 `esp_eth_start` 前自发 W1、GotIp 仍 W2；1.75C 空桩中文注释占位不虚拟；C 轴应用域增 `kCloudConnecting`（=5）、`app_net_state.cc` 维护 `CloudState::kCloudConnecting` 使 N1 真正可达；演示桩 `kNetworkUp` 后先 `kCloudConnecting` 再 `kCloudUp` 贯通 N1 窗口。W 轴真源仍只在 `DeviceCtx.wifi`；不为「连接瞬时完成」的板型虚拟该态。
- **REQ-45（配网入口双源判定）**：① 网络查询——`NetworkDevice` 暴露 `virtual bool RequiresProvisioning() const`（默认 `!Provision::HasWifiCredential()`；以太网等直连设备覆写 `false`），启动分支查询之决定进 A2 或运行（QEMU 以太网直连根治「能联网却卡 A2」）；② 手动手势——`Board::EventId` 增 `kEnterProvision`（双击电源/控制台 `prov`），任意运行态强制进 A2（幂等）；③ 运行回退——「有凭证但连接失败」发 `kNetworkConnectFailed`，running 收到回退 A2。出口仍 `kProvisionOk`、`kNetworkUp` 仍只投影。
- 背景诊断留档（REQ-44 动因）：用户指出 `kWifiConnecting` 是「声明了却永远进不去」的死状态，拍板方案 A 补连接中设备事实。

#### 当轮验收与changelog事实（原文留档）

- REQ-43 轮 AC-63 断言 1–5 全绿；双板构建（QEMU **0x5b720**、1.75C EXIT=0）。验证中暴露并顺带修复 1.75C `waveshare_display.cc` 的 IDF v6.0 `esp_lcd` API 演进既有编译错误（`esp_lcd_panel_io_tx_param` 未声明、`gpio_num_t` 隐式转换、`co5300_vendor_config_t::flags` 缺 `use_mipi_interface`）。
- REQ-44/45 轮 AC-64 断言 1–5 全绿：`kNetworkConnecting`/`EmitNetworkConnecting`/投影/QEMU 自发/应用域 C1 齐命中；`framework` 内 `kCloudConnecting` 计数 0、`kWifiConnecting` 仅落 state 三处、1.75C 不虚拟；双板构建（QEMU **0x5b7c0**）。偏差 4 条回写（旧文记录截断/错位——迁移轮按现码补正，见组件 embedded2-api 校正记录(d)）。

## 20260918_framework-provision-appready 断开发自产 + 配网服务上提框架 + 启动文案上屏 + AC-12 口径迁移（REQ-46~48）

- 需求 ID：同上
- 创建时间：2026-09-18
- 状态：REQ-47 原文口径「状态保持 implementing（REQ-19 未收敛）」；REQ-48 无整体置 done；本组件自本轮起进入长期 implementing，直至 20261020_framework 迁移对齐轮
- 涉及子工程：embedded（AC-12 口径迁移涉及 ota）
- 组件现状入口：`specs/specs/framework/spec/spec.md`（F-7 kNetworkDown 触发源、F-2/F-5 配网服务域、F-8 启动上屏；AC-12 修订见 spec 原文）

#### 原始需求关键条款（原文留档）

- **REQ-46（链路断开板级自产）**：诊断——`NetworkDevice::kNetworkDown` 与 `EmitNetworkDown()` 早已就位（REQ-44）、W 轴投影已有，但**全仓无任何调用点**（QEMU 只挂 CONNECTED/GOT_IP），kNetworkDown 为死事件（websocket2 REQ-3 消费它但生产端悬空）。本条只补板级触发源：QEMU `ETHERNET_EVENT_DISCONNECTED` 时 `SetUp(false)`+`EmitNetworkDown()`；**1.75C 不虚拟**（无 STA 主链路，中文注释占位）；框架侧零改动；kNetworkDown 仍只投影不改主轴。同源判定：改动对象属本 spec 网络模组事件面（REQ-44/45 同源），不新建 spec、不挂 websocket2/wifi-provisioning；`xiaozhi-esp32-embedded/specs/qemu` 绑定老工程与 embedded2 板级不同源。
- **REQ-47（配网服务与配网事件域入框架）**：按用户要求「配网功能放到 framework 中去」。① 服务上提：新增 `components/framework/provision/`（声明+实现，与 ws/ 同构）承载 `framework::ProvisionService`（普通总线订阅者：消费 `kStateEventBase/kMainStateChanged`，进配网态开热点+起配置页+呈现入口信息，离开回收）；原 `main/services/provision_service.*` 删除、main 侧零残留；② 事件域上提：新增服务级 base `kProvisionEventBase` + `ProvisionEventId{kProvisionOk,kProvisionFail}`（event_bases 统一发牌 + `event/include/provision_event.h`），应用域删这两项、主轴改订阅之（迁移规则不变）；③ 默认装配：`framework::App` 持有成员并在 `Init()` 内、`SetupEventListeners()` **之前**启动（「订阅先于 kBootComplete 广播」由框架装配保证），暴露 `Provision()` 取用点；④ 板级无关与依赖方向不变、`esp_http_server` 依赖 main→framework；⑤ 口径修订：REQ-31④ 中「配网」归属由本条修订（OTA/绑定/云端会话/音乐/睡觉仍归应用域），**spec.md AC-27「框架不定义应用事件语义」断言中 kProvision 判据同步豁免（已就地改判）**；⑥ 本条为 `specs/specs/wifi-provisioning/` REQ-11/12 在框架 spec 侧的归属登记——配网态时机、端点与长度限制、文案、成败判定、「配网成功→重初始化网络设备→联网」闭环均不变。
- **REQ-48（启动文案上屏）**：按用户要求「启动中，在屏幕上打印启动文案」；两板显示适配器当前只内嵌 8x8 ASCII 点阵、无字库/LVGL/资源分区，用户选定英文文案 `Booting...`。① 框架 `App` 增第 5 扩展点 `virtual void OnBoardReady()`（protected 默认空），在「板级 Init 成功 + `SetBoard()` 注入」之后、「广播 kBootComplete」之前调用；不覆写行为完全不变；② 文案归应用侧：`main/application.cc` 覆写经 `GetBoard()->GetDisplay()` `Clear()`→`DrawTextCentered("Booting...")`→`Refresh()`，框架零文案；③ 降级不阻断（取不到板/显示静默跳过）；④ 字形覆盖 `B/o/t/i/n/g/.`——QEMU 补 `g`、1.75C 补 `B/t/i/n/g/.`，缺字形保持「跳过、保留间距」语义，不引字库/LVGL/资源分区；⑤ 生命周期：启动文案在进入运行态渲染 hello world 时被覆盖，既有 `rendered_once_` 幂等逻辑不变。〔⑤ 与「显示内容不变」类断言在迁移轮实证为表述漂移，见 embedded2-api 偏差①/⑥′〕
- **AC-12 口径迁移（2026-09-18，非需求变更）**：`specs/specs/ota/` 的 REQ-1 需把板级无关的项目级配置 `CONFIG_OTA_URL` 落在 `main/Kconfig.projbuild`，而 AC-12 原断言「`test ! -f main/Kconfig.projbuild` 必须不存在」过度收紧（REQ-19 只要求主工程不承载**板特有**参数）。就地修订：`main/Kconfig.projbuild` **允许存在**，但其中不得出现任何板级参数符号，「主工程零板级参数」核心判据保留；REQ-19 正文不动。旧 `test ! -f` 断言自此被取代（本轮 VERIFY 中该断言实测假红，实为口径过时）。

## 20261020_framework 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_framework`
- 创建时间：2026-10-20（核实与交付完成 2026-10-21）
- 状态：done（迁移轮本身；组件整体 status=`implementing`，理由见组件 `.loop-state.json` migration_note）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件 `specs/specs/framework/`

#### 原始需求（用户指令口径）

按新 spec 规范将 framework 旧四文件（`specs/framework/`）迁移重写为聚合根五件套（`specs/specs/framework/`），并按当前代码实现重新对齐。范围裁定：结构迁移 + 实现对齐——正文即现状；漂移按当前代码修正并记入 plan api 文档「偏差与对齐记录」；有需求无实现⇒保留并如实标注「未落地」；有实现无在册⇒补录新 AC。编号裁定：AC-1~67 全部保留原号（含 AC-10 撤销位、AC-24 取代位、AC-32 未分配位、REQ-18 空号），新增 AC-68~72 向后追加。旧目录处置：本工单**不删除**旧 `specs/framework/`、**不编辑**共享索引（`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`）——收口挂起登记于组件 tasks V-68。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套（spec/spec.md + plan/unittest.md + spec/checklists.md + plan/×5 + tasks/tasks.md + .loop-state.json）+ 本台账与完成报告。
- 对齐修正（口径变更点）：① REQ-48「显示内容不变/hello world 覆盖启动文案」等旧断言按现码漂移改判（七字形 boot 屏实证、font-render 回落口径联动，DEC-3）；② 板级 Kconfig 复活史与「硬件常量 vs 行为开关」二分裁定（DEC-4）固化进 AC-12 修订口径；③ TP 编号统一重编 TP-1~75（旧撞号留处置记录）；④ 补录 Board::EventId 8~10（REPL 供给增量）、Charger 2 态/Music 4 态/app 业务态 7 等「有实现无在册」现状（AC-68~72 + data-model）；⑤ FRAMEWORK_INCLUDE_DIRS 计数 13→14 勘正。
- 交叉一致性：framework AC-12 修订口径与 `specs/specs/ota/spec/spec.md` AC-7 的引用（「framework AC-12 修订口径（允许项目级 main/Kconfig.projbuild，仍禁板级参数）」）交叉自证 PASS；归属预指组件（wake/wifi-provisioning/font-render/mcp/transport/websocket2/board-moe/qemu/board-waveshare-amoled-175c）已全部实际迁至 `specs/specs/` 新路径。

#### U-x 假设（迁移时点核实依据）

- U-1：以 `xiaozhi-esp32-embedded2` 现码为行为事实源——event_bases 8+1+1 base、Board::EventId 11 员、MainState 8+扩展区、app 业务态 7、DeviceCtx/app::DeviceCtx 字段、storage 键常量与 ns/label、装配点行号（app.cc 55/106/112/120、app_state_machine 74/89/93/107/154/173/191、qemu_network 167/171）逐项 grep 核实；判据命令全部落 `plan/quickstart.md`。
- U-2：本工单纪律不执行 `idf.py build`（并行环境互踩风险）；历史构建/nm/bin 尺寸数字（0x260d0~0x5b7c0、156336~157552、42006de4~42006fe8）一律作为**历史轮次存档**如实迁移，不冒认本轮新执行结果；「结构 PASS 不冒认运行 PASS」。
- U-3：REQ-19「未收敛」是旧文长期保持 implementing 的历史原因；20261019 前后选板机制（BOARD 变量 + XIAOZHI_BOARD + `sdkconfig_${BOARD}` + FATAL_ERROR）已实际落地（root CMakeLists 11/12/48 行实证），AC-12/AC-33~37 现口径按实证改写，REQ-19 编号与历史留档存续。
- U-4：显示内容退役判定：现码 qemu 显示七字形 boot 屏、hello world 不再是运行态唯一内容；font-render 组件 AC-11 含 qemu 点阵回落清理口径，作为下游复核观察项（DEC-3 附注）。
- U-5：跨组件引用一律改指 `specs/specs/<组件>/...` 新路径；旧 `specs/<组件>/` 路径仅在历史存档语境保留。

#### 验收标准原文留档说明

AC-1~67 旧文逐条判据（含历史命令原文）体量过大且已按新路径/新口径在组件五件套内存续：每条 AC 的现状判定句见 `spec/spec.md`，逐条验证命令见 `plan/unittest.md`（TP-1~75）与 `plan/quickstart.md`，历史命令原文与构建数字存档见 `plan/quickstart.md` §9–§10 与 TP-68/75。撤销/取代/未分配位（AC-10/AC-24/AC-32）在 spec.md  dispositions 表 + TP-56 存档索引存续。本台账不重复照录 AC 全文，避免两处维护漂移。

#### 完成报告

见同目录 `20261020_framework_report.md`。
