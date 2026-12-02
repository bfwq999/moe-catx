# 数据模型：board-moe 组件（现状）

> 本组件**无数据库表、无 NVS 键、无运行期持久化**——板级组件只承载硬件适配，一切数据为**构建期配置**。本文即该构建期数据的唯一真源：§1 硬件契约（引脚/器件常量表，AC-4 核对基准）、§2 板级配置头常量层、§3 板级构建默认值、§4 分区表布局、§5 工程级联动配置契约、§6 托管依赖、§7 迁移与回滚。

## 1. 硬件契约表（引脚 / 器件；AC-4 逐项核对基准）

来源：`MOE_CAT_XD_HARDWARE_TEST_V1/board_pins.json`（DeskBot V1.1 原理图 U3 网表核对，已实机跑通，`source_sha256=a512bb5e…6b7addb0`）+ 产品规格书 V1.3（`specs/changes/20261020_board-moe/requirement.md` U-x 记载：docx 已复制至组件 `artifacts/`）。**GPIO 号为 U3 IO 标签，不是模组 pad 号。** 转录完整性由本表承载（外部 json 不在仓，U-2）。

| 域 | 信号 | GPIO/取值 | 备注 |
| --- | --- | --- | --- |
| 显示 | LCD_SCLK | 16 | SPI2_HOST |
| 显示 | LCD_MOSI(SDA) | 15 | |
| 显示 | LCD_MISO(SDO) | 3 | 屏端 FPC 与板端编号反向对应；GPIO3 为 strapping 引脚，原始工程实测可用（工程约束登记） |
| 显示 | LCD_CS | 17 | |
| 显示 | LCD_DC | 18 | |
| 显示 | LCD_RESET | 7 | |
| 显示 | LCD_TE | 8 | 20261025_te-sync 起启用：GC9B72 TE 输出，送显前等帧起始（旧决策「当前批不使用」已废止——动画皮肤界面撕裂可见化） |
| 显示 | LCD_BACKLIGHT | 2 | 经 AO3400A MOSFET，高=亮 |
| 显示 | 面板 | GC9B72，2.1" 圆屏 360×360，4-Wire SPI，RGB565，pclk 40MHz（20261108 由 20MHz 提速治整帧送显 fps，见 design §5；回退 20MHz） | 初始化表 61 条（见 embedded2-api §显示契约） |
| I2C | I2C_SDA / I2C_SCL | 40 / 39 | 400kHz、2.2k 板载上拉（不开内部上拉）；挂 ES8311 / ES7210 / QMI8658A |
| 音频 | AUDIO_MCLK | 38 | |
| 音频 | AUDIO_BCLK | 47 | |
| 音频 | AUDIO_LRCK(WS) | 21 | |
| 音频 | AUDIO_DOUT | 42 | → ES8311（扬声器） |
| 音频 | AUDIO_DIN | 14 | ← ES7210（麦克风） |
| 音频 | AMP_ENABLE(PA_CTRL) | 1 | 高=开功放（NS4150B） |
| 音频 | AUDIO_SELECT | 44 | **低电平 = ESP 音频路由**（板上另有 AC6969D BT 音频，该线必须常低） |
| 音频 | I2C 地址 | ES8311 0x18 / ES7210 0x40 | 16kHz / 16bit |
| IMU | QMI8658A | I2C，实板地址 **0x6B** | WHO_AM_I 须 0x05；原理图曾标 0x6A，以实机为准（常量固化、设备未接入） |
| 触摸 | TC1 / TC2 / TC3 | 9 / 10 / 11 | ESP32-S3 原生电容通道（常量固化、未接入） |
| RGB | WS2812 DIN | 43 | RMT；GRB；灯数 `BOARD_RGB_LED_COUNT=1`（BOM 确认后只改配置不改契约）；已接入（20261106_split-device-settings 批 B3：`RgbLedDevice` led_strip 封装，颜色仲裁在应用侧氛围灯状态对象） |
| 电源 | BAT_ADC / VOL_ADC | 4 / 5 | ADC 采样（常量固化、未接入） |
| USB | USB_DM / USB_DP | 19 / 20 | 原生 USB Serial/JTAG；不用 UART0（43/44 被 RGB/AUDIO_SEL 占用） |
| 按键 | KEY1(BOOT) | 0 | 实体按键（常量固化、输入归一未接入，framework REQ-31 口径） |
| 主控 | ESP32-S3-WROOM-1U-N16R8 | 16MB Flash + 8MB Octal PSRAM | 原理图「32MB」标注与料号冲突，以 N16R8 实测为准 |

**变更记录**
- 20261020_board-moe 自旧 `design.md` §1 迁入并升格为 AC-4 核对基准；「未接入」列注为迁移时点对齐核实（常量先行固化属 F-3 承载、设备接入属未闭环候选）。

## 2. 板级配置头常量层（写死层，无 Kconfig）

- 落点：`components/board_moe/include/config.h`；形态：`BOARD_*` 宏字面量，**不经 Kconfig 参数化**（REQ-3 裁定；与工程板级模板 docs/board-dev.md 的 Kconfig 参数化路径有意不同，见 checklist DEC-2 历史口径）。
- 常量集合（分组清单，逐项值见 §1 硬件契约表）：板型身份串 `BOARD_TYPE_NAME`（=moe-cat-xd）；显示分辨率/位深/镜像与偏移/MADCTL 朝向参数/SPI 频率；显示 8 路引脚；I2C 2 路 + 频率；音频采样率（输入/输出）/位深 + I2S 5 路 + PA/SEL + SEL 电平极性 + 双 codec 地址；IMU 地址 + 身份值；触摸 3 路；RGB DIN；电源采样 2 路 + USB 2 路；BOOT 键。
- 变更纪律：任何取值变更须先回本表与对应设计文本（旧文指向 `specs/board-moe/design.md` §1 的注释即此纪律，现真源=本文件 §1）。

**变更记录**
- 20261020_board-moe 迁移登记（旧 design §1/REQ-3 承载的写死层口径入册）。

## 3. 板级构建默认值（`components/board_moe/sdkconfig.defaults`）

| 配置键 | 值 | 含义 | 消费方 |
| --- | --- | --- | --- |
| `CONFIG_ESPTOOLPY_FLASHSIZE_16MB` + `CONFIG_ESPTOOLPY_FLASHSIZE` | y + "16MB" | Flash 容量 choice（须同时翻标志与字符串） | esptool/分区表 |
| `CONFIG_PARTITION_TABLE_CUSTOM` / `_CUSTOM_FILENAME` / `PARTITION_TABLE_FILENAME` | y / `components/board_moe/partitions.csv` | 本板分区表随板 | IDF 构建 |
| `CONFIG_SPIRAM` / `CONFIG_SPIRAM_MODE_OCT` / `CONFIG_SPIRAM_SPEED_80M` | y / y / y | Octal PSRAM 80MHz（不置 OCT 则 mspi_init 报 wrong PSRAM line mode 中止）；CLK/CS 取模块默认（S3 固定 30/26，不臆造） | esp_psram |

**变更记录**
- 20261020_board-moe 迁移登记（旧 design §5）。

## 4. 分区表布局（`components/board_moe/partitions.csv`，16MB）

| 分区 | 类型 | 偏移 | 大小 | 用途 |
| --- | --- | --- | --- | --- |
| nvs | data/nvs | 0x9000 | 0x4000 | framework storage |
| otadata | data/ota | 0xd000 | 0x2000 | OTA 序列 |
| phy_init | data/phy | 0xf000 | 0x1000 | PHY 校准 |
| ota_0 / ota_1 | app | 0x20000 / 0x410000 | **0x3F0000**（3.875MiB）各 | 双槽等大；由 0x3f0000 扩至 0x420000（偏差⑤定稿），20261025_wake-model 因 assets 扩容压缩至 0x3F0000（ota_0 结束 0x410000 恰 64KiB 对齐、无空洞；当前 app 实测 ≈2.31MiB，单槽余量 ≈1.57MiB；历史峰值 3.58MiB 下仍余 ≈0.3MiB） |
| assets | data/littlefs | **0x800000** | **0x800000**（8MiB，与 board_qemu 同几何） | 挂载 `/assets`；**与 board_qemu/1.75C 同名**以共享 framework::storage 挂载标签；工程根 assets 镜像链（`esptool_py_flash_to_partition(flash assets …)` + 由分区表推导几何的 mkstorageimg）据本行 offset/size 生成镜像（B-4 补录）；20261025_wake-model 扩容 +384KiB 以容纳本地唤醒模型 `wake_word`（`specs/specs/wake/` REQ-23） |

**变更记录**
- 20261020_board-moe 迁移登记（旧 design §5 + 偏差⑤实测值）；assets 镜像链联动为迁移对齐补录。
- 20261025_wake-model：ota_0/ota_1 0x420000→0x3F0000、assets 0x860000/0x7A0000→0x800000/0x800000（REQ-17/AC-21；表末端仍对齐 0x1000000=16MB；设计初值 0x418000/0x7B0000@0x850000 经构建实测三轮修正——app 分区 64KiB 对齐 + littlefs 4KiB block 元数据开销）。

## 5. 工程级联动配置契约（构建系统，非本板私有；本板依赖其生效）

- **按板 sdkconfig 隔离**（AC-14 承载）：工程根 `CMakeLists.txt` 对非 qemu 板 `set(SDKCONFIG sdkconfig_<BOARD>)`——IDF「已有 sdkconfig 值优先于 defaults」合并规则的对策（切板压不住旧值缺陷，偏差③修切后升格为常驻契约）；qemu 沿用工程根 `sdkconfig` 既有约定。本板生效产物=`sdkconfig_moe`（实测含本板分区表路径/16MB/OCT，§3/§4 判据锚点）。
- **主 `sdkconfig.defaults` 固化 4 项板无关必需开关**（AC-14 承载）：`CONFIG_FREERTOS_USE_TRACE_FACILITY` / `CONFIG_FREERTOS_USE_STATS_FORMATTING_FUNCTIONS`（数字人 cpu_stats 链接必需）/ `CONFIG_LV_COLOR_DEPTH_32`（字形光栅化与 32bpp 帧缓冲同口径）/ `CONFIG_SPIRAM_IGNORE_NOTFOUND`（PSRAM 未探测不中止，同原始工程策略）。
- **选板单一决定点**：工程根 `set(BOARD "qemu")`（注释含 `moe` 取值说明）+ `XIAOZHI_BOARD` 环境变量覆盖；`COMPONENTS` 过滤只纳入选中板；板级默认值「存在才合并」。
- **main REPL 条件化**（AC-10 承载）：main 构建脚本两段自探测（环境变量→工程根 `set(BOARD "…")` 字面量）→ 仅 qemu 时纳入 REPL 源、链接 board_qemu、定义 `XIAOZHI_BOARD_QEMU_REPL`；main 四文件宏守卫。接口面细节归 `embedded2-api.md` §与 main 的接口面。

**变更记录**
- 20261020_board-moe 迁移登记（旧 design 偏差②③④升格为常驻契约 + 结构图注记）。

## 6. 托管组件依赖（`components/board_moe/idf_component.yml`）

| 组件 | 版本约束 | 用途 | 纪律 |
| --- | --- | --- | --- |
| `espressif/esp_codec_dev` | ^1.5.11 | ES8311/ES7210 codec 控制面（与原始硬件测试工程同源验证版本） | 声明随板组件走——未选中本板不参与解析，qemu/1.75C 拿不到该依赖（REQ-19 板级内容随板口径） |
| `espressif/led_strip` | ~3.0.2 | WS2812 RMT 驱动（D10 灯具颜色下发，与原始工程同版；20261106_split-device-settings 批 B3） | 声明随板组件走——未选中本板不参与解析，qemu/1.75C 拿不到该依赖（REQ-19 板级内容随板口径） |

**变更记录**
- 20261020_board-moe 迁移登记（旧 design §4 选型 + tasks T3）。

## 7. 迁移与回滚

- 无库表/NVS 结构迁移。本板一切变更随固件重编译生效；「回滚」= 切回其它板（改选板变量即可，配置文件按板隔离互不污染）或回退本板组件与联动点代码。分区表变更须同步 §4 与 assets 镜像链几何推导（禁止写死常量口径由工程根构建逻辑承载）。
- 20261106_split-device-settings 批 B3（跨组件归属 ambient-light）：§硬件契约表 RGB 行升格为已接入（GPIO43 RMT、GRB、`BOARD_RGB_LED_COUNT=1` 可配）+ 依赖表新增 `espressif/led_strip ~3.0.2`；`RgbLedDevice` 只执行不决策（颜色仲裁在应用侧，DEC-5），Init 失败降级不阻断（AC-5②③）。
