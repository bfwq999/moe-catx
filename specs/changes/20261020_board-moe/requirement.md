# MOE-CAT XD（board_moe）板需求台账（合并总工单 20261020_board-moe）

> 本工单聚合 board-moe 组件（`specs/specs/board-moe/`）2026-10-13 初版批 + 2026-10-14 复核轮 + 2026-10-20 迁移对齐轮，按时间顺序分节保留原文（照搬旧 `specs/board-moe/` 四文件的需求/验收原文，不丢失追溯）；完成报告见 `20261020_board-moe_report.md`。组件现状（能力域 F-n / AC / 设计 / 任务）以 `specs/specs/board-moe/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/board-moe/requirements.md`/`design.md`/`spec.md`/`tasks.md` + `.loop-state.json` + docx 附件）迁入时建立。REQ-x 编号为**映射溯源键**（组件 `spec/spec.md` 保留 REQ→F 映射表）；AC-1~10 原号保留（文本按现码对齐，注记「20261020_board-moe 迁移对齐补录」），AC-11~14 为本轮向后追加新号。原文中指向 `specs/board-moe/`、`MOE_CAT_XD_HARDWARE_TEST_V1/` 的路径为历史事实；现判据以组件 `plan/quickstart.md` 与 `plan/data-model.md` §1 硬件契约表为准。硬件规格书 docx 已字节复制至 `specs/specs/board-moe/artifacts/`（校验值见本轮 U-4）。

## 20261013_board-moe MOE-CAT XD 板初版批（选板 + 板级配置 + 显示 + 音频，REQ-1~10）

- 需求 ID：`20261013_board-moe`
- 创建时间：2026-10-13
- 状态：done（构建级 —— 首轮 VERIFY AC-1~10 全 PASS；实机运行级从未执行，归后续批次）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：constitution 初始化（同源判定：全新板型，无既有 spec 覆盖 MOE-CAT XD / DESKBOT V1.1）
- 组件现状入口：`specs/specs/board-moe/spec/spec.md`（REQ-1~10 映射至 F-1~F-5；REQ-10 归 F-1）

### 背景 / 目标（原文留档）

MOE-CAT XD 是「AI 数字桌宠」整机：ESP32-S3-WROOM-1U-N16R8（16MB Flash + 8MB Octal PSRAM）、2.1 英寸圆形 TFT（360×360，GC9B72，4-Wire SPI）、ES7210(ADC) + ES8311(Codec/DAC) + NS4150B(Class-D 功放)、QMI8658A 六轴 IMU、3 路原生电容触摸、WS2812 RGB、TP4057 充电 + BAT_ADC 电量采样。

当前 `xiaozhi-esp32-embedded2` 只有 `board_qemu` 与 `board_waveshare_amoled_175c` 两块板，**没有 MOE-CAT XD 板**，该整机无法在本工程构建。

**当前批（本轮）**：新增 `components/board_moe/` 板级组件，把「选板链路 + 板级配置 + 显示 + 音频」落地，使其可选中并编译通过。

### 输入依据（硬件事实来源，原文留档）

1. `specs/board-moe/MOE-CAT_XD_产品规格书_V1.3_主板原理图更新版.docx`：器件选型 / 屏幕规格 / 电源与接口（**未给出 GPIO 编号**）。〔现副本：`specs/specs/board-moe/artifacts/` 同名文件〕
2. `MOE_CAT_XD_HARDWARE_TEST_V1/board_pins.json`（用户提供，DeskBot V1.1 原理图 U3 网表核对结果，**已实机跑通**）：GPIO 映射的唯一权威来源。`source_sha256 = a512bb5e…6b7addb0`。
3. `MOE_CAT_XD_HARDWARE_TEST_V1/components/`：GC9B72 上电初始化表（61 条命令）、ES8311/ES7210 播放与采集通路、RGB(RMT)、IMU(QMI8658)、触摸(原生电容) 的已验证实现。

### 范围（原文留档）

- 在范围内（本 spec 台账范围）：
  - `components/board_moe/` 的**全部改造**：设备适配器（显示 / 音频 / 网络 / IMU / 触摸 / RGB / 电源）、板级聚合、板级输入归一、板级配置（`sdkconfig.defaults` / `config.h` / `partitions.csv` / `idf_component.yml` / `CMakeLists.txt`）与板级行为。
  - 当前批：选板链路 + 板级配置 + **显示（GC9B72）** + **音频（ES8311 + ES7210）**。
- 不在范围内（非目标）：
  - 框架机制与其它板型 —— 归 `specs/framework` / `specs/board-waveshare-amoled-175c`；本板**不得**修改 framework 与 main（依赖方向 `main → board_x → framework`）。
  - 跨板通用业务服务（配网 / OTA / 云端会话 / 数字人）—— 归各自 spec。
  - 本批次未完成的设备（网络 WiFi / IMU / 触摸 / RGB / 电量检测）—— 本 spec 后续批次追加 REQ，不在本轮验收。

> 现口径交叉说明（20261020 迁移轮记）：framework 正迁移为 `specs/specs/framework/`（进行中，旧目录尚存）；「不得修改 main」在 REQ-10 授权面内已按现码实况收窄为「仅 REPL 条件化四点联动」；板级输入归一现按 framework REQ-31「板级自持输入源与 EmitInput 语义事件归一」口径引用，本板当前无输入源接入。

### 原始需求（原文留档）

- **REQ-1（选板纳入）**：工程须支持以 `BOARD=moe`（或 `XIAOZHI_BOARD=moe`）选中 `components/board_moe/` 参与构建并生效其板级默认值；未选中时不编译、其配置不合并（沿用 REQ-19 选板机制，不新增机制）。
- **REQ-2（板级身份）**：板须自述板型名 `moe-cat-xd`，并导出唯一的 `framework::CreateBoard()` 强定义（板级工厂，链接期单例）。
- **REQ-3（引脚常量写死）**：板级 `config.h` 须以 `BOARD_*` 宏固化 MOE-CAT XD 的不可变硬件常量（引脚 / 分辨率 / 采样率 / I2C 地址），**不经 Kconfig 参数化**（与既有两板同款：参数化无收益且可被 menuconfig 改出非法值）；取值与 `board_pins.json` 一致。
- **REQ-4（构建配置随板）**：本板须自带 `partitions.csv`（16MB Flash 布局，含 littlefs 数据分区 `assets`，与 `board_qemu`/1.75C 同名以共享框架挂载标签 `/assets`）与 `sdkconfig.defaults`（Flash 容量 / 分区表路径 / Octal PSRAM 80MHz），由工程根按「存在才合并」追加。
- **REQ-5（显示：GC9B72 圆屏）**：显示设备须驱动 2.1 英寸 360×360 圆形 TFT（GC9B72，4-Wire SPI，RGB565）：SCLK16 / MOSI15 / MISO3 / CS17 / DC18 / RESET7 / TE8 / 背光 GPIO2，SPI 20MHz；上电初始化表按原始工程 61 条命令**保序下发**（含 `0x3A=0x05` 收尾），不得套用其它控制器的默认表。
- **REQ-6（显示：帧缓冲与送显）**：帧缓冲须置于 PSRAM（360×360×2B ≈ 253KB）且按 32 字节（cache line）对齐，逐行送显（避免单笔超大传输要求驱动分配内部 SRAM 私有 TX 缓冲），并提供 `Clear / BlitStrip / FlushFrame / SetBacklight`（数字人 / 时钟渲染通道所需）。
- **REQ-7（音频：ES8311 播放 + ES7210 采集）**：音频设备须经 I2C(SDA40/SCL39) + I2S(MCLK38 / BCLK47 / LRCK21 / DOUT42 / DIN14) 驱动 ES8311(0x18) 与 ES7210(0x40)，采样率 16kHz / 16bit；`AMP_ENABLE`(GPIO1) 高电平开功放、`AUDIO_SELECT`(GPIO44) 低电平选通 ESP 音频路由，退出播放 / 静音时拉低 PA。
- **REQ-8（分层与依赖方向不变）**：本板只依赖 `framework` 与 IDF / 托管组件，**不依赖 `main`、不修改 framework 与既有板**；音频 / 显示驱动细节封装在板级组件内。
- **REQ-9（既有板回归）**：新增本板不得破坏既有两板构建 —— 默认 `BOARD` 仍为 `qemu`，`board_waveshare_amoled_175c` 的选中构建仍可用。
- **REQ-10（非 qemu 板可构建 —— main 的 REPL 硬依赖须按选中板条件化）**：`main` 当前无条件链接 `board_qemu`（REPL 扩展：`XiaozhiRepl` / `DigitalHumanRepl` 经 `board_qemu::RegisterReplExtension` 注册，`application.cc` / `xiaozhi_app.cc` 直接引 `qemu_console_repl.h`）。选中非 qemu 板时会因 `framework::CreateBoard()` **多重定义**（board_moe 与 board_qemu 同时进链接）而失败。故 `main` 须按选中板条件化 REPL 相关源、依赖与注册点：选中 `qemu` 时行为完全不变，选中其它板时不编译 REPL 源、不链接 `board_qemu`。

> 后续修订（以组件 spec 现状为准，20261020_board-moe 迁移对齐轮记）：REQ-6「逐行送显」按现码对齐为 **16 行分块 + 内部 SRAM 中转 + `esp_cache_msync` 回写**（D-1，判据意图不变）；REQ-6 显示原语清单按现码 `DisplayDevice` 覆写全集补全（D-3）；REQ-5 初始化表「61 条保序」精确化为**表前驱动前置命令 + 61 条表本体 + 表外收尾命令**（D-4）；REQ-10 守卫机制按现码复述为 **`XIAOZHI_BOARD_QEMU_REPL` 宏 + cmake 两段自探测**（D-5）。REQ-3/REQ-4 派生出常驻配置隔离契约（新增 AC-14，D-6 升格）。

### changelog（原文留档，旧 `requirements.md`）

- 2026-10-13：初版（`specs-constitution` 初始化）。同源判定：两 specs 根下无覆盖 MOE-CAT XD / DESKBOT V1.1 板型的 spec（`board-waveshare-amoled-175c` 为另一块真机板的台账、`framework` 只承载机制），属全新板型 → 在用户已建的 `specs/board-moe/` 下补齐三分文件。当前批 = 选板 + 配置 + 显示 + 音频。
- 2026-10-13（二）：实现期暴露前置障碍 —— `main` 无条件链接 `board_qemu`（REPL），选中 moe 板时链接期 `CreateBoard()` 多重定义。该障碍属「非 qemu 板可构建」这一选板机制缺口，与本板同域（板级台账），故回本 spec 追加 REQ-10 / AC-10，不另开新 spec。

### 验收标准原文留档（AC-1~10，旧 `spec.md` 逐条原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/board-moe/plan/quickstart.md`；本节保留旧文原始命令作追溯。旧 §6 测试计划为 5 行手段表（无 AC 编号），组件 `plan/unittest.md` TP-1~5 对应原表。

- **AC-1（选板构建）**：`XIAOZHI_BOARD=moe idf.py build` 退出码 0，构建日志出现 `BOARD = moe (components/board_moe)`。〔REQ-1 / 手段：板级编译〕
- **AC-2（既有板回归）**：默认 `BOARD=qemu` 的 `idf.py build` 退出码 0。〔REQ-9 / 手段：回归编译〕
- **AC-3（板级身份）**：`framework::Board::GetBoardType()` 返回 `"moe-cat-xd"`，且 `components/board_moe/` 末尾有 `FRAMEWORK_DECLARE_BOARD` 强定义。〔REQ-2 / 手段：代码审查〕
- **AC-4（引脚一致）**：`include/config.h` 的 `BOARD_PIN_*` 与 `board_pins.json` 逐项相等（显示 8 路 / I2C 2 路 / 音频 7 路）。〔REQ-3 / 手段：脚本比对〕
- **AC-5（分层约束）**：本批次改动仅落在 `components/board_moe/**` 与（必要时）工程根 `CMakeLists.txt` 的选板注释，**不修改 `components/framework/**`、`main/**`、既有两板**。〔REQ-8 / 手段：git diff 范围检查〕
- **AC-6（显示初始化表保序）**：`moe_display.cc` 内 GC9B72 上电表为 61 条、顺序与原始工程 `gc9b72_t210b10.c` 一致，收尾 `0x3A=0x05` + `0x29`，随后开背光 GPIO2。〔REQ-5 / 手段：逐条比对〕
- **AC-7（帧缓冲纪律）**：帧缓冲以 `heap_caps_aligned_alloc(32, …, MALLOC_CAP_SPIRAM|8BIT)` 分配，送显逐行进行（无单笔 253KB 传输）。〔REQ-6 / 手段：代码审查〕
- **AC-8（音频通路）**：`moe_codec.cc` 以 I2C(40/39) + I2S(38/47/21/42/14) 驱动 ES8311(0x18)/ES7210(0x40)，16kHz/16bit；`AMP_ENABLE`(1) 高开功放、`AUDIO_SELECT`(44) 常低。〔REQ-7 / 手段：代码审查 + 编译〕
- **AC-9（构建配置随板）**：本板 `partitions.csv` 含 `assets`（littlefs）分区，`sdkconfig.defaults` 置 16MB Flash / 自定义分区表 / Octal PSRAM。〔REQ-4 / 手段：文件审查 + 构建日志分区表解析成功〕
- **AC-10（非 qemu 板无 REPL 硬依赖）**：选中 `moe` 时链接期**不再**出现 `CreateBoard()` 多重定义、完整 ELF 生成成功；且选中 `qemu` 时 REPL 命令（say / human）仍注册（回归）。〔REQ-10 / 手段：两条 build〕

> 新增（20261020_board-moe 迁移对齐补录，判据见组件 spec/quickstart）：**AC-11** `ApplyVolume()` 音量落 ES8311 寄存器（MCP「调节声音」板级落点）；**AC-12** `GetFramebuffer()` 恒 nullptr 降级契约（原语通道）；**AC-13** 采集增益 30dB + IN 设备创建失败仅告警不阻断播放；**AC-14** 按板 `sdkconfig_<BOARD>` 隔离 + 主 `sdkconfig.defaults` 固化 4 项工程必需开关。

### 首轮 VERIFY 留档（2026-10-13，旧 `spec.md` changelog 原文）

- AC-1 **PASS** —— `XIAOZHI_BOARD=moe idf.py -B build_moe build` 退出码 0，日志 `BOARD = moe (components/board_moe)` + `Project build complete`。
- AC-2 **PASS** —— 默认 `BOARD=qemu` 的 `idf.py build` 退出码 0 + `Project build complete`。
- AC-3 / AC-4 / AC-6 / AC-7 / AC-8 / AC-9 **PASS**（代码 / 文件审查：板型名 `moe-cat-xd` + `FRAMEWORK_DECLARE_BOARD`、引脚逐项对齐 `board_pins.json`、61 条初始化表保序、PSRAM 32B 对齐帧缓冲 + 分块送显、ES8311/ES7210 通路与 PA/AUDIO_SEL 电平、`assets` 分区 + 16MB/Octal PSRAM 配置）。
- AC-5 **PASS（范围已按偏差 1 调整）** —— 本轮改动 = 新增 `components/board_moe/**` + `specs/board-moe/**`，修改 `main/CMakeLists.txt`、`main/application.cc`、`main/include/application.h`、`main/xiaozhi/{include/xiaozhi_app.h,xiaozhi_app.cc}`（REPL 条件化，REQ-10）与工程根 `CMakeLists.txt`（选板注释）；未改 `components/framework/**`、未改既有两板。
- AC-10 **PASS** —— 非 qemu 板不再出现 `CreateBoard()` 多重定义，qemu 板 REPL 命令注册代码路径保留。
- **未做**：实机点亮 / 音频试听（本轮无 MOE-CAT XD 实物，QEMU 无 GC9B72 / ES8311），归后续批次。

### 首轮实现偏差（旧 `design.md` §7 之 ①②⑧，要点留档）

- 偏差①：本批次须改 `main`（原 AC-5 假定只动板组件）——`main` 对 `board_qemu` REPL 硬依赖按 REQ-10 条件化（CMakeLists 自探测 + `XIAOZHI_BOARD_QEMU_REPL` 宏 + 四文件守卫；`dh_display_qemu.cc` 板级无关无条件保留）。〔迁移轮注：该后端现已被 digital-human V20.5 删除，见本轮 D-2〕
- 偏差②：选板结果在组件 CMakeLists 里拿不到，须自行探测 —— IDF 首遍在独立 cmake 进程解析组件（缓存变量不可见），`main/CMakeLists.txt` 改为「环境变量 `XIAOZHI_BOARD` → 解析工程根 `set(BOARD "…")` 字面量」两段探测。〔已升格为常驻工程契约，锚 data-model §5〕
- 偏差⑧：`es7210_codec_cfg_t` 实际字段与预想不同（无 `codec_mode/pa_pin/use_mclk`），按实头文件改写；`mic_selected` 先只选 `ES7210_SEL_MIC1`（整机麦克风实装数量未确认）。

## 20261014_board-moe-review 复核轮（静态核对 + 构建验证，未接硬件）

- 需求 ID：`20261014_board-moe-review`
- 创建时间：2026-10-14
- 状态：done（复核闭环；旧 `.loop-state.json` 置 `status: review`——旧口径「实现完成待复盘」，20261020 迁移轮统一校正为 `implementing`，理由见组件 `.loop-state.json` migration_note）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/board-moe/spec/spec.md`（F-3 配置随板 / F-4 显示 / F-5 音频；本轮四项修复对应 AC-9 / AC-12 / AC-14）

### 复核轮 changelog（原文留档，旧 `spec.md`）

- 2026-10-14（复核轮，仅静态核对 + 构建验证，未接硬件）：
  - 引脚**逐项**比对 `board_pins.json`：22 项全等（0 不一致）；SPI 频率 / 两颗 codec 地址 / IMU 地址 / 分辨率 / PA 与 AUDIO_SEL 电平全部一致。
  - GC9B72 上电初始化表**逐条**比对原始工程：61 条 = 61 条，完全一致。
  - 修 4 项参数/配置缺陷（见 `design.md` 偏差 3–6）：① 切板后板级 `sdkconfig.defaults` 被旧 sdkconfig 压住（实测切 moe 后分区表仍是 board_qemu 的）→ 非 qemu 板改用 `sdkconfig_<BOARD>`；② 独立 sdkconfig 缺工程级开关导致链接失败 → 4 项固化进主 `sdkconfig.defaults`；③ OTA 槽 0x3f0000 余量仅 0.36MiB → 对齐既有板改 0x420000；④ `GetFramebuffer()` 暴露 RGB565 缓冲会被数字人按 32bpp 越界写一倍 → 改为恒 nullptr。
  - 复核后重验：moe build **PASS**（`BOARD = moe` + `SDKCONFIG = sdkconfig_moe` + `assets @0x860000/0x7a0000` + `Project build complete`，app ≈3.58MiB < 槽 4.125MiB）；qemu 回归 **PASS**（配置未受影响）。
  - 仍受限（后续批次）：数字人真机渲染通道未打通（其 GC9B72 后端自持 SPI2，与板级显示重复初始化）；网络 / IMU / 触摸 / RGB / 电源未接入；实机点亮与音频试听未做。

### 偏差 ③~⑦ 处置（旧 `design.md` §7 要点留档）

- 偏差③：切板后板级 `sdkconfig.defaults` 静默失效（IDF「已有值优先于 defaults」合并规则）→ 工程根按板隔离配置文件：qemu 用工程根 `sdkconfig`，其余板各用 `sdkconfig_<BOARD>`。〔迁移轮升格为常驻契约 AC-14 / data-model §5，记 D-6〕
- 偏差④：工程级必需开关原只存于工程根 sdkconfig → 4 项固化进主 `sdkconfig.defaults`（`FREERTOS_USE_TRACE_FACILITY` / `USE_STATS_FORMATTING_FUNCTIONS` / `LV_COLOR_DEPTH_32` / `SPIRAM_IGNORE_NOTFOUND`）。〔现为主 defaults 第 60/61/66/70 行四处命中，AC-14 判据〕
- 偏差⑤：OTA 槽 0x3f0000 余量不足 → 对齐既有板 `ota_0/ota_1 = 0x420000`、`assets @0x860000 / 0x7A0000`。〔现 partitions.csv 实况〕
- 偏差⑥：帧缓冲直取通道会踩内存 → `GetFramebuffer()` 恒 nullptr。〔迁移轮核实：其前提（`dh_display_qemu` 按 32bpp 直写）已随 digital-human V20.5 删除该后端而失效，行为保留、理由改写为框架降级契约并升格 AC-12，记 D-2；现码 `digital_human.cc` 仍按 `GetFramebuffer()!=nullptr` 门控可用性，moe 板上数字人降级〕
- 偏差⑦：`LCD_MISO` 用 GPIO3（strapping 引脚），原始工程已实机跑通故沿用，实机异常启动行为再复核。〔已知受限项，登记于 data-model §1〕

### R1~R8 证据（原文留档，旧 `tasks.md` 复核批次）

- [x] R1 引脚逐项核对：`config.h` vs `board_pins.json`（权威）→ 22 项全等；SPI 20MHz / ES8311 0x18 / ES7210 0x40 / IMU 0x6B / 360×360 / PA 高 / AUDIO_SEL 低 一致
- [x] R2 GC9B72 上电初始化表逐条比对：本工程 61 条 vs 原始工程 `gc9b72_t210b10.c` 61 条 → 完全一致（含 `0x3A=0x05`、`0x11`/`0x29` 各延时 20ms）
- [x] R3 修「切板后板级 defaults 被旧 sdkconfig 压住」：非 qemu 板改用 `sdkconfig_<BOARD>`（工程根 CMakeLists）
- [x] R4 修「独立 sdkconfig 缺工程级开关」：4 项固化进主 `sdkconfig.defaults`（链接期 `uxTaskGetSystemState` 失败）
- [x] R5 修「OTA 槽余量不足」：`partitions.csv` 对齐既有板（ota 0x420000 / assets @0x860000 0x7A0000）
- [x] R6 修「帧缓冲直取越界」：`GetFramebuffer()` 恒返回 nullptr（RGB565 vs 32bpp）
- [x] R7 复核生效配置：`sdkconfig_moe` = moe 分区表 + 16MB + OCT 80M + CLK30/CS26（与既有真机板同）；qemu 侧配置未受影响
- [x] R8 重新验证：moe build PASS + qemu 回归 build PASS

## 20261020_board-moe 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_board-moe`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=`implementing`——后续批次与运行级验证未闭环）
- 涉及子工程：specs（规格资产），**不动固件代码**
- 组件现状入口：全组件 `specs/specs/board-moe/`

### 原始需求（用户指令要点）

按聚合根五件套规范将 `specs/board-moe/` 旧四文件规格（requirements/design/spec/tasks + `.loop-state.json` + docx 附件）迁移为 `specs/specs/board-moe/`（spec 三件 + plan 五件 + tasks + review + `.loop-state.json` + artifacts），并新建需求台账 `specs/changes/20261020_board-moe/`；范围 = **迁移 + 逐条对照当前代码修正漂移**：已落地未承载能力向后追加补录、写了未落地保留如实标注；docx 原样字节复制至 artifacts（源文件留原位）；本轮只允许新建两路径，严禁编辑共享索引与旧目录及批次进行中组件目录；严禁执行任何构建/烧录/测试命令，验证仅 grep/read。

### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套；REQ-1~10 重切映射至能力域 F-1~F-5（映射表在组件 `spec/spec.md`）；AC-1~10 原号保留、新号 AC-11~14 向后追加；TP 原旧 §6 无编号，重建 TP-1~15；历史轮任务（T1~T11 / R1~R8）原号原样归档 `[converged]`。
- 对齐修正（口径变更点，逐条见组件 `.loop-state.json` alignment_findings）：
  - **漂移 6 条（D-1~D-6，原号保留按现码修正文本）**：送显粒度「逐行→16 行分块」；偏差⑥前提失效改记降级契约并升格 AC-12；显示原语清单补全；初始化表「表前/表本体/表外收尾」精确化；REPL 守卫由 CONFIG 符号演进为宏+两段自探测（旧符号残留扫描须为空）；配置隔离由缺陷修复升格常驻契约 AC-14。
  - **补录 4 条（B-1~B-4，已落地未承载）**：AC-11 音量落硬件；AC-13 采集增益 30dB + IN 失败不阻断播放；AC-14 按板 sdkconfig + 主 defaults 四开关；B-4 工程根 assets 镜像链登记 data-model §4 不另立 AC（交叉组件 asset-build 批次进行中）。
  - **未落地 8 项如实登记**（旧文从未立 REQ，不造 F 号，记组件 spec 未闭环候选 + tasks V1~V6）：网络 Wi-Fi / IMU / 触摸 / RGB / 电源 / 按键输入归一（framework REQ-31 口径）/ 数字人真机渲染通道（跨组件）/ 实机运行级验证。
- 状态口径统一：旧 `.loop-state.json` status=review 与 `spec.md` 头 implementing 双口径 → 统一 `implementing`。
- 实物附件留档：docx 复制至 `specs/specs/board-moe/artifacts/`；旧目录删除、共享索引（`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`）更新与源 docx 删除均移交主会话收口（本轮纪律禁改）。

### U-x 假设（迁移时点核实依据）

- U-1：以 `xiaozhi-esp32-embedded2/components/board_moe/` 现码 8 文件为行为事实源（config.h 全部 `BOARD_*` 宏、`kGc9b72Init[]` 61 条、`heap_caps_aligned_alloc(32,…,SPIRAM|8BIT)`、`kBlockRows=16`、`esp_cache_msync`、`GetFramebuffer` return nullptr、EnablePa/ApplyVolume/`set_in_gain(30)`、`FRAMEWORK_DECLARE_BOARD(framework::MoeBoard)`、partitions/sdkconfig.defaults/CMakeLists/idf_component.yml 逐项 grep/read 核实）；工程根 `CMakeLists.txt`、`main/CMakeLists.txt`、`main/digital_human/digital_human.cc`、`sdkconfig_moe`、主 `sdkconfig.defaults` 为联动面事实源。本轮未改任何固件代码。
- U-2：外部硬件权威文件 `MOE_CAT_XD_HARDWARE_TEST_V1/board_pins.json` 与 `gc9b72_t210b10.c` **不在本仓**——历史轮「对 board_pins.json 22 项全等 / 对原始工程 61=61」为历史证据；现 AC-4/AC-6 判据改锚 `plan/data-model.md` §1 硬件契约表与 `moe_display.cc` 表本体（quickstart §3/§4）。
- U-3：禁构建窗口（并行批次 agent 互毁构建目录）——本轮**未执行任何** `idf.py` 构建/烧录/测试命令；构建级 AC（AC-1/2/9/10 等）按「历史 PASS + 迁移轮 SKIPPED(build-window)」双轨记，结构面以 grep/read 复跑；实机运行级从未执行，不判 FAIL、不伪造 PASS。
- U-4：docx 已复制至 artifacts：`specs/specs/board-moe/artifacts/MOE-CAT_XD_产品规格书_V1.3_主板原理图更新版.docx` 与源文件 `specs/board-moe/` 同名件 **601984 字节双端一致、md5 `5c15543df228b4df0f037ae7b1a70cb8` 全等**；源文件留原位，**待主会话删除**（本轮禁改旧目录）。
- U-5：framework 迁移进行中——交叉引用一律写全路径 `specs/specs/framework/`（旧目录 `specs/framework/` 尚存），其「每板独立组件、板级自持输入源与 EmitInput 语义事件归一（REQ-31）」口径与本板现码（无输入源接入）核对无冲突；编号双所指观察项（REQ-23 在 docs/board-dev.md 与 framework requirements 各有所指）记组件 tasks V7，不改注释。`specs/board-waveshare-amoled-175c` 旧目录（批次 C）引用旧路径作交叉说明并注「迁移进行中」。
- U-6：digital-human V20.5 实况——自建后端 `dh_display_qemu.cc` / `gc9b72_t210b10.c` 已删除，数字人改自持画布 + `BlitStrip`/`FlushFrame`，但 `Start()` 仍门控 `GetFramebuffer()!=nullptr` → moe 板上降级。此为 D-2 漂移（旧偏差⑥理由失效）的核实依据；渲染通道统一归 digital-human 组件。

### 完成报告

见同目录 `20261020_board-moe_report.md`（分轮报告；末节为本轮：交付清单、六漂移/四补录/八未落地、静态复跑结果、遗留 V1~V7 与主会话收口移交项）。
