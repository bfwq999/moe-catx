# plan.md — framework 公共·主纲（设计现状）

> 本文是 framework 组件（设备/事件/状态框架 · embedded2）的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`embedded2-api.md`（接口契约 + 跨接口流程 + 内部边界 + **偏差与对齐记录 / 校正记录 / 口径迁移台账**）、`data-model.md`（枚举/事件 base/常量/存储键值/分区与端口）、`quickstart.md`（端到端验证命令单点真源，TP 编号对齐 `../plan/unittest.md`）、`checklists.md`（确认区：DEC 决策历史 + 按需求 ID 分节的 CHK/DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-21 迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、模块 `.h` 入 `include/`、PascalCase 类型/snake_case 变量、可测性"能 host 就不 QEMU"、QEMU 端口纪律 5590–5599）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**
>
> **本需求基线符合性（20261105_add-touch-events）：通过**——按 constitution I-5，该子工程 `AGENTS.md` 无「跨工程基线（CB）」小节，故只核对工程特有条款与 `docs/` 细规范：① 依赖方向恒 `main → board_<x> → framework`、框架零业务语义、板级不感知状态（`AGENTS.md` §分层、`docs/device.md` §2）；② 板级输入在板内归一为语义事件、经保护出口唯一投递（`docs/device.md` §2、`docs/board-dev.md` §3）；③ 事件标识 base+id 两级、载荷可平凡拷贝、base 统一发牌且全局唯一（`docs/event.md` §2/§3/§9）；④ 声明头入 `include/`、源码裸名引用（`AGENTS.md` §编码规范）；⑤ 验收以自动化单元测试为第一事实源、能 host 就不 QEMU（`AGENTS.md` §单元测试规范）；⑥ QEMU 验证端口限 5590–5599、禁 5555/5557（`AGENTS.md` §约束）。方案 A 零新增 base、零主工程头引用、零状态词入框架、判定逻辑可 host 编译，逐条不违；契约冻结前复检、冻结后再复检一次。

> **SPEC 增量日志**
> - 2026-11-01 [需求→设计] 新增 F-9/AC-74~79（20261101_task-launcher）：统一任务创建门面 + 栈总账 + 放置回退 + 常驻水位监控 + 第三方登记；对端同步：design §5 新增机制节、embedded2-api §8、data-model §10、integration-test IP-6/IP-7、quickstart §验证增补。
> - 2026-11-05 [设计→需求] `D-CHA-02` · **pending-impl-sync** · 新增 §6「屏幕触摸输入事件面（F-10/AC-80~90）」；原因：用户新增触摸/点击/四向滑动事件并拍板方案 A（语义事件面 + 共享判定纯逻辑，零新增 base）；变更项：§1 上下文、§2 落位、§3 门禁、§4 自研举证、§6 全节；关联 AC：AC-80~90；batchId：`20261105_add-touch-events-B1`；对端需求份回写结果：`spec.md` 顶部增量日志 `F-CHA-01` + F-10/AC-80~90 + 跨功能性基线「触摸输入基线」。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++17（ESP-IDF v6.x），框架侧 `framework` 命名空间；应用侧 `app` 命名空间（归主工程） |
| 目标平台 | ESP32-S3 单一目标平台（真机板与 QEMU 虚拟板同属该构建，无「非 ESP 平台」兼容分支——AC-31；mcp 子层双态属 `specs/specs/mcp/` 域，偏差⑦） |
| 主要依赖 | ESP-IDF 内置：`esp_event`（总线底座，含 ISR 路径）、`nvs_flash`、`littlefs`（存储后端）、`esp_netif`（W 轴链路事件消费）；框架设备层零板级驱动依赖（驱动属板级组件——AC-16 撤销后的边界口径） |
| 存储 | 框架横切门面：nvs 键值后端（固定 namespace）+ littlefs 文件后端（挂载标签/基路径现值 assets 域，偏差①）；NVS 硬依赖中断、文件降级不阻断（AC-58） |
| 测试框架 | 结构断言（grep/文件存在性/行序）为主、`idf.py build` + `nm` 符号判定为构建级判据（本轮不执行，历史留档）、QEMU 运行观测为结论级（test/boot 启动测试 + REPL 端口 5597）；mcp/state 等子层 host 测试归各跨组件规格 |
| 性能目标 | 无量化目标（SC=N/A）；机制约束：总线队列化非阻塞背压、多订阅者各自完整收到、状态变化仅实际变化才广播 |
| 约束（AGENTS 红线） | ① 依赖方向恒 `main → board_<x> → framework`，框架不引主工程头、板级不感知状态；② 框架零业务语义（REQ-47 后例外：配网服务为框架在册能力）；③ 主工程零板级参数（AC-12 ↔ ota AC-7 交叉口径）；④ 被零残留断言的标识符不入注释（假红防线）；⑤ QEMU 验证端口 5590–5599、禁 5555/5557 |
| 规模/范围 | `components/framework/` 十二个能力子层（见 §2）+ `components/board_qemu / board_waveshare_amoled_175c / board_moe`（板级供给侧，契约各归其组件规格）+ 工程根选板与 sdkconfig 隔离机制 |
| 本需求增量（20261105_add-touch-events） | 手势判定为**零 ESP 依赖的纯逻辑**（可在 host 编译与断言）；触摸语义事件全部落既有板级输入域、**零新增 base**；三板按「是否具备连续坐标」分级；判定阈值工程级默认 + 板级覆写。方案之纲见 §6，取值真源 `data-model.md` §11，接口契约 `-api.md` §9 |

## 2. Project Structure（框架子层 + 跨组件归属表）

```
xiaozhi-esp32-embedded2/
├── CMakeLists.txt                     # 工程根：单一选板变量 set(BOARD "qemu") + XIAOZHI_BOARD 覆盖 + 板清单 + sdkconfig_${BOARD} 隔离（AC-12/71；真源 quickstart）
├── main/                              # 主工程（消费方）：应用入口派生/主轴状态机派生/业务态常量/C 轴网络轴/绑定事实（各归跨组件规格，本组件只登记契约面）
├── components/
│   ├── framework/                     # 本组件（独立可编译组件，板级无关）
│   │   ├── CMakeLists.txt             # 构建登记 + INCLUDE_DIRS 分层列表（AC-21 真源在 data-model）
│   │   ├── app/                       # 入口基类 App（5 扩展点 + Bus/Listen/Provision）→ 本组件 F-5
│   │   ├── device/                    # Device/Board/D1–D11 子设备接口 + 工厂弱兜底 → 本组件 F-3（wake.h 事件面归属 specs/specs/wake/）；本需求在同层追加 touch_gesture.h（零 ESP 依赖的手势判定纯函数）→ F-10
│   │   ├── event/                     # EventBus 抽象 + esp_event 封装 + 发牌（8 base）+ 事件名映射 → 本组件 F-2
│   │   ├── state/                     # StateMachine 类化 + MainState 枚举 + 状态变化事件 + wifi_state（W 轴）→ 本组件 F-4
│   │   ├── storage/                   # 门面 + nvs/littlefs 双后端 → 本组件 F-6
│   │   ├── provision/                 # 配网服务（REQ-47 上提）+ 配网事件域消费面 → 本组件 F-2/F-7（服务端语义归属 specs/specs/wifi-provisioning/）
│   │   ├── ws/                        # 云端会话传输服务框架层 → 归属 specs/specs/websocket2/
│   │   ├── transport/                 # 逻辑传输抽象 → 归属 specs/specs/transport/
│   │   ├── mqtt/ message/             # 传输通道与消息封装 → 归属 specs/specs/transport/
│   │   ├── mcp/                       # 设备侧 MCP（含 host 双态）→ 归属 specs/specs/mcp/
│   │   └── display_font/              # 字体渲染引擎 → 归属 specs/specs/font-render/（已迁移，其 AC-11 含 qemu 点阵回落口径）
│   ├── board_qemu/                    # QEMU 虚拟板：显示/网络/控制台 REPL/配网开关 → 归属 specs/specs/qemu/
│   ├── board_waveshare_amoled_175c/   # 1.75C 真机板 → 归属 specs/specs/board-waveshare-amoled-175c/
│   ├── board_moe/                     # 第三板 moe（偏差⑩）→ 归属 specs/specs/board-moe/
│   └── 78__esp-ml307/                 # 模组适配（vendored 组件，网络驱动供给侧）
└── test/boot/run_boot_test.sh         # L2 启动测试：Booting→迁移断言 + REPL 冒烟（quickstart 运行节）
```

**归属口径**：`framework/ws|transport|mqtt|message|mcp|display_font` 六子层物理在本目录、规格主权在对应跨组件规格（各已迁移台账，见上表）；本组件规格仅承载其**框架侧边界事实**（目录存在、板级无关、不违依赖方向）。`device/wake.h` 事件枚举与 `kWakeEventBase` 发牌在框架、唤醒语义归 `specs/specs/wake/`。`provision/` 为 REQ-47 上提的框架在册能力（AC-68），其配置页端点与凭据写入闭环细则归 `specs/specs/wifi-provisioning/`（AC-69 登记）。主工程 `main/` 各业务域（xiaozhi 会话/clock 主题/emote/digital_human/assets 内容/ota/client）分别归 `specs/specs/xiaozhi-service|clock-theme|digital-human|asset-build|ota/` 等台账。

**本需求落位补充（20261105_add-touch-events）**：新增判定头沿用 `framework/device/` 既有「声明与实现同层、经组件 `INCLUDE_DIRS` 的 `.` 裸名可达」口径（`data-model.md` §7），不新建壳目录、不改 `INCLUDE_DIRS` 计数（AC-21/38 结构断言零回归）；板级三组件的适配落点按 DEC-12 归属各自组件规格，本设计份只登记义务矩阵（§6.4）、不复制其契约；主工程 `main/digital_human/` 下未接线的时间手势控制器属遗留资产，本期不动、不复用、不删除（DEC-7）。

**本需求落位补充（20261109_device-http-auth）**：`framework/` 新增 `auth/` 子层（声明 `include/` + 实现同层，随 storage/task 口径）——`device_token.h/.cc`（凭证单点，持久化经 `storage/` 门面；核心语义 header-only 零 IDF 依赖 + `Backend` 注入缝供 host 测试）、`nvs_token_backend.h/.cc`（生产持久化后端，data-model §12 键面）、`auth_http.h/.cc`（`Http` 装饰器，令牌经构造注入 getter，host 可测）、`auth_network_interface.h`（`NetworkInterface` 包装，header-only）；组件 `CMakeLists.txt` 源登记与 `INCLUDE_DIRS` 增量同步；工程根 `CMakeLists.txt` 增 `XIAOZHI_SDKCONFIG` 环境覆盖钩子（与既有 `XIAOZHI_BOARD` 覆盖同款惯例，IT-10 测试隔离必需——否则 QEMU 固件必然指向用户常驻服务，违反端口纪律）；`78__esp-ml307` vendored 组件零改动；装配点在主工程 `app::WithDeviceAuth()`（application.h/cc，包装板级 `GetNetworkInterface()` 返回值、进程内缓存，六个消费点全走它）；`ws/` 子层令牌来源改读 `ResolveTokenWithFallback`（凭证单点优先、空回落配置值，归属 `specs/specs/websocket2/` 的边界事实零改判，仅消费面接线）。 [← 20261109_device-http-auth]

## 3. 宪法/门禁符合性核对

- 分层：框架十二子层全部板级无关、零主工程头引用、零应用事件语义（REQ-47 修订后口径，AC-5/27/42/44/51/52 本轮复验）；板级三组件自持驱动与常量——符合 AGENTS 依赖方向红线。
- 命名与落位：PascalCase 类型/snake_case 变量/声明入本层 `include/` 全树成立（AC-55/56/21）。
- 可测性：核心机制（总线/状态机/存储门面）以结构断言 + 构建符号判定；mcp 子层 host 双态由 `specs/specs/mcp/` 承载——不视为本组件违反。
- 端口与注释纪律：运行观测命令一律限 5590–5599 段并标注禁 5555/5557；零残留断言的字面污染防线收录于 quickstart（工程约束 §）。
- 冻结后复检：20261020_framework 迁移对齐轮未引入新违反；漂移改判逐条见 `embedded2-api.md` §偏差与对齐记录（①~⑪）。
- 本需求门禁复检（20261105_add-touch-events）：判定头零 ESP 依赖且可 host 编译，合 `AGENTS.md`「能 host 就不 QEMU」；事件全部经板内归一出口、归既有 base，合 `docs/device.md` §2 与 `docs/event.md` §3；载荷可平凡拷贝，合 `docs/event.md` §9；虚拟板注入命令限 5590–5599 段，合端口纪律。**结论：无违反**（冻结前已核，冻结后须再复检一次）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| EventBus 封装（esp_event 之上） | 需要「base+id 两级 + 载荷模板护栏 + 通配订阅 + ISR 路径」的统一设备事实面 | 直接用裸 `esp_event` 调用点会散落全工程且无载荷可拷贝护栏；自研替换事件系统成本更高——薄封装 + 单例取用为最小体量方案（历轮 REQ-4→14→30 演进定案） |
| 状态机类化（虚迁移 + 设备事实投影默认实现） | 子类（应用主轴）需扩展迁移规则而框架须零应用语义 | 函数指针注册表（旧 dev_sm_*）表达不了继承扩展，被 REQ-27 取代；状态上下文字段镜像被「单一真源+PrimaryStateOf 派生」否决（AC-43） |
| 弱兜底工厂 + 板级强定义 CreateBoard | 进构建即选中、未选中板完全不参与构建与配置求值 | Kconfig 选板 + `#if` 包壳会污染主配置并留下未选中板编译痕迹（历史假绿缺陷根源）；现机制 + per-board sdkconfig 隔离为定案（AC-71） |
| 存储双后端门面 | NVS 键值与 littlefs 文件语义不同，统一门面但保留两 API | 单一 KV+大 blob 方案被否：资源容器（字体/语音包）需真实文件路径寻址；mmap_assets 为应用侧容器不是第三后端（AC-58⑤） |
| 手势判定纯逻辑（20261105_add-touch-events · DEC-10） | 三块板的屏幕尺寸/采样周期不同，判定口径必须单点定义且能在 host 断言；现仓无任何滑动方向判定 | **自研举证**：① LVGL 输入设备手势栈——成熟第三方，但绑定其显示/输入设备抽象，引入即把板级驱动依赖带进框架，违反 `AGENTS.md` 依赖方向与框架板级无关性（AC-23），且 host 侧无法隔离断言，被否；② 组件仓内既有图形库触摸实现——本工程未引用、语义不对口（非屏幕坐标/方向判定），引入需新增组件依赖，被否；③ 板级各写一套——不是第三方、且必然阈值漂移与不可 host 测，被否。自研范围是**零依赖纯函数**（输入接触序列+阈值，输出手势类型/方向），不重写事件系统、不引入中间件；许可/版本兼容/可获取性/多环境适配均无额外负担（AC-82/83） |

## 5. 统一任务创建与栈水位监控（F-9 · 20261101_task-launcher）

### 5.1 方案总览与关键取舍

- **新增框架 task 子层** `framework/task/`（声明 `task/include/`、实现 `task/`，INCLUDE_DIRS 追加 `task/include`，构建登记同步）：`TaskSpec` 任务描述符 + `Launch` 统一创建门面 + 运行时注册表 + 常驻监控任务，四件同层就近聚合（AC-21 口径）。
- **栈总账分层自持（关键取舍 · 依赖方向红线）**：框架不得持有主工程任务清单，故总账不集中于一处常量表，而是**每模块自持 `TaskSpec` 常量描述符**（标识名/栈字节/优先级/绑核/放置域/关键性六要素），创建一律经门面；**构建期聚合脚本**（扩展现有 `test/boot/check_task_caps.sh`）扫描各描述符表输出全工程栈总账与预算合计（AC-75 单点真源=脚本聚合产物，而非某个集中头文件）。候选「框架集中 constexpr 总账」被否：main 任务名入框架即依赖逆流（AGENTS 红线①）。
- **创建收口判据**：直接调用系统任务创建接口仅允许门面实现与第三方 78__esp-ml307；**宿主型系统任务**（esp_event loop `fw_evt`、esp_timer、IDLE 等）不经门面创建，其栈**配置值**收进描述符/总账（`fw_evt` 的 loop 参数栈尺寸改取描述符原值 16384，行为不变）。
- **放置与回退**：放置域枚举 `{kInternalFirst, kPsramFirst, kPsramOnly}`**（三值，2026-11-01 实现期按真代码核对修正：初稿误将 fw_ws_conn 归为仅 PSRAM）**。`kInternalFirst`：先片内 8bit 可执行域创建、失败自动重试 PSRAM（全局默认策略）；`kPsramFirst`：先 PSRAM、失败回退片内（**仅 fw_ws_conn** 现有语义原值平移——ws_service.cc:93-97 注释明示为缓解启动期片内紧张而 PSRAM 优先）；`kPsramOnly`：仅 PSRAM 不回退（dhuman、moe_wake，片内余量常 <8KB 的既有事实）。**静态栈任务**（ota 内部静态栈、sleep_audio PSRAM 静态栈）不走 Launch 放置域、经门面仅登记进总账（原创建方式保留）。两域均失败：ERROR 日志（含任务名与两域余量）+ 失败上报；**关键性标记（启动关键/可选）由调用方消费**——门面只统一上报，不内置任务清单（CHK-2 定稿）。放置决策抽**纯函数**（入参：描述符 + 两域余量；出参：放置结果/失败原因）供 host ctest（AC-76 自动化面）。
- **监控**：`Launch` 成功即注册句柄入运行时注册表；监控任务自持自登记（低优先级、栈 3072、不绑核）周期采样已登记任务高水位标记与片内/PSRAM 双堆 free 与 largest-block，低于阈值输出告警日志并节流（同任务告警间隔 ≥1 采样周期）。参数走工程级 Kconfig：`CONFIG_XZ_TASK_MON_ENABLE`（默认 y）/ `CONFIG_XZ_TASK_MON_PERIOD_MS`（默认 30000）/ `CONFIG_XZ_TASK_MON_INTERNAL_MIN_BYTES`（默认 16384）/ `CONFIG_XZ_TASK_MON_SPIRAM_MIN_BYTES`（默认 65536）；板级 sdkconfig_${BOARD} 覆写（CHK-3 定稿）；QEMU 无 PSRAM 域时该阈值自动失效（域不存在不误报）。
- **第三方登记**：78__esp-ml307 六任务（modem_receive/modem_event/tcp_receive/udp_receive/ssl_receive/MQTT 内部任务）以外部登记条目进总账（框架 task 层 `kExternalTasks` 静态记录），零源码改动、不运行期采样（CHK-4 定稿，AC-78）。
- **迁移原值平移**：26 处创建点迁移为门面调用，任务名/栈值/优先级/绑核/放置域逐项原值平移（CHK-5 定稿）；基线对照表由聚合脚本产出（迁移前后各跑一次 diff 为空 = AC-79 判据）。已知「PSRAM 放置」任务（sleep_audio/dhuman/fw_ws_conn/moe_wake）迁移后保持 PSRAM 域。
- **注册表生命周期（20261105_task-registry-lifecycle 新增 · AC-80）**：运行时注册表 `g_registry` 原只增不减；任务自删后条目的 `TaskHandle_t` 指向已释放 TCB，`TaskMon` 每周期遍历采样即 `LoadProhibited`（真机反复 off→on 后必现，`clock_face` 每轮重建持续累积悬垂条目）。取舍：候选「监控侧按任务名重新查活句柄（`xTaskGetHandle`）」被否——需新开 `INCLUDE_xTaskGetHandle` 配置、同名重建仍重复采样且注册表仍无限增长；定为**新增 `UnregisterTask(TaskHandle_t)`，各退出点在 `vTaskDelete` 前、句柄仍有效时注销**，注销与遍历共用同一递归互斥锁，重复注销幂等。静态回归锁：`check_task_caps.sh` 规则 6 扫描全树自删点。
- **测试路线**：三层——结构断言（创建点收口扫描、白名单=门面+第三方）、host ctest（放置决策纯函数，含片内充足/片内不足回退/双域耗尽三条 AC-76 路径）、QEMU 运行观测（监控周期日志、任务覆盖完整性、告警阈值触发）。回退路径的**运行级注入**（真实耗尽片内）本期不做、转执行策略表（integration-test IP-7）。

### 5.2 迁移点原值平移基线（AC-79 判据真源）

| 组件 | 任务（现名） | 栈 B | 优先级 | 绑核 | 放置域 | 现创建点 |
| --- | --- | --- | --- | --- | --- | --- |
| xiaozhi-service | audio_input | 40960 | 8 | 0 | 内部 | main/xiaozhi/xiaozhi_app.cc:208 |
| xiaozhi-service | audio_output | 24576 | 4 | 0 | 内部 | main/xiaozhi/xiaozhi_app.cc:213 |
| ota | ota | 16384 | 5 | - | 内部（静态栈+TCB，原样保留创建方式） | main/ota/ota_service.cc:280/286 |
| clock-theme | clock_face | 4096 | 2 | 1 | 内部 | main/clock/clock_app.cc:111 |
| clock-theme | clock_upd | 4096 | 2 | 1 | 内部 | main/clock/clock_updater.cc:102 |
| clock-theme | clock_daily | 4096 | 2 | 1 | 内部 | main/clock/clock_updater.cc:116 |
| sleep | sleep_fx | 8192 | 2 | 0 | 内部 | main/sleep/sleep_dial.cc:75 |
| sleep | sleep_theme_dl | 20480 | 5 | - | 内部 | main/sleep/sleep_theme_download.cc:97 |
| sleep | （睡眠解码/播放） | 65536 | 4 | 0 | 内部（静态栈，MALLOC_CAP_INTERNAL） | main/sleep/sleep_audio.cc:55-56 |
| digital-human | dhuman | 32768 | 3 | - | PSRAM | main/digital_human/digital_human.cc:395/629 |
| digital-human | xiaozhi_upd | 16384 | 5 | - | 内部 | main/digital_human/theme_updater.cc:81 |
| framework(ws) | fw_ws_conn | 16384 | 5 | - | PSRAM 优先→内部回退（语义保留） | ws_service.cc:98-103 |
| framework(event) | fw_evt（esp_event loop 栈配置） | 16384 | 5 | - | 内部 | esp_event_bus.cc:19 |
| framework(mcp) | mcp_worker | 8192 | 5 | - | 内部 | mcp_server.cc:299 |
| qemu | qemu_disp | 16384 | 4 | 1 | 内部 | qemu_display.cc:241/292 |
| qemu | qemu_repl | 16384 | 5 | 0 | 内部 | qemu_console_repl.cc:556 |
| board-waveshare-amoled-175c | ws_touch | 4096 | 4 | - | 内部 | waveshare_touch.cc:73 |
| board-waveshare-amoled-175c | ws175c_wake | 4096 | - | - | 内部 | waveshare_wake.cc:68 |
| board-moe | moe_wake | 8192 | 5 | - | PSRAM | moe_wake.cc:78-80 |
| board-moe | moe_touch | 3072 | 4 | - | 内部 | moe_touch.cc:99 |
| （外部登记，不迁移）78__esp-ml307 | modem_receive / modem_event / tcp_receive / udp_receive / ssl_receive / MQTT 内部 | 2048 / 6144 / 8192 / 3072 / 4096 / 4096 | - | - | 内部 | at_uart.cc / esp_tcp.cc / esp_udp.cc / esp_ssl.cc / esp_mqtt.cc |
| （新增）framework(task) | 任务监控 | 3072 | 1 | - | 内部 | 门面 Launch 内部创建 |

> 上表为本设计冻结版迁移基线；实现轮以聚合脚本输出与上表 diff 为空判平移成立（main 侧 sleep_audio 任务名为实现期既有名，上表按现码登记）。

## 6. 屏幕触摸输入事件面（F-10 · 20261105_add-touch-events）

### 6.1 方案总览与关键取舍

- **事件面**：七类新增语义全部追加到既有板级输入语义枚举，编号自 12 起顺延（11 保留给 AC-73 睡眠切换意图，不改判）；**零新增 base**、声明/定义成对数量不变（AC-27/70/85 零回归）。理由：另立独立触摸域会把「硬件事实」与「板内归一的语义事件」变成双事件面，既推翻 `docs/device.md` §2 归一口径，又要改发牌面唯一性判据；扩既有域是满足诉求的最小契约改动。 [← 20261105_add-touch-events]
- **判定落点**：手势判定抽成框架设备层同目录的**零 ESP 依赖纯函数头**（与弱网判定纯逻辑同款），吃「接触序列 + 阈值」吐「手势类型 / 方向 / 无手势」；三块板共用一份，板级只负责采样与归一投递。理由：阈值口径单点真源、可 host 编译断言，避免三份重复实现；判定逻辑不含板型分支与状态词，不违框架板级无关性（AC-83）。 [← 20261105_add-touch-events]
- **归一链不变**：板级采样 → 调判定纯函数 → 在**板内**经保护输入出口投递语义事件（带载荷）→ 总线广播 → 上层订阅；上层「该手势在当前状态下意味着什么」仍由主工程状态机判定，本期零业务动作接入（AC-84、CHK-11）。 [← 20261105_add-touch-events]
- **载荷**：可平凡拷贝 POD（手势类型 / 方向 / 起止位置 / 时长 / 坐标可得标记），无坐标以明确哨兵表达、不填伪造零值；字段与取值表见 `data-model.md` §11，投递重载用法见 `xiaozhi-esp32-embedded2-api.md` §9。 [← 20261105_add-touch-events]
- **既有链路仲裁**：单点判定取代「按压沿直接计点击」的重复计数路径；判定为滑动的序列不进点击计数、三击窗口取值零改判，既有唤起语义行为不变（AC-88、CHK-8）。 [← 20261105_add-touch-events]
- **遗留资产**：主工程数字人目录下未接线的时间手势控制器本期不动、不复用、不删除（DEC-7）；其分区掩码语义不是屏幕坐标与方向，复用会造成依赖逆流。 [← 20261105_add-touch-events]
- **平台配置**：本需求不涉及实体 / 字段 / 视图 / 字典 / 菜单等低代码平台配置要素，vp-config 设计前置查询与 implement 落库发布**均不适用**（纯固件事件面）。 [← 20261105_add-touch-events]

### 6.2 三板能力矩阵与零伪造事实

> 判定口径：是否具备**连续坐标**决定能否判方向；不具备者只报接触事实，不猜测方向（AC-87）。 [← 20261105_add-touch-events]

| 板 | 触摸供给侧 | 本期交付 | 不做项与升级条件 |
| --- | --- | --- | --- |
| 有坐标真机板（1.75C） | 电容触摸控制器，20ms 轮询可读连续坐标 | 7 类全量；采样轨迹喂判定纯函数后归一投递 | 无 |
| 无坐标真机板（moe） | 三电容通道，只有按下/释放沿、无连续坐标 | 接触开始 / 接触结束 / 单击 3 类，载荷带坐标未知哨兵 | 四向滑动本期不做（AC-87 已就地标注）；升级条件＝换装带坐标控制器，或提供可推导方向的通道序列并经真机验证后单独立项 |
| 虚拟板（QEMU） | 无触摸屏，复用既有控制台命令通道 | 命令注入产出 7 类，载荷带模拟来源标记 | 不得冒充真实触摸；真机运行级观测本期不做，升级条件＝具备真机环境 |

### 6.3 测试路线

- 单元层：判定纯函数走 host 纯逻辑用例（正常四向 + 位移不足 / 斜向主轴不显著 / 超时 / 无坐标）；AC-80~AC-88 每条有带 AC 号的用例；通过证据＝统一 runner **本次**退出码 0 + **本次**报告产物，二者缺一即视为未执行。 [← 20261105_add-touch-events]
- 集成层：IP-8（采样 → 判定 → 归一 → 总线 → 订阅）、IP-9（注入通道 → 同一归一链 → 模拟标记透传），断言与装配同构声明见 `integration-test.md`。 [← 20261105_add-touch-events]
- 结论级：真机手势目视 / 手感不在本期，转 `integration-test.md` 执行策略表并给升级条件；**不以日志出现、源码关键词命中或人工目视当通过判据**（`AGENTS.md` 断言原则、AC-89）。 [← 20261105_add-touch-events]

### 6.4 板级义务登记（不复制板级契约）

- 有坐标真机板：采样轨迹化、接判定纯函数、与既有三击链路做互斥、初始化失败降级不阻断。
- 无坐标真机板：接触沿转接触/点击三类、明确坐标未知哨兵、不产方向事件。
- 虚拟板：命令注入带模拟标记、走与真机同一归一链、命令面登记。
- 三块板规格按 DEC-12 各追加一条「落点登记」增量（只登记义务、零新增 AC、零代码）；本设计份不重写其设备适配器契约，主权仍归各板组件规格（承 DEC-5 归属表）。 [← 20261105_add-touch-events]

## 7. 统一设备凭证与 HTTP 自动鉴权（F-11 · 20261109_device-http-auth）

### 7.1 方案总览与关键取舍

- **两通道两凭证**：移动端→HTTP 维持用户 JWT；设备端→HTTP 与 →WS 统一取 OTA 下发的**设备 HMAC 令牌**（`websocket.token`，服务端 `AuthManager` HMAC-SHA256 签发/校验）。方案对比 A（设备 token 统一）/ B（设备带 user_token）/ C（Device-Id 自报）/ D（HMAC 请求签名）：**采纳 A**——设备凭证已存在且 WS 通道已验证，复用成本最低、设备身份与用户身份分离；B 混淆两类身份且越权面大；C 是身份声明非认证；D 防的是「攻击者已获胜」的场景（物理读 flash / 攻破 OTA 通道），在明文 HTTP 下边际收益低且需从零建密钥基础设施，TLS 列后续独立需求。裁定留痕见 `./checklists.md` 本需求分节（用户授权直进实现，按推荐答案裁定）。 [← 20261109_device-http-auth]
- **框架新增 `auth/` 子层三件**（DEC-1，落点见 §2 Project Structure 增量）：`DeviceToken`（凭证单点：setToken/getToken/Clear，持久化 NVS 经统一存储门面，启动直载）、`AuthHttp`（`Http` 装饰器：Open 前自动注入 `Authorization: Bearer <token>` + `Device-Id`/`Client-Id`；显式 `Authorization` 头让位、按请求可关闭、空令牌不伪造头）、`AuthNetworkInterface`（`NetworkInterface` 包装：`CreateHttp()` 返回 `AuthHttp` 装饰实例）。**第三方组件 `78__esp-ml307` 零改动**；应用装配处在板级 `GetNetworkInterface()` 返回后包一层，全消费方（clock/dh/sleep/ota）自动覆盖。被否候选：改第三方 http.h（破坏 vendored 组件纯净度）、逐消费点手工注入（不可持续、漏接即 401 重演）。 [← 20261109_device-http-auth]
- **WS 同源**：ws 子层鉴权令牌改为读 `DeviceToken`（单点为空回落既有配置传入值）——OTA 先于 WS 建连，时序天然成立；重启且 OTA 失败场景由 NVS 直载兜底。零第二份 token 状态（AC-93 扫描可判）。 [← 20261109_device-http-auth]
- **空值语义**（CHK-3）：OTA 令牌为空/缺失/解析失败 ⇒ 不调用覆盖写（保留 NVS 既有值）；无任何凭证 ⇒ 请求不带 `Authorization` 头（不伪造空 Bearer），服务端 401 走各业务既有失败语义。 [← 20261109_device-http-auth]

### 7.2 服务端设备凭证分支（跨组件，主权归 moecat-auth / clock-theme 契约）

- 中间件（`moecat-auth` 契约 §2.3 增量）：Bearer 凭证解析失败（非用户 JWT）时回落设备 token 校验——复用 `AuthManager.verify_token` + `Device-Id` 头一致性；成功注入设备身份进 handler，失败维持既有统一 401 体。用户 JWT 优先、豁免清单与 `allow_device_id_only` 既有行为零改判。 [← 20261109_device-http-auth]
- 设备路由 handler（clock-theme 契约 §1.4 增量）：`GET /xiaozhi/clock/today` 在设备身份下按「设备 → 绑定用户」解析归属用户，业务口径（节假日 > 星期 > 默认、AC-17 失败语义）零改判。 [← 20261109_device-http-auth]

### 7.3 测试路线

- 单元层：`AuthHttp` 装饰逻辑走 host 纯逻辑用例（stub Http 捕获头 + 注入令牌 getter：自动注入/显式让位/关闭开关/空令牌四态）；`DeviceToken` 持久化语义（存储后端注入桩：写入/直载/空不覆盖）。AC-91~93 每条带 AC 号用例。 [← 20261109_device-http-auth]
- 服务端：aiohttp 进程内 pytest（设备 token 分支放行/拒绝/用户 JWT 回归/today 设备身份解析）。AC-95。 [← 20261109_device-http-auth]
- 集成层：IP-10（QEMU + 本地 stub 服务 5590 段：OTA 发 token → 设备日更带凭证 → stub 断言头与业务响应）。AC-96；环境不满足如实登记缺口不 SKIP 冒认。 [← 20261109_device-http-auth]

## 8. 变更记录

- 20261020_framework 自旧 `design.md`（§一~§十 + 各 REQ 增量节）拆分迁入：技术上下文/结构/门禁/自研举证归本文件；接口契约归 `embedded2-api.md`；枚举/发牌/键值/分区归 `data-model.md`；验证命令归 `quickstart.md`；并按当前实现对齐（漂移①~⑪、补录 AC-68~72 的锚点符号真源落 plan）。
- 20261101_task-launcher 新增 §5 统一任务创建与栈水位监控设计（F-9/AC-74~79）：task 子层四件、栈总账分层自持+脚本聚合、放置回退纯函数化、Kconfig 监控参数、第三方外部登记、26 处迁移原值平移基线表；「框架集中总账」被否（依赖逆流）；接口契约落 embedded2-api §8、数据面落 data-model §10、集成点 IP-6/IP-7、验证命令归 quickstart。
- 20261105_add-touch-events 新增 §6「屏幕触摸输入事件面」（F-10/AC-80~90，变更记录 `D-CHA-02`）：方案 A 定案——扩既有板级输入语义枚举（零新增 base、编号自 12 起）+ 框架共享零 ESP 依赖判定纯逻辑 + 三板按连续坐标能力分级 + 虚拟板命令注入；同步 §1 上下文、§2 落位与归属、§3 门禁复检、§4 自研举证（DEC-10 三候选）、头部基线符合性结论；取值真源落 `data-model.md` §11、接口契约落 `-api.md` §9、集成点落 `integration-test.md` IP-8/IP-9、命令落 `quickstart.md` §12。本轮仅文档，停在 SPEC 设计出口人工卡点，契约未冻结。

- D10 灯具颜色下发（20261106_split-device-settings 批 B3，跨组件归属 ambient-light）：`LampDevice` 新增带默认实现的 `SetRgb(r,g,b)`（基类默认 false＝不支持，板级覆写真实驱动；框架零业务语义、零板级代码，不另起新设备抽象）——落点 `components/framework/device/lamp.h`，决策与验收见 ambient-light 组件设计份 DEC-4 / IP-2。

## 9. 变更记录（续）

- 20261105_task-registry-lifecycle（真机崩溃 Bug 修复回流）§5.1 追加「注册表生命周期」取舍（AC-80）：`UnregisterTask` 生命周期契约、与遍历共用递归互斥锁、规则 6 静态锁；否决「监控侧按名重查活句柄」候选（新增配置依赖 + 条目仍无限增长）。验证命令同步入 quickstart §9。

- 20261106_split-device-settings 批 B3（跨组件登记）：§6 追加 D10 灯具颜色下发设计（`LampDevice::SetRgb` 带默认实现）；实现归属 ambient-light 需求批 B3，验收证据（IT-2 / idf.py build）见 ambient-light 组件。

- 20261109_device-http-auth 新增 §7「统一设备凭证与 HTTP 自动鉴权」（F-11/AC-91~97，变更记录 `D-CHA-02`）：方案 A 定案（设备端 HTTP/WS 统一 OTA HMAC 设备 token；B/C/D 否决理由在档）；auth 子层三件（DeviceToken/AuthHttp/AuthNetworkInterface，第三方零改动）；空值语义、服务端分支、测试路线在档。原两个重复「§7 变更记录」头顺延为 §8/§9（无外部引用，grep 核实）。CHK/DEC 按用户授权以推荐答案裁定（留痕 `./checklists.md`）；契约冻结（batchId `20261109_device-http-auth-B1`）。
