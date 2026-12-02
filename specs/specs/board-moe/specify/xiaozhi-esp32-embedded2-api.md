# 接口设计：xiaozhi-esp32-embedded2 子工程 · board-moe 组件（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

- 契约来源：本文件即 embedded2 侧 **board_moe 板级实现契约**的定义处（其余子工程文档只引用；硬件取值口径看 `data-model.md` §1）。
- 落点：`xiaozhi-esp32-embedded2/components/board_moe/`（声明入 `include/`、实现 .cc 留组件根、引用裸名；每设备一个 .cc）。
- 分层：对外契约见 §1（板级聚合与设备适配器对框架/上层可见的面）；跨接口流程见 §2；内部边界见 §3；与构建系统及 main 的接口面见 §4；偏差与对齐记录见 §5。

## 1. 对外契约接口

### `framework::MoeBoard : public Board`（板级聚合，D0 根设备）  [覆盖 AC-3, AC-5]  [稳定性：契约不变]
- `GetBoardType()` 返回 `BOARD_TYPE_NAME`（="moe-cat-xd"）；文件末尾 `FRAMEWORK_DECLARE_BOARD(framework::MoeBoard)` 导出全工程唯一工厂强定义。
- `Init()`：先 `display_.Init()` 后 `codec_.Init()` 再 `wake_.Init()`（显示先给可见反馈、音频在其后、唤醒最后接线，次序为契约级约束；`wake_` 需先 `SetCodec(&codec_)` 注入采集来源）；`Poll()` 转发显示/音频/唤醒/网络（前三者轮询均为空实现，本板当前无轮询型输入源）。
- 设备访问器：覆写 `GetDisplay()/GetCodec()/GetWake()/GetNetwork()`；`GetTouch()/GetImu()/GetPmu()/GetLed()` **不覆写**，取框架默认 `nullptr`（上层按契约降级——未闭环候选登记于 spec）。
- 输入职责（framework REQ-31 口径，全路径 `specs/specs/framework/`）：板级自持输入源、板内归一后经 protected `EmitInput()` 广播语义事件；**本批次无任何输入源、不投递任何语义事件**（头注释与正文同口径）。
- 变更记录：
  - `20261020_board-moe` 迁移登记（按现码补齐 Init 次序契约与「不覆写=降级」口径；REQ-31 输入面为 framework 迁移中定义，本板引用其现码头 `device/board.h` 实况，无冲突）
  - `20261025_net` 对齐现码：`GetWake()` 早已覆写（唤醒批次）而旧文误记「不覆写」，一并更正；新增 `GetNetwork()`（见下网络设备契约）

### `board_moe::Gc9b72DisplayDevice : public framework::DisplayDevice`  [覆盖 AC-6, AC-7, AC-12]  [稳定性：契约不变]
- 驱动形态：**裸 `esp_lcd_panel_io` 自绘面板**（registry 无 GC9B72 驱动，见 plan.md §4 自研举证）；不经 `esp_lcd_panel_*`。
- 生命周期 `Init()`：背光置低 → SPI2 总线（SCLK16/MOSI15/MISO3，两套字段名双赋值防 GPIO0 冲突，`max_transfer_sz=整帧`仅申报上界）→ panel_io（CS17/DC18/mode0/pclk 40MHz（20261108 由 20MHz 提速，见 design §5）/8-8 位命令参数）→ 复位 10ms/120ms → **表前驱动前置**（0x36=0x00、0x3A=0x55）→ **61 条初始化表逐条保序下发**（表内延时按条生效，含表内最终像素格式 0x3A=0x05）→ 表后收尾（0x36=0x00、0x29 显示开启）→ 帧缓冲分配 → 铺底色 → 开背光。
- 帧缓冲契约：`heap_caps_aligned_alloc(32, 360*360*2 取整 32B, SPIRAM|8BIT)`；RGB565。
- 送显契约（`PushFrame`，Refresh/FlushFrame 共用）：`esp_cache_msync` C2M 回写 → 内部 SRAM 32B 对齐中转块 → **16 行/块** CASET/RASET/RAMWR 窗口推送（`PushPixels`）；单笔上界 11520B，无整帧单笔。
- **失败语义（送显）**：`Init` 时内部 SRAM 中转块 `heap_caps_aligned_alloc(32, …, INTERNAL|8BIT)` 失败 → `usable_=false` 且 `Init` 返回 `ESP_ERR_NO_MEM`，不送显、不崩溃；`PushFrame` 块推送中 `PushPixels` 返回非 `ESP_OK` 仅 `ESP_LOGW` 并 break 当前帧（不重试死循环、不阻塞看门狗任务）；**DMA 源恒为 `refresh_block_`（内部 SRAM）**，引擎 `BlitStrip` 条带写回帧缓冲后由本路径统一送显，绝不把 PSRAM 缓冲/引擎条带直交 `esp_lcd_panel_io_tx_color`（GPDMA 无法直访 cacheable PSRAM，直交会迫驱动分配内部 DRAM 私有 TX 缓冲而失败）；`BlitStrip` 只写回帧缓冲、不直推面板。
- 绘制原语覆写全集：`Clear / DrawText / DrawTextCentered / DrawTextCenteredAt / Refresh / BlitStrip / FlushFrame/ SetBacklight(+BacklightOn 板内查询) / Render(空钩子)`；文本经框架矢量字体引擎（`display_font.h`，32px，4bit 覆盖度 alpha 混色入 RGB565，缺字形 8px 占位前进不崩）。
- **整帧送显 TE 同步**（20261025_te-sync）：初始化收尾（0x29 后）下发 0x35 0x00 开 GC9B72 TE 输出；LCD_TE（GPIO8）输入 + 边沿中断 → 二值信号量；`PushFrame` 先排空旧信号再等 TE 帧起始（约 30ms 超时兜底，缺失降级无同步送显，不阻塞不报错）——上游（EAF 皮肤 / 数字人）无需感知，`FlushFrame` / `FlushFrameRect` 语义不变。板级**不覆写** `FlushFrameRect`（AC-24 形态纪律：单 GRAM 无双缓冲，局部/分片送显致满屏密集横条），数字人脏区送显经框架基类默认退化整帧 TE 对齐送显（20261108 撤销外部第二轮误引入的子矩形覆写）。TE 等待自适应降级：连续超时判 TE 缺失即跳过空等，并周期打印命中/超时计数。
- **送显形态纪律**（20261101_te-revert 补记，与 AC-24 同步）：板级送显**只允许**「整帧一次 TE 对齐 +
  连续写完」这一形态——**不得**引入分片 / 片级 TE 对齐（每片各等一次 TE 会让画面逐片推进，把 1 条
  撕裂分界放大为 N 条，实机表现为满屏密集横条）；**不得**据此在应用层引入局部送显假设（本板
  `FlushFrameRect` 未覆写，基类退化为整帧送显）。送显形态的任何改动须先真机目视确认横条数量不增加。
- 变更记录：
  - `20261020_board-moe` 迁移登记 + 对齐：送显粒度「逐行」修正为 16 行分块（D-1）；GetFramebuffer nullptr 理由改写（D-2，原 32bpp 越界前提随数字人 V20.5 后端删除而失效，保留理由=框架降级契约+真机通道归 digital-human）；表前/表外前置收尾命令补文（D-4）

### `board_moe::Es8311Es7210CodecDevice : public framework::CodecDevice`  [覆盖 AC-8, AC-11, AC-13]  [稳定性：契约不变]
- `Init()`：PA/SEL 输出锁存先置安全电平（PA 低、SEL 低=ESP 路由）→ I2C0 master（SDA40/SCL39，400kHz，板载上拉故禁内部上拉）→ I2S0 全双工 std 模式（MCLK38/BCLK47/WS21/DOUT42/DIN14，16kHz/16bit 立体声，auto_clear=true）→ esp_codec_dev 控制/数据面装配（ES8311 OUT + ES7210 IN）。**ES8311(DAC) 与 ES7210(ADC) 相互独立初始化**：`es8311_codec_new` 失败仅 ES8311 侧降级（DAC 不可用，不影响麦克风/唤醒），`es7210_codec_new` 失败仅 ES7210 侧降级（麦克风不可用，不影响播放）；任一侧失败不再早退，`out_dev_`/`in_dev_` 各自按芯片可用性创建；两侧全挂仅告警（2026-10-25 调试修正，偏差⑨）。
- I2C 总线诊断：`Init` 在 `i2c_new_master_bus` 成功后调用 `ScanI2cBus()`，一次性扫描 0x08~0x77 全部 7-bit 地址并 `ESP_LOGI` 打印在线设备（如 `ES8311(0x18)/ES7210(0x40)/QMI8658(0x6B)`）；若全部 NACK 则 `ESP_LOGW` 提示 SDA/SCL 引脚、上拉、供电问题——用于区分「总线整体断了」与「单个芯片没响应」（2026-10-25 调试新增，非 AC 判据）。
- ES8311 配置：`pa_pin=-1`（PA 由板级直接控，不交 codec 层）、`use_mclk=true`、从模式；ES7210 配置按实头文件字段（`ctrl_if/master_mode/mic_selected/mclk_src/mclk_div`，见偏差⑧）、先只选 MIC1（整机麦克风实装数未确认）、mclk_div=0（默认 256 比）。
- 播放面：`StartOutput/StopOutput/Write/SetAudioMuted`；功放联动纪律——开播放前置低、播放开（非静音）置高、静音/停止拉低；静音时 `Write` 吞帧不下发。`out_dev_==nullptr` 时 `StartOutput` 返回 `ESP_ERR_NOT_SUPPORTED`（DAC 降级）。
- 采集面：`StartInput/StopInput/Read/SetMicMuted`；开采集设增益 30dB；`in_dev_==nullptr` 时 `StartInput` 返回 `ESP_ERR_NOT_SUPPORTED`（麦克风降级，唤醒检测拿不到输入则 `detection` 切换告警 err=262）——**DAC/ADC 任一侧缺失互不阻断另一侧**（AC-13 扩面：原仅「采集失败不阻断播放」，现双向解耦）。
- 音量面：`ApplyVolume()` 覆写——框架 `SetVolume` 后落 `esp_codec_dev_set_out_vol`（默认音量取基类 kDefaultVolume=60；MCP「调节声音」板级落点，AC-11）。
- 变更记录：
  - `20261020_board-moe` 迁移登记 + 补录 AC-11/AC-13 对应契约（旧 REQ-7 未承载）
  - `2026-10-25` 调试修正：DAC/ADC 初始化解耦（偏差⑨）+ 新增 I2C 总线扫描诊断（均不引入新 AC）

### `board_moe::WifiNetworkDevice : public framework::NetworkDevice`（D6 网络）  [覆盖 AC-18, AC-19]  [稳定性：契约新增（20261025）]
- 落点：声明入 `include/moe_devices.h`、实现 `moe_network.cc`（每设备一个 .cc）；与 1.75C 板同构实现（板级无关逻辑一致，差异仅命名空间/日志 tag）。
- `Init()`：幂等底座——`esp_netif_init` + `esp_event_loop_create_default` + `esp_wifi_init`（允许 `ESP_ERR_INVALID_STATE` 重入）→ 注册 `WIFI_EVENT` 全量 + `IP_EVENT_STA_GOT_IP` → 生成热点名 `Xiaozhi-<MAC 末两字节>` → **预建 STA netif**（先于首次 `esp_wifi_start`，否则 STA netif 永不 netif_add，收首个 DHCP 包即崩）→ `TryStartSta()`。
- STA 主链路：`RequiresProvisioning()` 为真（无凭据）→ 不启动 STA；否则读 NVS `wifi_ssid/wifi_pass` → `esp_wifi_set_mode(AP 在跑 ? APSTA : STA)` → 下发配置 → `esp_wifi_start`（仅首次）→ 启连接总超时（30s）→ `esp_wifi_connect()`；链路已 up 时短路并重播链路就绪事实（不打断既有 IP）。
- 事件→事实：`IP_EVENT_STA_GOT_IP` ⇒ `EmitNetworkUp()` + 停超时；`WIFI_EVENT_STA_DISCONNECTED` ⇒ 原因码映射人类可读文案 + `NetworkFailureKind` 分类后 `EmitNetworkDown(info)`；连接超时未获 IP ⇒ `kTimeout` 断开。**重连/失败判定归框架配网服务，本设备只广播事实。**
- 配网入口能力：`SupportsProvisioning()=true`；`StartConfigAp()` 恒切 **APSTA**（AP-only 下 STA 接口未开、无法扫描）并起开放热点（channel 1 / 最多 4 连接）；`StopConfigAp()` 已配网回落 STA（已连则不重连，避免打断刚建立的 IP/OTA 握手）、未配网 `esp_wifi_stop` 回落空模式；`GetApWebUrl()` 取 AP netif 网关地址、取不到回落 `http://192.168.4.1`；`ScanWifiAps()` 阻塞扫描回填板级无关结构，无线栈未启时返回 `ESP_ERR_INVALID_STATE`（配置页退化手动输入）。
- 网络接口：`GetNetworkInterface()` 返回板内 `EspNetwork`（78/esp-ml307，WebSocket/TCP），解除 OTA / WS / 主题下载的「取不到网络接口」降级。
- 降级纪律：无线栈初始化失败仅 `ESP_LOGE` 返回错误码，不阻断板级其余设备与开机流程。
- 变更记录：`20261025_net` 新增（承 REQ-12/F-7）

## 2. 跨接口流程

### 2.1 上电初始化链（现状）  [覆盖 AC-3, AC-6, AC-8]
`framework::App` 装配 → `CreateBoard()`（本板强定义）→ `MoeBoard::Init()`：显示（含 130ms 复位等待与 61 条表）→ 音频（控制面+数据面+安全电平）→ 框架主循环 `Poll()` 转发。
- 时序约束：显示先于音频；PA 未开前不得有下游送数（Init 期恒低）。

### 2.2 渲染消费面（上层→本板显示）  [覆盖 AC-7, AC-12]
文本类消费方（启动提示等）经 `DrawText*/Refresh`；EAF 时钟皮肤与数字人引擎经 `BlitStrip`（RGB565 直拷入帧缓冲）+ `FlushFrame`（分块送显）；**帧缓冲直取方（数字人可用性门控）恒见 nullptr ⇒ 数字人在本板降级为无渲染**（解锁属 digital-human 组件真机渲染通道条目，非本板范围）。
- 变更记录：`20261020_board-moe` 迁移登记（数字人 V20.5 原语化后的消费面实况取代旧偏差⑥记载的 32bpp 直写形态，D-2/D-3）。

## 3. 内部模块边界说明（非对外契约）

- 匿名命名空间内：初始化表数据（`kGc9b72Init[61]`）、色深转换/混色 lambda、分块常量（kBlockRows=16）、字号/底色/字色常量——变更不触发跨子工程评审，但**表内容与次序属 AC-6 判据**，改动须回 `data-model.md` §1 与实机核对纪律。
- 布局硬约束：组件根不放 .h；`INCLUDE_DIRS include`；`WHOLE_ARCHIVE` 必加（工厂强定义覆盖 framework 弱兜底）。

## 4. 与构建系统 / main 的接口面（REQ-10/AC-10/AC-14 承载）

- **工程根 `CMakeLists.txt`**：选板单一决定点（`set(BOARD "qemu")` 注释含 moe 取值 + `XIAOZHI_BOARD` 覆盖）→ `COMPONENTS` 过滤 → 板级默认值「存在才合并」→ 非 qemu 板 `SDKCONFIG=sdkconfig_<BOARD>` 隔离 → assets 镜像链按本板分区表行推导几何。
- **`main/CMakeLists.txt`**：两段自探测选中板（环境变量→工程根 `set(BOARD "…")` 字面量，跳过引用 ENV 行；首遍独立进程可见面仅此两者）→ 仅 qemu 纳入 REPL 源（`xiaozhi/xiaozhi_repl.cc`、`digital_human/digital_human_repl.cc`）+ `board_qemu` 依赖 + `target_compile_definitions(... XIAOZHI_BOARD_QEMU_REPL)`。
- **main 四文件宏守卫**：`application.{h,cc}`、`xiaozhi/{include/xiaozhi_app.h,xiaozhi_app.cc}` 以 `#ifdef XIAOZHI_BOARD_QEMU_REPL` 包裹 REPL 头包含/成员/注册。
- 兼容性红线：以上联动点范围**唯一**由 REQ-10/AC-10 授权；其余任何 main/framework/既有板文件不触达（AC-5）。

## 5. 偏差与对齐记录

**历史偏差（旧 design §7 ①~⑧，原文留档见 `specs/changes/20261020_board-moe/`；处置现状逐条核实）**

- **偏差①（2026-10-13）**：本批须改 main（REPL 条件化）——原 AC-5「只动板组件」假定废止，按 REQ-10 落地。**已定稿**（AC-5 范围口径随迁定稿）。
- **偏差②（2026-10-13）**：组件解析首遍独立进程拿不到选板结果，main 自行两段探测。**已定稿**为常驻机制（§4）。
- **偏差③（2026-10-14）**：切板后板级 defaults 被旧 sdkconfig 压住 → 按板隔离配置文件。**已定稿升格 AC-14**（D-6：从缺陷修复文本升为构建配置契约）。
- **偏差④（2026-10-14）**：工程级必需 4 开关未固化致独立 sdkconfig 链接失败 → 入主 `sdkconfig.defaults`。**已定稿入 AC-14/data-model §5**。
- **偏差⑤（2026-10-14）**：OTA 槽 0x3f0000 余量不足 → 对齐既有板扩 0x420000、assets @0x860000/0x7A0000。**已定稿入 data-model §4**。
- **偏差⑥（2026-10-14）**：帧缓冲直取会踩内存 → 恒 nullptr。**迁移对齐 D-2**：前提失效（`dh_display_qemu.cc` 等自建后端已随数字人 V20.5 删除；其连带记载「退回 dh_display_gc9b72 后端重复初始化 SPI2」之旧链路亦不存在——现数字人门控查 `GetFramebuffer()!=nullptr` 即降级）；**行为保留、理由改写、升格 AC-12**；解锁真机渲染通道归 `specs/specs/digital-human/`（其 design §18.9/§19 口径）。
- **偏差⑦（2026-10-14）**：GPIO3 strapping 受限项沿用（原始工程实测可跑）。**未闭环复核项**（实机条件，登记 spec 工程约束 + UT-15）。
- **偏差⑧（2026-10-13）**：`es7210_codec_cfg_t` 实际字段与预想不同 → 按实头文件改写、仅选 MIC1。**已定稿**（§1 音频契约）。
- **偏差⑨（2026-10-25）**：`Es8311Es7210CodecDevice::Init()` 原实现中 `es8311_codec_new` 失败即 `return ESP_FAIL`，导致后续 ES7210(麦克风 ADC) 初始化被跳过、`in_dev_` 恒为 null；实机出现 `ES8311(0x18) I2C NACK` → 唤醒 `StartInput` 返回 `ESP_ERR_NOT_SUPPORTED`(err=262)、`detection` 切换失败。**修正**：ES8311(DAC) 与 ES7210(ADC) 初始化相互独立，任一侧芯片 I2C 无响应仅该侧降级（`out_dev_`/`in_dev_` 各自按可用性创建），不再因 DAC 失败拖死麦克风/唤醒；并新增 `ScanI2cBus()` 启动期一次性扫描 I2C 总线（0x08~0x77）打印在线设备，区分「总线整体断」与「单芯片缺失」。属调试期健壮性修正，**不引入新 AC**、不改动既有 REQ/契约语义；代码为事实源（`moe_codec.cc`）。

**迁移对齐新增（2026-10-20，代码为事实源）**

- **D-1 送显粒度**：REQ-6/AC-7 文本「逐行」vs 现码 16 行分块（+SRAM 中转+cache 回写）。按实现对齐，判据意图不变，AC-7 原号保留。
- **D-3 显示原语面**：REQ-6 能力清单四项 vs 现码全 DisplayDevice 原语覆写（含 DrawText* 三式/Refresh/Render/Poll）。文本绘制复用矢量字体引擎为旧 design §3 已载、清单补全入 F-4 正文与 §1。
- **D-4 初始化表前置/收尾**：现码表外增加 0x36/0x3A 前置与 0x36/0x29 收尾（旧文仅笼统「表后补」）；61 条表本体未变（AC-6 复跑确认）。
- **D-5 REPL 守卫机制演进**：`CONFIG_BOARD_QEMU_CONSOLE_REPL` 旧守卫已被宏+两段探测取代（main/CMakeLists 注释记载动机=切板后符号残留不可靠）；AC-10 判据按现机制复述，quickstart §5 增设「旧符号须为空」断言。
- **D-6 配置隔离升格**：见偏差③处置。
- **B-1~B-4 补录入册**：B-1 `ApplyVolume` 音量落硬件（AC-11）；B-2 采集增益 30dB + IN 初始化失败不阻断播放（AC-13）；B-3 按板 sdkconfig + 主 defaults 四开关（AC-14）；B-4 工程根 assets 镜像链消费本板分区表行（`esptool_py_flash_to_partition(flash assets)` + 几何由分区表推导，data-model §4 联动，不另立 AC——属工程根 asset-build 机制对本板的供数，交叉组件 `specs/asset-build` 批次进行中）。
- **观察项（不判偏差）**：板内多处注释引用「REQ-23/REQ-12/REQ-19/REQ-31/REQ-38」——前四者为 framework 口径编号（REQ-23 在 `docs/board-dev.md` 指「每设备一个 .cc」，与 framework requirements 现行 REQ-23「主状态二级化」**编号不同所指**；framework 迁移进行中，以现码行为与本组件文字描述为准，编号对账归 framework 组件收口，本板不改注释不越权——`specs/specs/framework/`（目标路径，现旧目录 `specs/framework/`））。

## 6. 20261025_touch-wake 增量契约（REQ-14 / F-8 / AC-22 · 触摸输入）

- **新文件** `components/board_moe/moe_touch.cc` + 声明入 `include/moe_devices.h`：`board_moe::NativeTouchDevice : public framework::TouchDevice`。
  - `esp_err_t Init()`：IDF 原生触摸传感器驱动（`driver/touch_sens.h`，组件 `esp_driver_touch_sens`，S3 = touch V2）——
    `touch_sensor_new_controller`（`TOUCH_SENSOR_DEFAULT_BASIC_CONFIG` + 1 组采样 `TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(500, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_2V2)`，示例默认口径）→
    三通道 `touch_sensor_new_channel`（通道号 9/10/11，取 `BOARD_PIN_TC1/2/3`；通道配置 active_thresh 估算值 2000 + 默认充放参数）→
    `touch_sensor_config_filter`（`TOUCH_SENSOR_DEFAULT_FILTER_CONFIG`）→
    初始 oneshot 扫描 ×3（初始化基准数据）→ 按 benchmark × `kThreshBmRatio`（1.5%，board 内 constexpr）重配活动阈值 →
    `touch_sensor_register_callbacks`（on_active/on_inactive，ISR 上下文只做 `vTaskNotifyGiveFromISR`）→
    `touch_sensor_enable` + `touch_sensor_start_continuous_scanning`；
    **任一步失败仅告警降级**（`usable_=false`、任务不创建、无点击投递），不早退阻断。
  - `void SetOnClick(std::function<void()>)`：板级注入归一出口；自持任务等通知（活动→释放沿记一次点击、等释放通知后再武装，防连发）→ 经 `RegisterClick()` 做**三击判定**（相邻点击间隔须 < `kTripleClickWindowUs` 窗口，否则计数重置；累计 3 次才调用 `on_click_` 广播 `kVoiceListening`；单点/双击不触发，防误碰，20261025_touch-triple）。
  - 新增成员 `uint8_t click_count_` / `int64_t last_click_us_`（点击计数与上次点击时间戳）+ `static constexpr kTripleClickWindowUs`（窗口阈值，板内 constexpr）+ 私有 `void RegisterClick()`。
  - `void Poll()`：空实现（检测为自持任务驱动，不经轮询入口——生产代码无人驱动 `Board::Poll`）；`bool ReadTouch(int*,int*)` 恒 false（触摸板无坐标系，属预期）。
- **`moe_board.cc`**：聚合成员 `board_moe::NativeTouchDevice touch_;`；Init 次序在网络之后追加 `touch_.SetOnClick([this]{ EmitInput(Board::kVoiceListening); }); touch_.Init();`；`GetTouch()` 覆写返回 `&touch_`；`Poll()` 追加 `touch_.Poll()`（空实现，保聚合结构一致）。
- **`board_moe/CMakeLists.txt`**：SRCS 增 `moe_touch.cc`；REQUIRES 增 `esp_driver_touch_sens`。
- **唤醒语义**：点击屏幕 → `kVoiceListening`（与 BOOT 单击同向，用户裁定 20261025_touch-wake）；状态相关方向归主工程状态机既有迁移规则，本板与 main 均不新增事件/状态。

## 7. 20261103_moe-bluetooth 增量契约（蓝牙配网 · F-9）

- **framework 接口扩展**（`framework/device/network.h`，与现有 `SupportsProvisioning/StartConfigAp/...` 同组风格，基类默认「不支持」、不引入蓝牙依赖，保持板级无关）：
  ```cpp
  virtual bool SupportsBleProvisioning() const { return false; }
  virtual esp_err_t StartBleProvisioning() { return ESP_ERR_NOT_SUPPORTED; }
  virtual esp_err_t StopBleProvisioning() { return ESP_ERR_NOT_SUPPORTED; }
  ```
- **ProvisionService 并列启动**（`framework/provision/provision_service.cc`）：`Enter()` 在 `net->StartConfigAp()` 成功后追加：
  ```cpp
  if (net->SupportsBleProvisioning()) {
      net->StartBleProvisioning();
  }
  ```
  `Exit()` 在 `net->StopConfigAp()` 旁追加 `net->StopBleProvisioning();`。SoftAP 与 BLE 并行开启、共用同一出口（kNetworkUp → kProvisionOk）。
- **板级 BluFi 类**（`components/board_moe/moe_bluetooth.h/.cc`）：移植参考工程标准 BluFi（NimBLE 路径，IDF v6.0.2 `esp_blufi` 组件），重命名 `MoeBleProvisioning`（单例）；持有 `framework::NetworkDevice* net_`（由 `WifiNetworkDevice::StartBleProvisioning(this)` 注入自身），凭据落地调 `framework::Provision::SaveWifiCredential` + `net_->ConnectWifi()`；移除对参考工程 `wifi_manager`/`ssid_manager` 的依赖。
- **WifiNetworkDevice 接入**（`components/board_moe/include/moe_devices.h` + `moe_network.cc`）：覆写 `SupportsBleProvisioning()` 返回 true；`StartBleProvisioning()` 调 `MoeBleProvisioning::GetInstance().Start(this)`；`StopBleProvisioning()` 调 `MoeBleProvisioning::GetInstance().Stop()`。
- **设备名**：`Xiaozhi-Blufi`（与小智 App 一致）。
- **构建开关**（`components/board_moe/sdkconfig.defaults` 追加）：
  ```
  CONFIG_BT_ENABLED=y
  CONFIG_BT_NIMBLE_ENABLED=y
  CONFIG_BTDM_CTRL_MODE_BLE_ONLY=y
  CONFIG_BT_NIMBLE_BLUFI_ENABLE=y
  ```
  已存在的 `sdkconfig_moe` 需手工同步（IDF「已有值优先于 defaults」）。
- **依赖**（`components/board_moe/CMakeLists.txt` REQUIRES 追加）：`bt nimble esp_timer mbedtls`（PSA Crypto 来源）。
- **集成点（与 SoftAP 配网共用出口）**：
  ```
  App::Init → ProvisionService::Start（订阅状态事件）
    → 状态机：无凭据 → kProvisioning
      → ProvisionService::Enter:
          net->StartConfigAp()        // SoftAP 热点（现有）
          net->StartBleProvisioning() // BLE 广播 Xiaozhi-Blufi（新增，若 SupportsBleProvisioning）
      → BLE 路径：App 连接 → 安全握手(ffdhe3072+SHA256+AES-CTR) → 下发 SSID/密码
          → MoeBleProvisioning: Provision::SaveWifiCredential + net->ConnectWifi()
      → SoftAP 路径：App 连热点 → 配置页提交
          → ProvisionService::SaveHandler: Provision::SaveWifiCredential + net->ConnectWifi()
      → 任一路径成功 → kNetworkUp → ProvisionService 投 kProvisionOk → 状态机退出
      → ProvisionService::Exit: net->StopConfigAp() + net->StopBleProvisioning()
```

## 8. 20261123_bargein-echo-gate 增量契约（参考时延校准改写策略收紧 · F-5/AC-25）

- 背景：moe 真机播报期日志实证 `[REF] 参考时延校准` 在单次播报内连续大幅改写（1969→1536→1038→559→487 样本，相关度 0.34~0.63）——起播初期校准窗口被 I2S TX 通路启停瞬态污染，改写即重置 AEC 对齐、消回声残留涌出，配合应用侧 vadnet 误报起音形成「播放总被断」根因链（完整取证见 `../../../changes/20261123_bargein-echo-gate/requirement.md`，对端口径见 `../xiaozhi-service/specify/design.md` §3.10）。
- 收紧口径（机制细节单点真源在本节，spec 只留行为语义）：
  - **起播冷却窗**：播报开始（参考环有持续能量起算）后冷却窗内（常量，初值 2000ms，与应用侧收敛静默窗 1500ms 同数量级）**不改写** `ref_delay_samples_`——只跑观测不落值；
  - **单次改写限幅**：冷却窗外单次改写幅度受限幅常量约束（初值 256 样本 ≈16ms），超出按限幅步进——防校准窗口被突发污染导致对齐跳变；
  - **相关度门槛维持**：`kRefCalAcceptCorr` 既有取值不变；EMA 平滑系数不变。
- 不动面：校准算法本体（互相关搜索窗口/步进）、参考环、mic 通路增益策略（播报期降档逻辑既有）、ES7210/ES8311 初始化契约零变更；对应用层零新接口（策略纯板级内部）。
- 验证：对 `moe_codec.cc` 校准实现静态断言（冷却窗常量 + 限幅约束 + 改写守卫分支）+ 选中本板构建退出码 0；真机运行级三段归 IT-20（条件项）。

## 9. 20261124_self-echo-loop 增量契约（校准门槛修订 + 增益恢复时序 + 回声相关峰值查询 · F-5/AC-25 修订 / AC-26）

- 背景：moe 真机日志（2026-11-24）取证回声自打断死循环双根因链——①tts stop 后静默增益过早恢复 37.5dB（播完 ≈1.1s）把回声尾放大到饱和 32768 上行，服务端误识别成用户语音同句重播；②播报期 AEC 残留峰值 25984 < 应用侧饱和拦截线 30000 放行误 abort，且参考时延校准弱相关震荡改写（0.31/0.54/0.55）加剧对齐失稳（完整取证见 `../../../changes/20261124_self-echo-loop/requirement.md`，对端口径见 `../xiaozhi-service/specify/design.md` §3.14）。
- 机制口径（单点真源在本节，spec 只留行为语义）：
  - **校准采纳门槛修订**：`kRefCalAcceptCorr` 0.30 → 0.50（弱相关噪声改写挡在门外；其余收紧策略——起播冷却窗 2000ms、单次改写限幅 256 样本、EMA 平滑——沿 §8 零变更）；
  - **静默增益恢复窗**：37.5dB 静默恢复须满足「静默命中（既有 kMicDuckHoldUs=500ms）AND **距最近播放写入 ≥ 恢复窗常量 2000ms**」（DEC-B2 已裁定，判据经句间停顿实证精化——句间 1.2s 无 Write 期间 tts stop 未发生、StopOutput 时刻会取到上一轮值，取 last_write 统一覆盖句间停顿与 tts stop 后两场景：句间 <2s 不恢复、tts stop 后 ≥2s 必恢复）；窗内维持播报期降档值（24dB）；判据抽纯函数 host 可测，不引新跨层通知；
  - **回声相关峰值查询（跨层新接口）**：板级暴露「最近上行批次 mic × 播放参考归一化互相关峰值」查询（复用 `CalibrateRefDelay` 既有互相关计算，按 Read 批次滚动更新）；应用层 barge-in 门控据此判回声残留（阈值 0.5，与应用侧 `ShouldTriggerBargeIn` 第六参数对接；对端口径见 xiaozhi-service AC-165）。
- 不动面：校准算法本体（搜索窗口/步进）、参考环、ES7210/ES8311 初始化契约、播放/采集启停语义、增益降档触发条件（播报期降档既有）零变更。
- 验证：静态断言（门槛常量 0.50 + 恢复窗常量与守卫分支 + 相关峰值查询接口在位）+ 选中本板构建退出码 0；真机运行级归 IT-24（xiaozhi-service 集成点增量，条件项）。

### §9.1 缺陷②追加：采集热路径日志纪律（AC-27）

- 背景：真机 `task_wdt` 抓到 `audio_input` 任务卡在 `moe_codec.cc:442`——`Read()` 内 5s 统计窗日志（`[MIC] 近5s…`）以 INFO 级同步写 UART，UART 慢速写阻塞采集任务（backtrace 留档于 `../../../changes/20261124_self-echo-loop/requirement.md`）；采集停摆是「打断后上行语音静音」（对端 `xiaozhi-service` AC-166）的确凿从证之一。
- 口径：`[MIC]` 统计窗 5s → 30s（常量承载）；日志级别 INFO → DEBUG；`Read()` 正常返回路径零新增阻塞调用；伴随三案区分埋点——统计行补打 `mic_slot` 当前声道（定位"静音=切错声道"案），应用侧上行批峰值 / AFE 输出峰值埋点归 xiaozhi-service 侧任务（§9 机制细节单点真源仍在本文件）。

## 20261128_speaking-half-duplex-wake 播报期退出落点（已裁定冻结）
- `moe_codec.cc` 的播报期参考回环写入（`ref_ring_`）与 mic ducking（24dB 降档）在播报期停止——设备播报期不上行（对端 AC-170）故无需 AEC 参考与回声抑制增益；播报期 mic 维持常规增益以保障板级裸麦 wake 检出唤醒词。
- AC-25/26/27 的校准常量（`kRefCalAcceptCorr` 0.50 / 冷却窗 / 限幅）、静默增益恢复纯函数 `ShouldRecoverMicGain`、热路径统计纪律（30s/DEBUG/mic_slot）**资产保留不删除**，仅播报期不参与（因无上行）。
- 会话侧播报期不 Read，codec 输入引用计数让位板级 wake 独占；`Read()` 正常返回语义零变更（AC-27 不回归）。

## §10 唤醒采集任务启停并发契约（AC-28 · 20261128_wake-stop-race）

- 背景：moe 真机 2026-11-28 15:40 播报期崩溃——`tts start → XiaozhiApp::SetPlaying → App::SetPlaybackWakeDetection → App::SyncDetection → MoeWakeDevice::StopDetection → eTaskGetState(task_)` 触发 `configASSERT(pxTCB)` 复位。归因：`StartDetection`/`StopDetection` 无互斥、`running_`/`task_` 非原子；Stop 的 1s 超时分支只置空 `task_` 不回收活任务，并发 Start 再 `Launch` 覆盖句柄，下一轮 Stop 拿到空/悬垂句柄即断言。backtrace 用主干 ELF 解析会错配出 `QemuBoard`/`StopChat`（moe 板不编译 QemuBoard）；须用打包 worktree 同批 ELF 逐帧解析（本次为 `/home/leiyf/esp/xiaozhi-esp32-moe` 15:13 构建）。
- 契约（本板 `MoeWakeDevice` 自持，应用层零改动）：
  - `StartDetection` / `StopDetection` 全程在同一互斥临界区内执行，`running_` 翻转与 `task_` 写入/回收对外表现为原子；不得出现 `running_==true && task_==nullptr`。
  - `eTaskGetState(task_)` / `DeleteWithCaps(task_)` 调用前必须有 `task_ != nullptr` 守卫；等待任务挂起的循环须设超时上界，避免句柄失效后无限等。
  - Stop 的 1s 超时分支同样走 `DeleteWithCaps` 回收任务并置空 `task_`，不得只置空遗留活任务；成功后 `codec_->StopInput()`、`stereo_buf_`/`mono_buf_` 释放。
  - `CaptureTask` 保持先 Give `task_exited_` 再 `vTaskSuspend(nullptr)` 的握手顺序，由 Stop 侧跨任务删除（PSRAM 栈不自删）；新增互斥不得在任务自身上下文递归加同一把锁造成死锁。
- 不动面：唤醒检测对外接口（`StartDetection`/`StopDetection`/`SetWakeWordModel`）签名与返回语义、命中事件上报、裸麦喂数链路、播报期检测开关策略（对端 AC-172/173）零变更。
- 验证：静态断言（互斥锁覆盖启停全临界区 + `eTaskGetState` 前 null 守卫 + 超时分支含删除与置空）+ 选中本板构建退出码 0；真机播报期高频启停无 `assert failed: eTaskGetState` 为运行级条件项。
