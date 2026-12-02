# 数据模型：framework 组件（现状）

> 本文是 framework 组件**实现符号的单点真源**（枚举/事件 base/常量/键值/分区/端口/落位列表），./integration-test.md 只引用语义、quickstart 从这里取字面。跨子工程落位与归属表见 `plan.md` §2；接口签名契约见 `embedded2-api.md`。

## 1. 一级/二级状态（`framework/state/include/main_state.h` + 主工程 `main/state/include/app_states.h`）

### `framework::MainState : int32_t`（8 一级态 + 扩展起点）

| 成员 | 值 | 语义 |
| --- | --- | --- |
| `kPowerOff` | 0 | A0 关机 |
| `kBooting` | 1 | A1 启动中 |
| `kRunning` | 2 | 运行中（一级；二级业务态见扩展区） |
| `kProvisioning` | 3 | A2 配网模式 |
| `kScreenOff` | 4 | A8 熄屏待机 |
| `kDeviceBindingMode` | 5 | A12 绑定模式 |
| `kLowPower` | 6 | A13 低电量保护 |
| `kFault` | 7 | AF 系统异常 |
| `kUserStateBase` | 0x100 | 二级扩展区起点（框架不感知其语义；`int32_t` 底层为容纳扩展区所必需） |

- 层级 helper：`framework::IsRunningSubState(...)` / `framework::PrimaryStateOf(...)`（AC-43）；可读名 `ToString(MainState)` 覆盖全部一级态（`state_machine.cc` 映射，如 `case MainState::kBooting: return "Booting";`）。
- **断言防假红口径**：判「8 态各恰一次」用 `\bMainState\b` 词边界；判 Booting 用字面 `Booting\.\.\.`（三点）区别于状态名 `"Booting"`。

### 应用二级业务态（主工程定义、同类型 constexpr 常量，现 7 项，AC-40/46 口径）

`app::kIdle(+0) / kAiChatting(+1) / kSleepMode(+2) / kOtaUpgrading(+3) / kAlarmRinging(+4) / kFactoryReset(+5) / kClock(+6)`——末项为时钟主题台账增量补录（偏差⑥）；二级态上溯恒为 `kRunning`。业务态主权归 `specs/specs/clock-theme|digital-human|xiaozhi-service/` 等台账，本表仅登记枚举面。

## 2. 设备级通用状态（框架状态层）

| 类型 | 文件 | 取值（现码） |
| --- | --- | --- |
| `WifiState : uint8_t`（W 轴） | `state/include/wifi_state.h` | `kWifiDown=0` / `kWifiConnecting` / `kWifiUp`（3 态；REQ-29 由 net_state 改名，REQ-44 补连接中投影） |
| `ChargerState : uint8_t` | `state/include/charger_state.h` | `kChargerAbsent=0` / `kChargerPresent`（2 态） |
| `MusicState : uint8_t` | `state/include/music_state.h` | `kMusicIdle=0` / `kMusicPlaying` / `kMusicPaused` / `kMusicDucking`（4 态） |

- C 轴/双轴派生（`CloudState` 4 值 / `NetState` 4 值 / `NetStateMachine`）归主工程 `main/state/include/app_net_state.h`（AC-44/48 口径），框架零残留。

## 3. 上下文（单一真源）

- `framework::DeviceCtx`（`state/include/device_context.h`）：`main`（默认 kBooting）/ `charger` / `soc` / `bt_connected` / `mic_muted` / `dnd` / `child_lock` / `audio_muted` / `wifi` / `music` / `state_enter_ms`——全部设备级字段，零业务词汇（AC-41）。
- `app::DeviceCtx : framework::DeviceCtx`（`main/state/include/app_device_context.h`，与基类同名分处两命名空间，AC-55）：追加 `chat_phase`（默认 0）/ `main_saved`（默认 kIdle）/ `net`（双轴快照）。

## 4. 事件 base 发牌清单（AC-70 真源）

| base | 声明/定义处 | 发牌方 | 域 |
| --- | --- | --- | --- |
| `kBoardEventBase` | `framework/event/include/event_bases.h` / `event/event_bases.cc` | 框架 | D0 板级输入语义/故障 |
| `kWakeEventBase` | 同上 | 框架 | D11 唤醒检测（语义归 `specs/specs/wake/`） |
| `kImuEventBase` / `kPmuEventBase` / `kNetworkEventBase` / `kRtcEventBase` | 同上 | 框架 | D2/D3/D6/D7 设备域 |
| `kSystemEventBase` | 同上 | 框架 | 启动流程信号 |
| `kProvisionEventBase` | 同上 | 框架 | 框架级服务域（REQ-47） |
| `kStateEventBase` | `framework/state/include/state_change.h` / `state/state_change.cc` | 框架状态层 | 状态变化广播 |
| `kAppEventBase` | `main/include/app_events.h` / `main/app_events.cc` | 主工程 | 应用服务域 |

共 **8+1+1**；同一 base 全树至多一处定义；通配订阅常量 `kAnyEventBase=nullptr / kAnyEventId=-1`（`event/include/event_types.h`）。

## 5. 各域事件 id（base 内从 0 起）

| 枚举 | 成员（现码） | 备注 |
| --- | --- | --- |
| `Board::EventId`（board.h，无 enum class） | `kFault=0`(载荷 `FaultInfo{int32_t code}`) / `kVoiceListening` / `kScreenToggle` / `kPowerOff` / `kFactoryReset` / `kSkip=5` / `kConfirm=6` / `kEnterProvision=7` / `kUserText=8`(载荷 `UserTextInfo`, UTF-8 上限 1024B) / `kHumanAction=9`(载荷 `HumanActionInfo`) / `kUserAbort=10` | 5–7 为 REQ-41/45 追加（值序不动）；8–10 为板级 REPL 供给增量（say/human/abort 命令语义归 digital-human/时钟主题台账，登记于此保持值序事实） |
| `NetworkDevice::EventId`（network.h） | `kNetworkUp=0` / `kNetworkDown=1` / `kNetworkConnecting=2` / `kNetworkConnectFailed=3` | REQ-44/45 追加；`EmitNetworkXxx` protected 发射器 |
| `Imu / Pmu / Rtc / Wake` 的 `EventId` | 各自设备头内聚（imu.h:16 / pmu.h:15 / rtc.h:15 / wake.h:23） | 设备层 `enum EventId` 命中恰 **6** 文件（含 board.h，AC-9 现口径） |
| `SystemEventId : int32_t`（system_event.h） | `kBootComplete=0` | `App::Init()` 末端广播，驱动退出 kBooting |
| `ProvisionEventId : int32_t`（provision_event.h） | `kProvisionOk=0` / `kProvisionFail` | 可读名 `'kProvisionEventBase::<id>'`，未知回落 Unknown |
| `StateChangeId`（state_change.h） | `kMainStateChanged=0` | 载荷 `MainStateChange{from,to,primary_from,primary_to}`；不设「无变化」哨兵（仅实际变化才广播） |
| `AppEventId : int32_t`（main/include/app_events.h） | `kBindOk=0 / kCloudUp / kCloudDown / kCloudConnecting / kWakeFailed / kXiaozhiIdleTimeout / kBindStateSynced` | 应用域 7 项（登记；主权归各应用台账） |

`EventView`（`event/include/event_types.h`）为订阅回调的只读事件视图（base/id/载荷指针）。

> **触摸输入事件增量（20261105_add-touch-events）**：`Board::EventId` 在既有 0~10 之后追加 7 项，**11 保留给 AC-73 睡眠切换意图不占用**，新增项自 12 起顺延；全部落在既有 `kBoardEventBase` 内、零新增 base、声明/定义成对计数不变。逐项取值、载荷与判定阈值见 §11（本轮为设计态推荐口径，出口卡点答复后定稿）。

## 6. 存储键值与挂载（F-6 真源）

| 项 | 现值 | 落点 |
| --- | --- | --- |
| NVS namespace | `"nvs"`（固定，不对外暴露 Open） | `storage/nvs/nvs_backend.cc` `nvs_open("nvs", NVS_READWRITE, …)` |
| 配网凭据键 | `wifi_cred`（标记）+ `wifi_ssid` + `wifi_pass`（明细，STA 主链路预留）；`HasWifiCredential()` 仅判 `wifi_cred` 存在 | `framework/state/include/provision.h`（`Provision::kWifiCredKey` 等） |
| 绑定缓存键 | `bound_flag`（`uint8_t`；沿用框架时期键名避免存量数据失效） | 主工程 `main/state/include/binding.h`（主权归应用/ota 台账，登记于此） |
| littlefs 分区标签 | `assets` | `storage/storage.cc` `kStoragePartitionLabel[] = "assets"`（**偏差①**：旧 tasks 记 `storage`，现码/分区表/注释三方一致为 `assets`） |
| littlefs 挂载基路径 | `/assets` | 同上 `kStorageBasePath` |
| 分区表（qemu） | `assets, data, littlefs, , 0x9E0000`（16MB 布局，ota_0/1 各收 3MiB） | `components/board_qemu/partitions.csv` |
| 分区表（1.75C） | `assets, data, littlefs, 0x800000, 8M` | `components/board_waveshare_amoled_175c/partitions.csv` |

## 7. 落位清单（计数断言真源，AC-20/21/30/40 口径）

- **设备层** `framework/device/`（16 头 + 1 实现）：`board.h / board_declare.h / camera.h / codec.h / device_base.h / device_manager.h / devices.h / display.h / imu.h / lamp.h / led.h / network.h / pmu.h / rtc.h / touch.h / wake.h` + `board.cc`（工厂弱兜底同处本层，AC-39）。设备层无 `include/` 子目录，经组件 INCLUDE_DIRS 的 `"."` 裸名可达。
- **事件层**：声明 **9**（`event/include/`: `esp_event_bus.h / event_base.h / event_bases.h / event_bus.h / event_names.h / event_types.h / immediate_bus.h / provision_event.h / system_event.h`）/ 实现 **4**（`esp_event_bus.cc / event_bases.cc / event_bus.cc / event_names.cc`）。
- **状态层**：声明 **8**（`state/include/`: `charger_state.h / device_context.h / main_state.h / music_state.h / provision.h / state_change.h / state_machine.h / wifi_state.h`）/ 实现 **6**（`charger_state.cc / music_state.cc / provision.cc / state_change.cc / state_machine.cc / wifi_state.cc`）。
- **入口层** `framework/app/`：`include/app.h` + `app.cc`。
- **存储层** `framework/storage/`：`include/storage.h` + `storage.cc` + `nvs/include/nvs_backend.h` + `nvs/nvs_backend.cc` + `littlefs/include/file_backend.h` + `littlefs/file_backend.cc`。
- **配网服务层** `framework/provision/`：`include/provision_service.h` + `provision_service.cc`（AC-68）。
- 框架 `CMakeLists.txt` `FRAMEWORK_INCLUDE_DIRS` 现为 14 项：`"."`、`event/include`、`state/include`、`app/include`、`storage/include`、`storage/nvs/include`、`storage/littlefs/include`、`ws/include`、`transport/include`、`message/include`、`mcp/include`、`mqtt/include`、`provision/include`、`display_font/include`（末项随字体归属；ws/transport/message/mcp/mqtt/display_font 六子层主权归跨组件规格）。AC-38 的「INCLUDE_DIRS 减为两处」只作历史读法。
- 主工程 `main/CMakeLists.txt` `INCLUDE_DIRS` 现为 8 项：`include`、`state/include`、`app/include`、`ota/include`、`clock/include`、`emote/include`、`xiaozhi/include`、`digital_human/include`（AC-56 判据「含 include 与 state/include、不含裸 `.`」）。

## 8. 选板与构建配置（AC-12/13/14/35/71 真源）

| 项 | 现值/落点 |
| --- | --- |
| 单一选板变量 | 工程根 `CMakeLists.txt`：`set(BOARD "qemu")`，可被 `XIAOZHI_BOARD` 环境变量覆盖（不落盘）；非法值 `message(FATAL_ERROR)` 并报可选板清单 |
| 板集 | `qemu` / `waveshare_amoled_175c` / `moe`（三板，偏差⑩）；板组件目录 `components/board_${BOARD}` |
| sdkconfig 隔离 | `set(SDKCONFIG "${CMAKE_CURRENT_LIST_DIR}/sdkconfig_${BOARD}")`（per-board 独立配置状态，根治历史假绿切板，偏差⑨；历史 rm-sdkconfig 三连取证口径存档于 quickstart） |
| 板级配置头 | `components/board_<x>/include/config.h`（偏差⑤）；硬件常量为字面宏（如 QEMU `BOARD_DISPLAY_WIDTH 466`、`BOARD_DISPLAY_HEIGHT`） |
| QEMU 板级 Kconfig | `components/board_qemu/Kconfig`：`BOARD_QEMU_PROVISIONING` / `BOARD_QEMU_CONSOLE_REPL` / `BOARD_QEMU_MIC_INPUT_GAIN_PCT`（行为/调参三项，零硬件常量，DEC-4 裁定域） |
| 主工程 Kconfig | `main/Kconfig.projbuild`：仅项目级 `config OTA_URL`——**零板级参数**（AC-12 ↔ ota AC-7 交叉锚点，本轮实证） |

## 9. 运行观测面（quickstart 运行节引用）

- QEMU 端口纪律：**5590–5599 段**；REPL 命令通道 TCP **5597**（`CONFIG_BOARD_QEMU_CONSOLE_REPL` 门控）；禁 5555/5557（用户侧实例）。
- REPL 命令面（qemu_console_repl.cc）：`version/heap/tasks/restart/wake/screen/power/skip/ok/prov`（skip/ok/prov 为配网/绑定出口手测路径，AC-61/65 运行重验入口）。
- 启动自测：`test/boot/run_boot_test.sh`（L2：`Booting->` 迁移断言 + REPL 冒烟）。
- 关键日志字面：`[app] boot screen on: Booting...`（application.cc 上屏回执，AC-67⑤ 运行判据目标行）。

## 10. 任务域（task 子层 · 20261101_task-launcher 新增，F-9/AC-74~79 真源 · **已冻结 2026-11-01**）

### 类型与枚举（`task/include/task_spec.h`）

| 类型/枚举 | 取值 | 语义 |
| --- | --- | --- |
| `TaskDomain` | `kInternalFirst=0` / `kPsramFirst=1` / `kPsramOnly=2` | 放置域：片内优先（internal 8bit 可执行域失败回退 PSRAM）/ PSRAM 优先（PSRAM 失败回退内部，仅 fw_ws_conn 现有语义保留）/ 仅 PSRAM（不回退，dhuman、moe_wake） |
| `TaskCriticality` | `kStartupCritical=0` / `kOptional=1` | 关键性：启动关键（失败由调用方中止）/ 运行期可选（失败降级） |
| `TaskSpec` | `name / stack_bytes / priority / core / domain / critical` | 六要素描述符（各模块常量自持，design §5.2 基线表） |

### 监控 Kconfig 键（工程级默认，板级 sdkconfig_${BOARD} 覆写）

| 键 | 默认值 | 语义 |
| --- | --- | --- |
| `CONFIG_XZ_TASK_MON_ENABLE` | y | 常驻水位监控开关 |
| `CONFIG_XZ_TASK_MON_PERIOD_MS` | 30000 | 采样周期（ms） |
| `CONFIG_XZ_TASK_MON_INTERNAL_MIN_BYTES` | 16384 | 片内堆剩余告警阈值（free 与 largest-block 双口径取小） |
| `CONFIG_XZ_TASK_MON_SPIRAM_MIN_BYTES` | 65536 | PSRAM 堆剩余告警阈值（域不存在自动失效） |

### 外部登记表（第三方 78__esp-ml307，`task/` 层静态记录，不迁移不采样）

| 任务名 | 栈 B | 创建处 |
| --- | --- | --- |
| modem_receive | 2048 | at_uart.cc:163-167 |
| modem_event | 6144 | at_uart.cc:170-174 |
| tcp_receive | 8192 | esp/esp_tcp.cc:93 |
| udp_receive | 3072 | esp/esp_udp.cc:67 |
| ssl_receive | 4096 | esp/esp_ssl.cc:62 |
| （MQTT 内部任务） | 4096 | esp/esp_mqtt.cc:24 |

### 落位增量

- 框架 `task/` 子层：`task/include/task_spec.h`、`task/include/task_launcher.h`、`task/task_launcher.cc`、`task/task_mon.cc`（监控任务实现与 `kExternalTasks` 登记）；`CMakeLists.txt` `FRAMEWORK_INCLUDE_DIRS` 追加 `task/include`（14→15 项）。
- 聚合脚本：`test/boot/check_task_caps.sh` 扩展——新增规则：①门面外系统任务创建接口直接调用零命中（白名单：`task/task_launcher.cc` + `components/78__esp-ml307/**`）；②聚合各模块 `TaskSpec` 表输出栈总账与预算合计（stdout 报表，AC-75/79 判据产物）。

## 11. 触摸输入事件面（F-10 · 20261105_add-touch-events 真源）

> 本节为 **设计态推荐口径**：CHK-6~11 / DEC-7~12 答复后回写定稿并随契约冻结；当前未冻结、无实现代码对应。 [← 20261105_add-touch-events]

### 11.1 输入语义事件 id（`Board::EventId` 续表，base 恒 `kBoardEventBase`）

> 编号纪律：既有 0~10 取值与顺序零改判；11 保留给 AC-73「睡眠切换意图」（现码未落地，不占用、不改判）；新增项自 12 起顺延。 [← 20261105_add-touch-events]

| 值 | 成员 | 载荷 | 语义 |
| --- | --- | --- | --- |
| 12 | `kTouchDown` | `TouchEventInfo` | 接触开始（按压沿） |
| 13 | `kTouchUp` | `TouchEventInfo` | 接触结束（释放沿） |
| 14 | `kTap` | `TouchEventInfo` | 单击（短接触且位移不足） |
| 15 | `kSwipeUp` | `TouchEventInfo` | 上滑 |
| 16 | `kSwipeDown` | `TouchEventInfo` | 下滑 |
| 17 | `kSwipeLeft` | `TouchEventInfo` | 左滑 |
| 18 | `kSwipeRight` | `TouchEventInfo` | 右滑 |

- 可读名映射：`framework/event/event_names.cc` 逐项覆盖 12~18、每项恰一次，未知 id 回落 `Unknown`；既有 0~10 映射零改判（AC-86）。
- 判定为「无手势」时**不投递任何事件**，不存在「无手势事件 id」（AC-82）。

### 11.2 载荷 `TouchEventInfo`（`framework/device/board.h`，可平凡拷贝 POD）

| 字段 | 类型 | 取值 / 哨兵 | 说明 |
| --- | --- | --- | --- |
| `type` | `TouchGestureType` | `kNone=0` / `kContactBegin` / `kContactEnd` / `kTap` / `kSwipe` | 手势类型；`kNone` 仅用于「无手势」内部返回，不上总线 |
| `direction` | `TouchDirection` | `kNone=0` / `kUp` / `kDown` / `kLeft` / `kRight` | 非滑动事件恒 `kNone` |
| `start_x` / `start_y` | `int32_t` | `kCoordUnknown = -1` | 接触起点；坐标不可得时填哨兵 |
| `end_x` / `end_y` | `int32_t` | `kCoordUnknown = -1` | 接触终点；坐标不可得时填哨兵 |
| `duration_ms` | `uint32_t` | 0 起 | 接触到释放的时长 |
| `coords_valid` | `bool` | `false` = 坐标未知 | 无坐标真机板恒 `false`，坐标字段不参与判定 |
| `simulated` | `bool` | `true` = 虚拟板命令注入 | 模拟来源显式标记，不得冒充真实触摸 |

- 编译期护栏：`static_assert(std::is_trivially_copyable<TouchEventInfo>::value, ...)`，与现有带载荷输入发射器的护栏同款（AC-81、`docs/event.md` §9）。
- 投递走 `Board::EmitInput(EventId, const T&)` 既有模板重载，**不新增发射器、不新增事件构造工厂**（AC-18/84）。

### 11.3 判定阈值与配置键（推荐默认，待 CHK-10 答复定稿）

| 键 | 推荐默认 | 语义 |
| --- | --- | --- |
| `CONFIG_XZ_TOUCH_SWIPE_MIN_RATIO_PCT` | 12 | 主轴位移达屏短边 12% 才可能判滑动 |
| `CONFIG_XZ_TOUCH_AXIS_DOMINANCE_PCT` | 60 | 主轴位移占总位移 ≥60% 才算方向显著 |
| `CONFIG_XZ_TOUCH_TAP_MAX_MS` | 300 | 点击时长上限 |
| `CONFIG_XZ_TOUCH_SWIPE_MAX_MS` | 1000 | 滑动时长上限 |
| （既有）三击窗口 | 500000 us | 既有三击唤起窗口，**零改判**（AC-88） |

- 判定纯函数只吃显式阈值入参、不读配置符号（保证 host 可测、零 ESP 依赖）；工程级默认 + 板级 `sdkconfig_${BOARD}` 覆写，与 F-9 监控参数同款口径。
- 判「无手势」的四条：位移不足 / 主轴占比不足 / 超过时长上限 / `coords_valid=false` 却要求方向。

### 11.4 三板标记取值矩阵（零伪造事实的数据面）

| 板 | `coords_valid` | `simulated` | 允许的方向取值 |
| --- | --- | --- | --- |
| 有坐标真机板（1.75C） | `true` | `false` | 四向 + `kNone` |
| 无坐标真机板（moe） | `false` | `false` | 仅 `kNone`（四向事件本期不做） |
| 虚拟板（QEMU） | 注入轨迹可带坐标 | `true` | 四向 + `kNone` |

### 11.5 落位增量

- 新增 `framework/device/touch_gesture.h`：零 ESP 依赖判定纯函数（与 `network_quality.h` 同款同层，沿用该层 `INCLUDE_DIRS "."` 裸名可达口径，§7 计数不变）。
- 改 `framework/device/board.h`：`EventId` 追加 12~18、`TouchEventInfo` / `TouchGestureType` / `TouchDirection` 定义。
- 改 `framework/event/event_names.cc`：可读名映射追加 7 项。
- 板级三组件各自触摸适配器：落点义务见 `design.md` §6.4，**契约主权归各板组件规格**（DEC-12）。
- 新增 `test/touch_gesture/`（host 纯逻辑测试）+ `test/run_all_host_tests.sh` 模块清单追加该模块；命名与断言风格按 `AGENTS.md` §单元测试规范。
- **不变项**：事件 base 发牌面 8+1+1、`FRAMEWORK_INCLUDE_DIRS` 15 项、事件层声明/实现计数 9/4。
- **计数增量**：设备层头 16→17（新增 `touch_gesture.h` 1 头；`board.h` 为既有头改写、不增计数）；AC-8 的「派生计数 ≥11」下界不受影响，AC-20/30 的计数类断言按 §7 现状口径复核。

**变更记录**
- 20261020_framework 迁移建表：计数（16/9/4/8/6/13/8 项）与取值按现码校正（偏差⑥）；挂载标签/基路径按码对齐 assets（偏差①）；板集、sdkconfig 隔离、QEMU 板级 Kconfig、Board::EventId 8–10 号外增量均为「实现已在、旧文未载」的现状登记。
- 20261101_task-launcher 新增 §10 任务域：TaskDomain/TaskCriticality/TaskSpec 六要素、监控 Kconfig 四键、第三方外部登记六任务、task 子层落位与聚合脚本扩展（INCLUDE_DIRS 14→15 项增量登记）。
- 20261105_add-touch-events `DM-CHA-03` · **pending-impl-sync** · 新增 §11 触摸输入事件面（事件 id 12~18 / `TouchEventInfo` POD / 判定阈值 Kconfig / 三板标记矩阵 / 落位增量）；原因：方案 A 需符号级真源承接 AC-80~87；关联 AC：AC-80/81/82/85/86/87；batchId：`20261105_add-touch-events-B1`；对端同步：`spec.md` F-10、`design.md` §6、`-api.md` §9。本节为设计态推荐口径，出口卡点答复后定稿、契约未冻结。

## 12. 设备凭证存储面（F-11 · 20261109_device-http-auth 真源 · **已冻结 2026-11-09**）

> 单点真源：凭证持久化的 namespace / 键 / 取值口径只在本节定义；`-api.md` C-1 §10 与固件实现引用此处，不另立副本。 [← 20261109_device-http-auth]

### 12.1 NVS 键面

| 项 | 取值 | 语义 |
| --- | --- | --- |
| namespace | 门面固定 namespace（`nvs`，见 `storage/` 既有设计 IP-5） | 设备凭证域，经统一存储门面（`storage/`）读写，**不得**绕过门面直调 nvs API、**不另开**第二 namespace（实现期发现门面为固定 namespace 设计，从冻结稿 `dvc_auth` 修正对齐——DM 修正 2026-11-09） |
| 键 | `ws_token` | 设备访问令牌（OTA 响应 `websocket.token`，服务端 `AuthManager` HMAC-SHA256 签发的 Base64 串） |
| 值类型 | 字符串 | 空 = 无凭证（读取方按「无凭证 → 不携带鉴权头」处理，不伪造空 Bearer） |

### 12.2 写入与直载口径

- **写入**：OTA 响应解析成功且 `token` 非空 ⇒ 覆盖写并持久化；token 为空/缺失/解析失败 ⇒ **不写**（保留既有值）（AC-91）。OTA 是唯一生产写入方；`Clear()` 仅供测试与诊断，生产链路零调用。
- **直载**：存储门面初始化时随 namespace 直载内存缓存，启动早期（OTA 未完成前）读取命中上次持久化值（AC-91 重启场景）。
- **明文存储接受度**：与 WiFi 凭据同级（DEC-5）；TLS 属后续独立需求（本期不做）。

**变更记录**
- 20261109_device-http-auth `DM-CHA-03` · **frozen（20261109_device-http-auth-B1）** · 新增 §12 设备凭证存储面（namespace `dvc_auth` / 键 `ws_token` / 写入直载口径）；原因：方案 A 需符号级真源承接 AC-91；关联 AC：AC-91；batchId：`20261109_device-http-auth-B1`；对端同步：`spec.md` F-11、`design.md` §7、`-api.md` C-1 §10、`integration-test.md` IP-10。CHK/DEC 按用户授权以推荐答案裁定（`checklists.md` 留痕）。
