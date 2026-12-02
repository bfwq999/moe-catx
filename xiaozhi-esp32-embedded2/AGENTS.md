# AGENTS.md — xiaozhi-esp32-embedded2（ESP32 固件重构工程）

> 工程定位：本目录 `xiaozhi-esp32-embedded2/` 是一个独立的 ESP-IDF 固件工程（含 `CMakeLists.txt`、`main/`、`components/`、`sdkconfig*`），与 `xiaozhi-esp32-embedded/` **互不干扰**。所有 `idf.py` 命令都必须在本目录内执行。
>
> 本文档是**总纲**：只写工程结构、构建/规范、分层与文档索引等**技术类说明**；设备 / 事件 / 状态机 / 板级开发 / QEMU 等**机制细节**一律下沉到 `docs/` 子文件（见文末「文档索引」），本文不再展开。

面向 AI 编码助手的仓库指南。人工开发者请优先阅读 `README.md` 与 `docs/` 下文档。

## 项目概述（技术定位，不涉及业务功能）

本工程是 XiaoZhi（小智）AI 聊天机器人固件的**重构版**，把「设备 / 事件 / 状态」三件套拆成清晰的三层（见下「分层与依赖方向」）。当前阶段只落地**框架机制 + 板级设备实现 + 应用侧骨架**；业务服务（AI 聊天、OTA、配网、云端会话、音乐、闹钟、睡觉模式等）后续在 `main/` 中按框架扩展点实现，不在本文档范围内。

- 构建系统：ESP-IDF（CMake），基于 **ESP-IDF v6.0.2**。
- 目标芯片：`esp32s3`（当前 `sdkconfig.defaults` 固定 `CONFIG_IDF_TARGET="esp32s3"`，本工程不做多芯片泛化）。
- 语言：C++（核心逻辑），少量 C（部分驱动封装）。
- 运行形态：纯 ESP-IDF 固件（含 QEMU 虚拟板路径），**不使用** `#ifdef ESP_PLATFORM` 之类的双平台分支。

## 分层与依赖方向

| 层 | 位置 | 承载（机制，非业务） |
| --- | --- | --- |
| 框架 | `components/framework/` | 事件总线抽象 + IDF `esp_event` 实现（进程内唯一单例）、设备抽象（`Device`/`Board`/D1–D10）、事件 base 统一发牌、`CreateBoard()` 弱兜底、**状态机机制与设备级通用状态**、统一存储门面（`nvs` + `littlefs`）、应用入口基类 `framework::App`（装配编排 + 四个扩展点）、**配网服务**（`provision/`：状态事件驱动的 entry / exit 动作 + 配置页，出口事件域 `kProvisionEventBase`，REQ-47） |
| 板级 | `components/board_qemu/`、`components/board_waveshare_amoled_175c/` | 设备适配器实现、板级输入源自持 + 板内归一（物理信号 / 控制台命令 → 语义事件并直接广播）、`CreateBoard()` 强定义 |
| 应用 | `main/` | 业务态扩展、业务上下文派生、网络轴 / 云端会话状态机、状态相关方向判定、应用服务事件域（OTA / 绑定 / 云端会话 …；配网已上提框架，REQ-47）、重载应用入口 `app::App` |

**依赖方向（强制）**：`main → board_<x> → framework`；框架与板级**不得**依赖 `main/`。框架组件**不含任何板级代码 / 板级目录 / 板型选项**（板级无关，REQ-12）。

## 目录结构

```
.
├── CMakeLists.txt            # 工程根：选板变量 BOARD + COMPONENTS 过滤 + 合并选中板默认值（REQ-19）
├── sdkconfig                 # 当前构建配置（仅板特有参数走板组件，主 sdkconfig 不承载板参数）
├── sdkconfig.defaults        # 项目级默认配置（仅板无关项；Flash / 分区表已下放各 board）
├── components/
│   ├── framework/            # 框架组件：设备 / 事件 / 状态机 / 存储 / 入口基类（板级无关）
│   │   ├── event/            #   事件层（声明 include/ 与实现就近聚合）
│   │   ├── device/           #   设备层（Device 基类 / Board 根 / 各抽象设备 / board_declare.h）
│   │   ├── state/            #   状态层（状态机机制 + 设备级通用状态 + 启动域事件）
│   │   ├── storage/          #   统一存储层（NVS + littlefs 门面）
│   │   ├── app/              #   入口层（framework::App 装配基类）
│   │   └── ws/               #   WebSocket 传输层（websocket2 上提；声明 include/ 与实现 ws_service.cc 分离）
│   └── board_<x>/             # 板级组件（通用模板）：每块板一套，目录名取板标识（当前含 board_qemu / board_waveshare_amoled_175c），板级开发细节见 docs/board-dev.md
│       ├── sdkconfig.defaults   # 板级构建开关（板特有参数：FLASH 容量 / 网络 / 分区表指向本板 partitions.csv）
│       ├── partitions.csv        # 本板分区表（随板 Flash 容量 / 分区规划而定）
│       ├── include/              # 声明头（INCLUDE_DIRS: include，引用为裸名）
│       │   ├── config.h          #   写死层：不可变硬件常量 → BOARD_*
│       │   └── <x>_devices.h     #   各设备适配器类声明
│       └── <x>_board.cc          # 实现与声明分离：.cc 留组件根；CreateBoard() 强定义（选板唯一生效）
├── main/                     # 主工程（应用）：入口类 + 业务状态扩展 + 服务事件域
│   ├── include/              #   顶层声明头（裸名引用：application.h / app_events.h）
│   ├── state/                #   应用侧状态扩展（声明 include/ 与实现 *.cc 就近聚合）
│   ├── application.cc        #   应用入口类实现
│   └── main.cc               #   入口函数 app_main（零类定义：new app::App() + Init()）
├── test/                     # 单元测试（与 main 平级，按模块分子目录）：统一承载 QEMU 集成测试（ESP-IDF Unity，`-DBUILD_TESTS=1` + fork QEMU，见「单元测试规范」）与 host 纯逻辑测试（PC gcc/cmake + Unity + CTest）；详见「单元测试规范」
│   └── <module>/             #   入口：test_<module>[_<aspect>].cc（一个模块可拆多个测试文件）
├── gen_qemu_flash.sh         # QEMU：生成持久化 flash 镜像并预格式化 storage 分区
└── run_qemu_5557.sh          # QEMU：复用镜像启动（详见 docs/qemu.md）
```

> 各层机制细节、目录逐文件职责、事件 base 清单、状态迁移表等见 `docs/` 分文档（文末索引）。

## 选板机制（REQ-19）

启用哪块板由工程根 `CMakeLists.txt` 的**单一变量 `BOARD`** 决定（可用 `XIAOZHI_BOARD` 环境变量临时覆盖，不落盘、不进缓存）。它派生两件事：

- `COMPONENTS` 过滤——**只把选中板组件纳入构建**（未选中板不编译、其 `Kconfig` 也不加载，板间参数符号天然隔离）；
- `SDKCONFIG_DEFAULTS` 追加——**只合并选中板的板级默认值**进主 sdkconfig，主工程 `sdkconfig` / `Kconfig` 不承载任何板特有参数。

板特有参数链路：`components/board_<x>/Kconfig`（`CONFIG_BOARD_<X>_*` 定义）→ `components/board_<x>/sdkconfig.defaults`（取值）→ 构建时合并进 sdkconfig → `components/board_<x>/config.h` 映射为 `BOARD_*` 宏供板级代码使用。

**新增一块板的最小改动**：① 新建 `components/board_<x>/`（五件套）；② 把工程根 `CMakeLists.txt` 的 `BOARD` 改为 `<x>`。**框架组件零改动、主工程 sdkconfig 零改动**。详见 `docs/board-dev.md`。

## 技术栈与工具链

- **构建系统**：ESP-IDF（CMake），基于 ESP-IDF v6.0.2。
- **语言**：C++（核心逻辑），少量 C（驱动封装）。
- **配置系统**：Kconfig（`sdkconfig.defaults*` + 各板级 `Kconfig`），板级参数随板组件走。
- **组件依赖**：通过 IDF Component Manager（`idf_component.yml`）声明；`managed_components/` 为解析结果，**禁止手改**。
- **Python 环境**：编译与运行 QEMU **只需 IDF 环境**（激活 IDF 即可，无需 Conda）；仅当运行额外 Python 辅助脚本时才按需激活对应环境。

## 关键组件版本（构建期从 Component Registry 解析）

| 组件 | 版本 | 说明 |
| --- | --- | --- |
| `joltwallet/littlefs` | `^1.22.3` | 统一存储层的 `littlefs` 依赖（与 `xiaozhi-esp32-embedded` 同款；`espressif/esp_littlefs` 已从 registry 下线，用此同源替代），REQ-38 |
| `espressif/esp_lcd_qemu_rgb` | `^1.0.2` | 仅板级组件 `board_qemu` 依赖：QEMU 虚拟 RGB 面板驱动（被选中才参与构建），REQ-37 |

> 使用版本区间（`^`）的组件在构建期解析；建议固定版本以保证可复现。

## 常用命令

所有命令需在已初始化 ESP-IDF 环境的终端中执行（`idf.py` 在 `PATH` 中）：

```bash
# 初始化 IDF 环境（编译 / 运行 QEMU 只需这一步，无需 conda activate esp）
. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'

# 选择目标芯片（首次必做）
idf.py set-target esp32s3

# 交互式配置（板特有参数在 "Board: <板名> (board_<board>)" 菜单下；选板不在这里）
idf.py menuconfig

# 编译（默认 build/ 目录，勿另建 build_qemu 等特殊目录）
idf.py build

# 切换板：改工程根 CMakeLists.txt 的 BOARD，或临时用环境变量覆盖
XIAOZHI_BOARD=waveshare_amoled_175c idf.py build

# 断言工厂唯一（选板生效的硬校验）：期望 build/embedded2.elf 中 CreateBoard 唯一且为强符号 T
xtensa-esp32s3-elf-nm -C build/embedded2.elf | grep CreateBoard

# QEMU 运行（持久化镜像 + 端口 5557，详情见 docs/qemu.md）
./gen_qemu_flash.sh      # 首次 / 改了代码或分区表后
./run_qemu_5557.sh
```

## 编码规范（技术约定）

- **代码风格**：遵循 Google C++ 风格。当前仓库尚未引入 `.clang-format`/`.clang-tidy`，提交前建议对齐风格（可在工程根新增 `.clang-format` 并以 `clang-format -i` 格式化）。
- **裸名引用**：框架各层声明头统一以裸名互引（如 `#include "event_bus.h"`、`#include "state_machine.h"`、`#include "app.h"`），通过 `INCLUDE_DIRS` 暴露，不写相对路径。
- **声明与实现分离（组件布局硬约束）**：组件内**所有** `.h` 一律放 `include/` 子目录，`.cc` 留组件根（或按层聚合的层目录）；`CMakeLists.txt` 用 `INCLUDE_DIRS "<layer>/include"` 暴露，**不用** `INCLUDE_DIRS "."`；引用一律裸名（`#include "config.h"`）。各层同构：`framework/{event,state,storage,app}/include`、`main/include`、`main/state/include`、各功能模块 `main/<module>/include`（如 `main/ota/include`，每个功能模块独立建目录）、各板级组件的 `board_<x>/include`（REQ-16/26/33；示例见 `docs/board-dev.md` §1.1）。
- **总线为进程内唯一单例**：设备投递、状态机订阅/广播、应用侧订阅一律经 `EventBus::Instance()` 取用，**不再注入总线指针**（REQ-30）。
- **总线便捷取用（封装取用点）**：框架入口基类 `framework::App` 提供实例成员 `Bus()`（返回 `EventBus::Instance()`），应用侧与框架内可直接以 `Bus().Post(...)` / `Bus().Subscribe(...)` 取用，不必每处书写 `framework::EventBus::Instance()`，与 `static Listen()` 便捷订阅对称；底层单例取用点仍是 `EventBus::Instance()`，不注入指针约束（REQ-30）不变（REQ-43）。
- **状态机/上下文由应用持有**：单例的是总线，不是状态机/上下文；禁止引入 `StateMachine::GetInstance()` 或全局 `DeviceCtx`（REQ-28①）。
- **扩展而非改造框架**：应用侧通过 `framework::App` 的四个扩展点（`CreateContext` / `CreateMainStateMachine` / `SetupEventListeners` / `CreateBoardInstance`）扩展，业务态以 `constexpr framework::MainState` 在 `kUserStateBase` 扩展区定义（REQ-23/32/35）。
- **事件归属纪律**：子设备只报硬件事实；板级输入在板内归一成语义事件（`Board::EventId`）；应用服务语义走 `kAppEventBase`。任一事件必含 `(base, id)` 两级标识，载荷由产生方定义、须可平凡拷贝（REQ-14/15/31）。
- **板级无关性**：`framework/` 不含任何板型选项或板级目录；板级为独立组件，板特有配置随组件走（REQ-12/19）。
- 代码注释与提交说明使用中文（与项目规则一致）。

## 内存与任务栈纪律（片内堆为稀缺资源）

ESP32-S3 片内 DRAM 容量有限，且易被常驻任务大量占用。**新增大栈任务（解码/编解码/网络 TLS 等）必须将任务栈放到外部 PSRAM**，避免与常驻任务争用片内堆导致 `xTaskCreate*` 失败（2026-11-01 `sleep_audio` 64KB 栈放片内，QEMU 下片内堆不足致任务创建失败、睡眠音乐无声的事故）。

**2026-11-07 moe 真机复盘（强制）**：`xiaozhi_app` 的 `audio_input` 40KB + `audio_output` 24KB 原用 `kInternalFirst`，开机片内充裕时必然选中片内，两块常驻栈把片内 DRAM 吃到 `free=4543B / largest=1652B`，而 `tcp_receive` 需 **16KB 连续片内**栈（同步 handler 读 flash，按下方例外条不得搬 PSRAM）→ 冷启动第一次建连即 `接收任务创建失败`，OTA / WS 全链路不通，聊天与表情切换均无法进行。修复口径：这两个音频任务不写 NVS/Flash（音量 NVS 写在 MCP 回调，不在任务循环），改 `TaskDomain::kPsramOnly` 释放约 64KB 片内；`sleep_audio` 64KB 已在 PSRAM 跑同一套 OPUS 解码，同构可行。**教训**：片内预算是总量约束，不是碎片化约束；「省片内」不能只靠把单个任务改小，也不能靠开机再预留一块（预留是净增常驻占用，会挤掉别的任务）。

- 栈分配用 `heap_caps_malloc(..., MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)` + `xTaskCreateStaticPinnedToCore`（参考 `main/sleep/sleep_audio.cc` 与 `main/ota/ota_service.cc` 的静态栈模式）；PSRAM 不可用时回退 `MALLOC_CAP_INTERNAL`。
- **例外**：任务内若写 NVS/Flash（`spi_flash` 操作会临时关闭 cache），其栈**不得**放 PSRAM（cache 关闭期间访问 PSRAM 会挂死），须保留片内（如 OTA 任务）；此类任务须评估片内余量并检查创建返回值。
  - **同步回调同样适用本例外（2026-11-02 崩溃复盘，强制）**：网络/传输接收任务若在其**同步回调链**里派发业务 handler（handler 会读 littlefs / NVS，如 WS 下行 `emote`→数字人主题加载），接收任务本身即“会读 flash 的任务”，其栈**必须片内**——不得因“接收任务栈深、片内紧张”就搬去 PSRAM（2026-11-01 把 `tcp_receive` 搬进 SPIRAM 即违反本例外，导致关 cache 断言 `esp_task_stack_is_sane_cache_disabled()` 复位）。栈落域判定已抽为零依赖纯函数 `components/78__esp-ml307/include/receive_task_caps.h::decide_receive_task_stack_domain`，由 `test/receive_task_caps/`（host 单测）与 `test/boot/check_task_caps.sh` 规则4（静态扫描）双重锁死。
- **PSRAM 栈任务的同步回调链同样禁读 flash（2026-11-05 第二次 `human on` 崩溃复盘，强制）**：`dhuman` 渲染任务（`TaskDomain::kPsramOnly`，32KB PSRAM 栈）在交还空闲分支同步执行 `release_done_cb_`，旧实现把 `App::ResumeAfterDhRelease → ClockApp::Resume() → ClockTheme::Load() → littlefs` 的文件读取拉到 PSRAM 栈上下文，触发 `assert(esp_task_stack_is_sane_cache_disabled())` 并 `rst:0xc`；IT-7 与下行音频 e2e 均复现。修复口径：**PSRAM 栈任务只做纯内存动作（如经事件总线投递 `kDigitalHumanReleased`），会读 flash 的后置动作一律转交片内栈任务（`fw_evt` 事件循环任务，16KB 片内栈）执行**；`SetReleaseDoneHandler` 注册的回调必须遵守此红线。正向锁见 `test/boot/check_task_caps.sh` 规则 5，回归断言见 `test/boot/run_dh_repl_it7.sh` 的 `check_no_crash`。
- **moe 板片内 SRAM 与 WiFi 静态 RX 缓冲（2026-11-05 真机复盘）**：真机日志 `Init static rx buffer size: 1600 / malloc buffer fail / num: 3 / Expected to init 10 rx buffer` → `esp_wifi_init` 返回 `ESP_ERR_NO_MEM`，与 PSRAM 无关（8MB 已识别、自检通过、并入 heap）。根因是片内 DIRAM 余量不足：`CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=16384` 让 ≤16KB 小分配全落片内，加上 `CONFIG_ESP_WIFI_IRAM_OPT` / `CONFIG_ESP_WIFI_RX_IRAM_OPT` 把 WiFi 驱动指令段放进 DIRAM（基线 `idf.py -B build_moe size`：DIRAM 179408/341760，IRAM 16384 已 100% 占满）；早期 `WifiNetworkDevice::Init`（`components/board_moe/moe_network.cc`，板级 `Init()` 早于 `kBootComplete` 与应用任务装配）要 10×1600B 静态缓冲时，片内最大连续块只剩约 7.6KB。修复口径：关这两个 WiFi IRAM 优化键（IDF Kconfig 注明分别省 >10KB / >17KB，S3 上回落 DIRAM 可用堆），把 WiFi 驱动移回 flash；`CONFIG_ESP32_WIFI_*` 旧前缀是孤立键，同步关闭以免配置漂移。**代价**：WiFi 中断路径性能与关 cache 期间安全性下降，必须真机烧录回归，不得以 QEMU/构建通过代替行为验证。
- **已登记任务退出前必须注销总账（2026-11-05 真机 Guru Meditation 复盘，强制）**：`framework::task` 运行时注册表 `g_registry` 原先只增不减，任何经 `Launch` / `RegisterTask` 登记的任务若自删或被跨任务删除，条目里的 `TaskHandle_t` 就悬垂；`task_mon.cc` 的 `SampleTask` 每 `CONFIG_XZ_TASK_MON_PERIOD_MS`（默认 30s）解引用已释放 TCB → `LoadProhibited` / 板子反复重启。`clock_face` 每轮 Pause/Resume 都重建，反复接管/交还会持续累积悬垂条目，故崩溃常在运行一段时间后才出现。修复口径：退出前在**句柄仍有效时**调 `framework::task::UnregisterTask(xTaskGetCurrentTaskHandle())`（与遍历共用递归互斥锁、重复注销幂等）；新增任务不得漏，静态锁见 `test/boot/check_task_caps.sh` 规则 6，契约见 framework SPEC AC-80。
- 工程已开 `CONFIG_SPIRAM_ALLOW_STACK_EXTERNAL_MEMORY=y`，PSRAM 栈合法；所有板（`board_qemu` / `board_waveshare_amoled_175c`）均 `CONFIG_SPIRAM=y`。
- 跨任务删除静态任务：自删（`vTaskDelete(nullptr)`）无法安全释放自身栈/TCB，须由析构 / `Shutdown` 上下文 `vTaskDelete(task_)` 跨任务删除后，再 `heap_caps_free` 栈与 TCB（实现见 `sleep_audio.cc`）。
- **WithCaps 任务的删除 API（2026-11-07 复盘，强制）**：IDF 规定 `xTaskCreateWithCaps` / `xTaskCreatePinnedToCoreWithCaps` 创建的任务**必须只用 `vTaskDeleteWithCaps()` 删除**。它们以静态创建方式从 heap 借栈/TCB，裸 `vTaskDelete(NULL)` 自删时 idle 不会回收这两块内存 → 每次建连泄漏 16KB 片内栈 + TCB。`esp_tcp.cc` / `esp_ssl.cc` 的接收任务曾长期裸自删，现统一改 `vTaskDeleteWithCaps(xTaskGetCurrentTaskHandle())`（自删由 IDF 临时 cleanup task 回收，跨任务删除则直接回收）。判定抽为零依赖纯函数 `receive_task_caps.h::decide_receive_task_delete_api`，由 `test/receive_task_caps/` host 单测、生产侧 `static_assert` 与 `check_task_caps.sh` 规则 8 三重锁死。**注意**：被动断连回调可能已同步 `delete` 本对象，自删处只能取当前任务句柄，不得解引用 `this`。
- `heap_caps_malloc` 与 `xTaskCreateStatic*` 的返回值必须检查，失败不得静默（L4 静态检查纪律）。
- **接收栈常态/降级与 HWM 实测（2026-11-07 第二轮真机压测复盘，强制；栈深口径已被 2026-11-22 降栈复盘取代，见下）**：音频栈迁 PSRAM 后常态链路已打通，但高频时钟主题下发（12 轮 xiaozhi + 8 轮 clock MCP）仍出现 2 次 `接收任务创建失败`，日志 `free=27887B largest=15348B` —— 片内**总量充足、最大连续块只差 1036B**，是并发建连把 16KB 连续块切碎，不是泄漏。修复口径：`tcp_receive` / `ssl_receive` 保持 16KB 常态栈，`xTaskCreateWithCaps` 失败时按 `receive_task_caps.h::decide_receive_task_stack_depth(true)` 降级 12KB 再试一次（**不做静态栈池复用**：被动断连回调会同步 `delete` 本对象，归还槽存在删自己 / 复用终止链表 TCB 的竞态）。降级值不得低于 `kReceiveStackFloor`，且须用**真机 HWM 实测**证明安全：两个接收任务退出前经 `LogReceiveStackHwm<Depth>()` 打印峰值用量，取最大样本回填 `kMeasuredPeakUsage`，由 `static_assert` 与 `test/receive_task_caps/` UT-10 锁死；实测不支持则上调降级栈深，**不得**直接放宽下限。
- **板级依赖必须在受理入口现取（2026-11-07 moe 真机复盘，强制）**：`framework::App::Init` 步③（应用侧装配）早于步④（板级装配），任何在 Init 阶段取 `GetBoard()->GetNetwork()` 的注入都会被静默跳过。`ThemeUpdater` 的 `g_net_if` 原先只在 `DigitalHuman::EnsureLoaded()` 注入，而 `kDigitalHumanAutoEnter=false` 且开机为钟表态 ⇒ `EnsureLoaded()` 永不执行，主题自动下发即 `update failed: create http`（**不是内存分配失败**）。修复口径：照 `ClockApp::InjectNetworkIfNeeded()` 在**受理入口**（`App::UpdateDigitalHumanTheme()`）现取并注入，幂等无害；同类板级依赖（网络接口 / codec / display）一律禁止在 Init 阶段一次性注入。设备侧 `self.assets.update_and_reload` 为 user_only MCP 工具，服务端以 `skip_has_tool=True` 直调。
- **接收任务退出位必须在任务入口末尾置（2026-11-07 第三轮真机 Guru 复盘，强制）**：addr2line 定位 `pthread_mutex_lock_internal → EspTcp::DoDisconnect() → EspTcp::ReceiveTask()` 的 LoadProhibited。根因是 `ReceiveTask()` 被动断连路径**先**置 `ESP_TCP_EVENT_RECEIVE_TASK_EXIT`、**再**调 `DoDisconnect(false)`（仍访问 `this->callback_mutex_`）；主动 `Disconnect()` 只等 EXIT 位即返回，上层 `HttpClient` 随即析构释放 `EspTcp`，被动路径加锁即踩已释放内存。网络抖动（`EHOSTUNREACH`）会放大此竞态。修复口径：`EXIT`（及 `CB_DONE`）统一由 `Connect()` 里的任务入口 lambda 在 `ReceiveTask()` **完全返回之后**置位；置位所需的 `EventGroupHandle_t` 通过任务参数结构以**值**带入（`new (std::nothrow)` + 任务内 `delete`，创建失败须回滚连接），退出段**不得**再解引用 `this`。`esp_ssl.cc` 为同构路径，须同步修改。另：两个 TU 里同名同签名的 HWM 日志模板必须放**匿名 namespace**，否则链接器按 COMDAT 合并会造成日志 TAG 与任务名错配并构成 ODR 违规。
- **高频建连碎片化 OOM 治理（2026-11-07 第三轮 moe 压测复盘，强制；②③ 中的常态/降级栈深口径已被 2026-11-22 降栈复盘取代，见下）**：60 次并发主题下发（20 xiaozhi + 20 clock + 20 emoji）下，片内总量 `11475B` 但最大连续块被 16KB 接收栈反复切碎到 `6388~7668B`，导致 3 次常态栈分配失败、其中 1 次连 12KB 降级也失败，`clock_upd`（4096B）亦创建失败。治理口径三条：① `ThemeUpdater::running_` / `ClockUpdater::busy_` 必须是 `std::atomic<bool>` 的 `exchange(true)`「判忙 + 置忙」，普通 / `volatile bool` 的 check-then-set 会并发漏放、覆盖 url 并重复建连（白吃一块 16KB 片内栈）；`Launch` 失败时须原子复位忙标记，否则永久忙拒。② 接收任务常态 16KB 与降级 12KB 的创建都要有界延迟重试（`receive_task_caps.h::kReceiveTaskCreateRetry*`，20ms×2），等 IDF `vTaskDeleteWithCaps` 的 cleanup task 回收上一块栈；**不得**因压测就下调常态栈 —— `esp_tcp.cc` 明确记录 8192 片内栈曾在整棵下行 handler 树下 stack overflow。③ `framework::task::Launch` 传给 `DecidePlacement` 的必须是 `heap_caps_get_largest_free_block()`（最大连续块）而非 `heap_caps_get_free_size()`（总量）；`kInternalFirst` 任务多在关 cache 期间读 littlefs / NVS，片内瞬时不足时**先等待重试片内**，不得立即回退 PSRAM 栈。真机 HWM 实测（9 样本，最大峰值用量 `2332B`）已回填 `kMeasuredPeakUsage`，只用于校验余量，不作为降栈依据。
- **接收栈降至 8KB/6KB 与 WS 重连旧连接释放（2026-11-22 内存治理复盘，强制；取代第 148、151 条中的常态 16KB / 降级 12KB 口径）**：四个下载任务（OTA / 唤醒词模型 / 睡眠主题 / 数字人主题）合并为 `SharedDownloadService` 单一共享 worker（20KB 片内栈、懒加载；OTA 退避重试改 `esp_timer` 延迟重投，不霸占 worker）后仍出现 WS 重连接收任务创建失败，根因有二：① 旧 WS 断开后未释放，`ws_service.cc::Connect()` 建新连接前未 `DisposeWs(stale)`，旧 `tcp_receive`（原 16KB）与新建接收任务两栈并存需 32KB 连续片内块，`largest` 仅 7668B 必失败——修复为建连前先释放旧 ws（`Connect()` 跑在 `fw_ws_conn` 任务，不会自等待死锁）；② 16KB 常态栈严重浪费：下行 handler 重构（主题分段加载 / 回调轻量化）后真机 HWM 峰值仅 2332~3660B，16KB 使用率不足 23%。修复口径：常态 16KB→8192B、降级 12KB→6144B（常量收口 `receive_task_caps.h`，降级栈仍须 ≥ `kReceiveStackFloor`，`kMeasuredPeakUsage` 更新为 3660，由 `static_assert` 与 host 单测 UT-10 锁死）；8192 的旧版 overflow 发生在 handler 重构前，当前轻量化 handler + 3660B 峰值 + 1024B 余量留足 1.5~2.2x 空间。**注意**：① 两栈仍必须落片内（同步回调读 flash，见上方例外条），不得借此改回 PSRAM；② `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL` 16384→4096 只影响 `malloc` 小分配策略，**不**改变 `xTaskCreateWithCaps(MALLOC_CAP_INTERNAL)` 的栈分配，勿误当作接收栈修复手段；③ 真机须持续观察 `tcp_receive` / `ssl_receive` 的 HWM 日志（新栈深 8192/6144）与重连日志（`dispose stale ws before reconnect`），峰值逼近阈值须立即回调栈深。
- **渲染热路径必须单精度 + 数字人渲染不得与音频同核（2026-11-07 第四轮真机 WDT 复盘，强制）**：ESP32-S3 只有单精度 FPU，`rig_render.c` 的 `blit_affine` / `blit_affine_layer` **每像素**用 `double` 会落到 ROM 软件双精度库（backtrace 里的 `__subdf3_aux`），在 129600px 全画布仿射混合下单帧耗时 **16.9 秒**（帧预算 40ms）→ 独占整核 ⇒ `task_wdt` 报 `IDLE0 (CPU 0)` 未复位并反复复位（真机连失 4 次）。修复口径：① 每像素热路径一律用 `float`（矩阵求逆、包围盒这些**每图层一次**的量可保留 `double`）；② `dhuman` 渲染任务固定绑 CPU1（`core=1`），不与 `audio_input`（prio 8，绑 CPU0）抢同一核。**只绑核不改精度不够**：双精度帧本身就会独占整核数秒，IDLE 任务拿不到时间喂狗。
- **主题画布分配失败不得与「主题不可用」混为一谈（2026-11-07 真机复盘，强制）**：`ClockApp::EnsureLoaded()` 原实现在 `theme_.valid()` 为真时走 `kSkipValid` **直接返回成功、不再分配画布**；而数字人交还是非阻塞的（渲染任务空闲后才释放其 ~5.5MB PSRAM），时钟画布（2×259KB）在资源归位前必然分配失败 ⇒ 一次瞬时 NO_MEM 变成**永久**静止画面（`Start() 装载主题失败`）。修复口径：① `kSkipValid` 且画布缺失时只重试画布分配，不重复装载主题、也不置 `tried_`；② `AllocCanvas()` 两块缓冲**分别**判空（部分成功可续分配，早实现「`fb_` 非空即返回」会让另一块永远补不上）；③ `Start()` 对「主题已装载但画布没拿到」做有界等待重试（200ms×10），等数字人资源归位后再分配。

- **送显互斥不得无界等待、交还必须有超时兜底（2026-12-01 moe 真机复盘，强制）**：moe 板 `Gc9b72DisplayDevice::LockFrame()` 原用 `xSemaphoreTakeRecursive(send_mutex_, portMAX_DELAY)`，持锁方卡在 TE/esp_lcd 事务时 `dhuman` 渲染任务永久 `Blocked`，`render_idle_` 恒为 0、`unloading_` 无人清理，`kDigitalHumanReleased(id=10)` 不投递，钟表前台不恢复；后续 wake 受理链被接管/资源释放等待拖住，服务端收不到 `listen.detect`，TTS“我在”不播。修复口径：① 帧缓冲锁改 100ms 有界等待，超时调用方跳过本次绘制/送显（互斥保护不撤，禁止无锁裸写帧缓冲）；② `App` 交还启动 1s 一次性兜底定时器，由片内 `esp_timer` 任务强制清交还标记并幂等投递完成事件，PSRAM 栈渲染任务仍只做纯内存动作；③ host 单测锁死超时触发条件与完成事件一次性。**凡新增会写帧缓冲/送显的任务，必须遵守有界等待，不得再引入 `portMAX_DELAY` 帧锁。**
## 单元测试规范（验证纪律）

功能验收以**自动化单元测试**为第一事实源，**禁止**以"人工 IDE 目视 / 人工 REPL 操作 / 人工看截帧 / 人工看日志"作为验收手段。所有功能模块均须遵循本规范，新增功能先落地可自动判定的测试再写实现。

### 测试分层模型（五层；L1 含 host/QEMU 两模式，缺一层就会漏整类故障）

2026-10-14 事故复盘的固化结论：**"单元测试全绿 + 构建通过"≠ 功能正常**——PSRAM 参数不匹配 abort、CJK 字体堆不足 abort、任务栈创建静默失败（画面永不动）三类故障全部漏到用户侧，因为它们分别属于配置一致性层、资源层、集成层，而当时只有纯逻辑层有测试。

| 层 | 位置 / 命令 | 覆盖 | 抓什么故障 |
|---|---|---|---|
| L1 纯逻辑 | host：`test/<module>/` + CTest；QEMU：组件 `test/` + `-DBUILD_TESTS=1` + fork QEMU（见「L1-QEMU 组件级 UT」） | 无硬件依赖走 host；必须真实跑 ESP 外设 / 板级设备行为走 QEMU UT | 映射 / 插值 / 仲裁 / 边界错（host）；送显契约 / 设备接口参数 / 外设降级错（QEMU） |
| L2 启动链路（集成） | `test/boot/run_boot_test.sh` | QEMU 全参数启动端到端 | abort 重启循环、状态机不迁移、任务创建失败（渲染不出帧）、子模块 init 失败 |
| L3 配置一致性 | `test/boot/check_qemu_params.sh` | sdkconfig ↔ QEMU 参数 ↔ 网络拓扑 | PSRAM 模式/大小不匹配、OTA 地址不可达、flash 大小不一致、保底开关缺失 |
| L4 静态检查 | `test/boot/check_task_caps.sh` | 源码模式扫描 | 任务创建返回值未检查（静默失败）、大栈未用 PSRAM |
| L5 宿主侧/非固件代码 | fork QEMU `hw/**` C + 启动/构建脚本；验证见「L5 宿主侧 UT」 | 模拟器设备模型（音频 / 送显）、`run_qemu_*.sh` 等脚本 | guest 固件 UT 框架不覆盖的宿主侧改动被静默漏测（2026-10 QEMU 音频修复缺测教训） |

### 各层纪律

- **L1 框架**：ESP-IDF 内置 Unity（`#include "unity.h"`）。测试统一放 `test/<module>/`，host 纯逻辑测试用 `add_executable` + 链接 unity + `add_test` 接入 CTest，秒级反馈、无需 QEMU。**可测性设计优先**：新逻辑默认抽成零依赖纯函数（如 `display_font_heap.h` 的预检、`digital_human_gate.h` 的门控），使其天然可 host 测。
- **L1 统一入口（2026-10-25 反补「变异体滞留 → 不出声回归」事故，强制）**：`test/<module>/` 下各 host 工程彼此独立、**不在 IDF `BUILD_TESTS` 体系内**——`idf.py build` / `idf.py qemu` **都不会**执行它们。故 host 层**一律**用统一入口 `test/run_all_host_tests.sh`（全量；也可带模块名只跑指定模块）执行，**禁止逐目录手敲 cmake**（手敲 10 个目录 ＝ 实际一次都不会跑）。脚本逐模块 configure/build/ctest、失败不中断其余模块、报告落 `build/test_reports/<module>.xml`（及 `.ctest.log`），**任一模块失败 ⇒ 退出码非 0**。细则：脚本**不需要**激活 IDF 环境（各工程 `CMakeLists.txt` 内已有 `IDF_PATH` 回退）；**禁止**在脚本内 `source activate_idf_v6.0.2.sh`（会 exec 替换当前 shell）。
- **L1-QEMU 组件级 UT（`-DBUILD_TESTS=1`，2026-10-21 固化，显示送显优化首用）**：必须**真实跑 ESP 外设 / 板级设备**（如 `QemuDisplayDevice` 送显契约、设备接口参数、外设降级路径）又不必起全启动链路时用。此 fork 的 `idf.py` **无 `ut` 扩展**（`idf.py ut` 会被当 ninja target 报 `unknown target 'ut'`），改用 IDF 原生 `-DBUILD_TESTS=1`：
  - **结构**：被测组件内建 `test/` 子目录；`test/CMakeLists.txt`（**必须在 `test/` 直下，不得多套子目录**——`__component_add(<组件>/test)` 要求）用 `idf_component_register(SRCS "test_<name>.cc" INCLUDE_DIRS "." REQUIRES unity <被测组件>)`；`test_<name>.cc` 提供 `extern "C" void app_main(void)`（Unity 入口，`-DBUILD_TESTS` 会排除 main、由它成为入口）+ `setUp/tearDown` + `RUN_TEST`。需断言被测类内部状态时加 **test-only 只读 getter**（如 `last_flush_*()`），不改运行行为。
  - **跑法**：`idf.py -DBUILD_TESTS=1 -B build_ut build`（纳入 `<组件>::test`；UT 用独立 `build_ut`、不污染主 `build/`）→ `cd build_ut && python -m esptool --chip=esp32s3 merge-bin --output=qemu_flash_ut.bin --pad-to-size=16MB @flash_args` → fork QEMU：`/home/leiyf/esp/qemu/build/qemu-system-xtensa -M esp32s3 -m 8M -drive file=build_ut/qemu_flash_ut.bin,if=mtd,format=raw -nic user -global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=8 -global driver=w25q80,property=size,value=0x1000000 -audio none -display none -serial file:<log>`；判定串口 Unity `N Tests 0 Failures 0 Ignored`。一键脚本范式见 `test/boot/run_display_ut.sh`（仿它为各模块建）。
  - **关键坑**：① `activate` 脚本会 exec / 改 shell 上下文——**禁**在 `bash -c` 内传位置参数 + `cd "$1"`（会静默失败、无任何输出）；一律用外层 subshell `(cd X && bash -c 'source .../activate_idf_v6.0.2.sh >/dev/null 2>&1; <字面命令>')`。② 外设 busy-wait（面板 `draw_bitmap` 等 QEMU 取帧）在**独立送显任务**，不阻塞跑 Unity 的主任务——故测「同步记录的参数 / 状态」无需图形窗口；纯 fps / 时延需取帧消费者（VNC / 图形）。③ `build_ut` 与主 `build/` 隔离，UT 跑完主构建不受影响。
  - **关键坑（续·2026-10-29）**：④ **完整 framework 启动链（`app::App::Init` 全链路：建板/显示 → 广播 `kBootComplete` → 状态机 → `AppManager` 自动进前台应用）不在 `BUILD_TESTS` UT 范畴**——它归 L2 启动链路集成（正式固件 e2e，如 `test/boot/run_clock_wake_e2e.sh`）。UT 下强行起全链路会触发 UT 构建特有崩溃（`LoadStorePIFAddrError`，与真机无关，详见对话复盘）。但**组件级应用测试仍可测渲染/显示**：`framework::App` 提供 test-only `SetBoardForTest(Board*)`（`components/framework/app/include/app.h`），配合板级组件提供的共享真实显示设备（`dh_ut_shared_display()`，全局只建一台，呼应 T3/T3b 片内 RAM 约束），构造 `framework::App`（堆分配、**不调 `Init()`**）注入板级、再经 `Application::SetApp` 让被测应用取板级——被测应用取显示的两行代码（`app_->GetBoard()->GetDisplay()`）一行不动。像素级断言直读 `QemuDisplayDevice::GetFramebuffer()`（32bpp XRGB8888，小端 `0xAARRGGBB`），无需解析捕获通道。此扩展点对所有组件级应用测试通用，避免各自 hack 被测应用源码。
- **数字人跨端一致性（设备端 C 引擎 vs `xiaozhi-esp32-scripts` 预览，2026-10-22 固化）**：数字人渲染必须与预览器（单一事实源）一致，**禁止人工目视 / 看截帧**。预览器与设备端 `rig/` 同源，二者像素差须锁死在回归阈值内：
  - **golden（右侧真值）**：预览侧用真实渲染逻辑导出——`cd xiaozhi-esp32-scripts/make_human_assets/human_preview && node --experimental-strip-types tests/render_offscreen.mjs <输出目录>`（复用 `src/engine/rig.ts + render.ts` 与 `@napi-rs/canvas`，编译产物 `/tmp/eng/*.mjs`；关闭 `blink` 以隔离纯表情，导出 NEUTRAL + 每表情最强档稳定帧）。仓库内 golden 在 `test/digital_human/data/`。
  - **新鲜度校验（禁止拿旧 golden 当"与预览一致"的证据）**：golden 须与「当前预览引擎重导出的帧」逐字节一致（用 `make_human_assets/tests/diff_frames.py` 比对，应 **0.000%**）；不一致说明 golden 过时或引擎 / 主题已变，须重导后再判定。
  - **设备端判定（左侧）**：`test/digital_human_render_consistency`（ctest）逐表情用 C 引擎渲染与 golden 比对——身份检查（自身 diff < 其他表情最小 diff × 1.5，防渲染成别的表情）+ 分块一致性（整屏 <20% / 眼区 <12% / 眼子块 <18% / 眉 <8% / 嘴 <20%）。差异是两种渲染管线的固有采样差（C：565 量化 + 最近邻 + naive alpha-over；预览：Canvas 双线性 + premultiplied over），阈值是**结构正确性回归锁**，非像素级 100% 相同。
  - **每表情回归**：`test_digital_human_expressions` 遍历主题全部表情（引擎接受 + 参数逼近主题目标 + 帧与中性不同且彼此有区分度 + REPL 映射落到已存在的表情）。C 侧导帧用 `export_expr_frames`，与预览帧配对用 `tests/diff_frames.py` 量化。
  - **动作**：当前主题**无独立 `motions`**；「动作」由 3 类 behavior 承载（`pulse` 眨眼 / `sequence`、`audio` 口型），由 `test_rig_rule` / `test_rig_speech` / `test_digital_human_downlink` / `test_digital_human_listen` 覆盖行为正确性。
- **L2 启动链路（`test/boot/run_boot_test.sh [重试次数]`）**：凡改动**启动路径 / sdkconfig / QEMU 参数 / 显示字体链路 / 任务创建 / 数字人装配**必须跑。QEMU 全参数启动 65s，断言共 12 项：零 `abort()` / 零 `rst:0xc` 复位循环 / ESP-ROM 恰好 1 次（单轮启动）/ 主轴状态迁出 Booting / PSRAM 8MB 识别（ESP32-S3 八线 PSRAM 上限即 8MB，moe N16R8 真机同此）/ 主题加载 / 数字人接管 / **渲染循环首帧已提交** / **无子模块初始化失败** / **ORGANS INIT ok** / OTA 地址口径 / **REPL 冒烟**（`human happy` 回执含映射结果）。宿主 PSRAM 模拟偶发 SIGSEGV 时自动重试（已知外部缺陷，非固件问题）。UART0 落盘、UART1(REPL) 用 TCP **5597**（5590–5599 段，遵守端口纪律）。
- **L3 配置一致性（`test/boot/check_qemu_params.sh`）**：固件 `sdkconfig` 与 QEMU 启动参数是**两份独立事实，必须交叉校验**：SPIRAM 模式/大小 ↔ `run_qemu_5557.sh` 与 `.vscode/settings.json` 的 `ssi_psram` 参数（双入口）、flash 大小 ↔ `w25q80` size、OTA URL 须为 slirp 宿主机 `10.0.2.2`（局域网 IP 在 QEMU 内不可达）、`CONFIG_SPIRAM_IGNORE_NOTFOUND` 保底已开。
- **L4 静态检查（`test/boot/check_task_caps.sh`）**：`xTaskCreate*`（非 `WithCaps`）调用**必须检查返回值**（创建失败不得静默——本次 RenderTask 静默失败致画面永不动）；栈 >8KB 且片内分配给 WARN（评估 PSRAM 栈；性能关键路径如音频 40KB 可保留片内，但必须已检查返回值）。
- **L5 宿主侧/非固件代码（2026-10 QEMU 音频修复缺测教训，反补）**：fork QEMU 主机侧 C（`hw/**` 设备模型，如 `esp32s3_qemu_audio.c` / `esp_rgb.c`）与启动/构建脚本（`run_qemu_5557.sh`、`gen_qemu_flash.sh`、`test/boot/*.sh`）**不在 L1–L4 的 guest 固件 UT 框架覆盖内**，须单独验证：
  - **可测逻辑优先抽纯函数 + 扩单测**：寄存器布局 / ring buffer / 参数解析 / 字符串变换等零环境依赖逻辑，抽成纯函数后在 fork QEMU 自建 meson 单测（`/home/leiyf/esp/qemu/build`，`tests/unit`；重编 `make -C /home/leiyf/esp/qemu/build`）或 embedded2 host ctest 覆盖；脚本做冒烟（`bash -n` 语法 + 关键分支 dry-run）。**能自动化就必须自动化**，不得因"麻烦"退入手动。
  - **确因环境强绑定无法自动化**（如 WSLg/pulse 实时音频、真机外设、图形窗口取帧）→ 按"测试不可行留证"三件套记录（**属留证，不视为等价于自动化验收**，不满足上面"禁止人工验收"红线的豁免前提是"确无自动化手段"）：① **为何不可自动化**（环境依赖 / 框架不覆盖），② **已执行的替代验证**（重编通过 + 手动跑通步骤 + 观测结果），③ 标 `N/A` 而非 passed/failed。
  - **红线**：禁止既无单测又无留证地交付宿主侧改动；converge 按缺口（≥MEDIUM）拦截，不因"改动小 / 看着对"放过。
- **断言原则（2026-10-14 教训，最高优先级）**：**日志存在 ≠ 行为发生**。断言必须指向**行为结果**（首帧提交、状态迁移、REPL 回执内容、像素变化），禁止用"过程日志出现"当通过判据——`接管画面` 日志由命令路径打印，与渲染循环是否存活无关。
- **资源维度必查**：任务创建返回值、堆/栈分配失败路径、降级路径（PSRAM 失败→INTERNAL 回落、探测失败→IGNORE_NOTFOUND 降级、字体不足→跳过不 abort）须有用例或断言覆盖；发现任一资源类告警（如某模块 init NO_MEM）必须追查**同源根因**（片内为何耗尽），不得只修单点。
- **目录与命名**：测试入口 `test/<module>/test_<module>[_<aspect>].cc`，一个模块可拆多个文件；host 测试 `CMakeLists.txt` 用 `add_executable` + 链接 unity + `add_test`。
- **断言风格**：`TEST_ASSERT_EQUAL / TEST_ASSERT_TRUE / TEST_ASSERT_EQUAL_STRING / TEST_ASSERT_FLOAT_WITHIN`；覆盖正常路径**与边界**（未知输入→默认分支、空 buffer 兜底、PSRAM 失败→INTERNAL 回退）。
- **覆盖要求**：每块可测逻辑 ≥ 1 用例；映射表 / 插值 / 混合须显式覆盖修正项与边界值。
- **缺陷驱动补测（最高优先级之一）**：凡用户侧 / 线上暴露的 bug，**一律视为"对应场景的单测缺失或断言过松"**——修复实现代码的同时，**必须**更正或新增一条能精确复现该 bug 的单元测试，把触发条件锁死在用例里，确保回归不再漏出。要求：① 用例须编译/链接**真实代码**（抽成共享纯函数再测），禁止为凑绿而伪造通过；② 用例要同时证明"旧实现为何出错、新实现为何正确"（如本次 `audio_route:true` 被 `JsonGetInt` 漏判为 0 的协商 bug，须用用例锁死旧路径与新路径的差异）；③ **无新增/修正测试的修复不予合入**——不靠人工验证替代。
- **运行与门禁**：L1 host **统一入口 `test/run_all_host_tests.sh`（含受影响模块；全量亦可）** / L2–L4 `test/boot/*.sh` / L5 宿主侧按上条（fork QEMU `tests/unit`、`bash -n` 冒烟，或已留证的替代验证）；verify 阶段按改动范围跑对应层，全绿方判 AC 通过，否则驳回。**禁止以任何手动操作替代上述脚本或上述留证**。
- **"跑没跑过"必须可机器核验（2026-10-25 反补）**：L1 层"单测通过"的证据 ＝ ① 统一 runner 的**本次执行**退出码 0；② `build/test_reports/` 下对应 `<module>.xml` 报告产物（**须为本次生成**，不得拿旧报告充数）。两者缺一即视为"未执行"，按未通过处理。
- **端口纪律（硬）**：凡涉及监听端口 / 起本地 server / 连网交互的单元测试（如起 WebSocket server 模拟对端、跑本地 HTTP mock），**严禁**占用系统默认服务端口（`8000` WebSocket / `8003` HTTP / `5555`·`5557` QEMU / `5597` L2 REPL）；必须自行指定其它空闲端口（优先由系统动态分配 `bind 0` 取内核选定端口，或落测试专用高位段如 `18080`–`19099`），测毕必须释放（启用 `SO_REUSEADDR` + 析构关闭）。硬编码固定默认端口致冲突，视为规范违反、CI 拦截。细则见「约束 / 注意事项 · 单元测试端口纪律（硬）」。

## 约束 / 注意事项

- **不要修改 `managed_components/`、IDF 自身或第三方组件**；如需改动，优先在 `components/` 内以本地组件/包装方式实现。
- **不要手改生成物**：`build/`、`sdkconfig`（由 IDF 生成）、`managed_components/`。改配置走 `idf.py menuconfig` 或板级 `sdkconfig.defaults`。
- **QEMU 端口纪律（硬）**：用户日常 QEMU 固定占用 **5557**（REPL/UART1，即 `-serial tcp::5557`）。AI 自行启动 QEMU 做验证/复现时**严禁占用 5555 与 5557**，必须改用其它空闲端口（如 5590–5599 段），且 `-serial tcp::<port>` 同样避开 5555/5557（详见 `docs/qemu.md`）。
- **单元测试端口纪律（硬）**：凡单元测试需要监听端口 / 起本地 server / 进行连网交互（如起 WebSocket server 模拟对端、跑本地 HTTP mock、连真实或模拟后端），**严禁占用系统默认服务端口**——`8000`（WebSocket）/ `8003`（HTTP）/ `5555`·`5557`（QEMU）/ `5597`（L2 REPL 链路）；必须自行指定其它空闲端口，且**优先由系统动态分配**（`bind 0` 让内核选定空闲端口，再读回实际端口使用），其次才落测试专用高位段（如 `18080`–`19099`），测试结束必须释放（启用 `SO_REUSEADDR` + 析构/退出时关闭）。硬编码固定默认端口导致与常驻服务（如正在运行的 `xiaozhi-server` 的 8000/8003）或其它并发测试抢端口而冲突的，视为规范违反、CI 拦截。本纪律与「单元测试规范（验证纪律）· 运行与门禁 · 端口纪律」互引。
- **依赖方向不可反转**：`main → board_<x> → framework`；框架/板级不得 `#include` 主工程头。
- QEMU 相关问题（启动崩溃 / 卡死 / 黑屏 / 音频 hiss / 镜像重置 / 端口冲突）一律查 `docs/qemu.md`，本文不另写一份。

## 文档索引（docs/）

| 文件 | 说明 |
| --- | --- |
| `docs/event.md` | 事件系统：事件总线抽象、单例取用、两级标识 `(base,id)`、多订阅者载荷拷贝、EspEventBus / ImmediateBus 两实现、base 发牌、投递/订阅方式、约束 |
| `docs/device.md` | 设备与板级抽象：`Device` 基类、`Board` 根设备、事件归属纪律、设备域 base 清单、`CreateBoard()` 弱兜底 + `FRAMEWORK_DECLARE_BOARD` 强定义、板级无关性 |
| `docs/state-machine.md` | 状态机机制：`MainState` 两级模型、可继承的 `StateMachine`、自订阅通配、`NextState` 覆写约定、启动分支（Provision）、状态变化事件、上下文唯一、业务扩展方式 |
| `docs/board-dev.md` | 如何新增一块板：板级组件「五件套」、`FRAMEWORK_DECLARE_BOARD`、设备适配器拆分、板级输入归一、切板与工厂唯一断言、参考示例 |
| `docs/qemu.md` | QEMU 运行说明：两脚本（持久化镜像）、必需启动参数、端口纪律、sdkconfig 约束、网络 slirp、常见坑速查 |
| `docs/storage.md` | 统一存储层：`Storage::Init()` 幂等门面、`nvs()`（KV）/ `file()`（littlefs 挂 `/assets`）、分区表与依赖约定 |
| `docs/memory.md` | 内存与任务栈问题复盘：片内堆双约束（总量 + 最大连续块）与关 cache 红线、历次事故时间线（2026-11-01 ~ 2026-11-22）、当前红线清单（R1~R10）、各任务栈落域速查、验证与观察手段 |
| `docs/app-manager.md` | 应用生命周期管理（应用框架层）：`Application` 接口契约 + `AppManager` 编排（`current`/`previous`、切换/退出/非应用态算法）+ 呈现层与会话应用共存边界 + 运行入口态唯一映射点 + **新增应用强制接入步骤与约束雷区**（开发者须遵守） |

> 注：`docs/` 只承载**机制/工程类**说明；业务功能（AI 聊天、OTA、配网等）的实现与流程不在本文档与 `docs/` 范围内，属 `main/` 后续业务扩展。
