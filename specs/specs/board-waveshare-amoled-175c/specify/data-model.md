# 数据模型：board-waveshare-amoled-175c 组件（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本组件**无数据库表、无 NVS 写入**（凭据键归 framework 配网域、本板只读；`assets` 分区挂载实现归 framework storage）。本文承载：选板配置链路、板级硬件常量契约（引脚/参数）、板级构建默认值、分区表与 littlefs 镜像契约、事件/结构契约与失败分类映射。

## 1. 选板配置链路（工程根，F-1/AC-10 契约面）

| 项 | 值/机制 | 说明 |
| --- | --- | --- |
| 选板变量 | 工程根 `CMakeLists.txt` 的 `set(BOARD "qemu")`（现状默认 QEMU）；`XIAOZHI_BOARD` 环境变量临时覆盖（不落盘、不进 cache） | 本板取值 `waveshare_amoled_175c`；有效候选 `qemu,waveshare_amoled_175c,moe` |
| 组件纳入 | `set(COMPONENTS "main;framework;board_${BOARD}")` | 未选中板不编译、其 Kconfig 不加载 |
| 默认值合并 | `SDKCONFIG_DEFAULTS = sdkconfig.defaults` +（存在才追加）`components/board_${BOARD}/sdkconfig.defaults` | 后者覆盖前者；本板文件存在 |
| sdkconfig 隔离 | **非 qemu 板各用 `sdkconfig_<BOARD>`**（本板即 `sdkconfig_waveshare_amoled_175c`；qemu 沿用工程根 `sdkconfig`） | 板级隔离机制系 specs/board-moe 复核引入（迁移进行中，注记）——旧「备份删 sdkconfig」有效判定口径**作废**，见 embedded2-api 偏差⑨；本板隔离文件现状未生成（首建时由构建生成） |

**变更记录**
- 20261020_board-waveshare-amoled-175c 迁移登记（选板机制 framework REQ-19 落点补录 + board-moe 复核带来的 sdkconfig 隔离现状）

## 2. 板级硬件常量契约（`include/config.h`，写死、非 Kconfig）

| 组 | 常量（名 ⇒ 值） |
| --- | --- |
| 板身份 | `BOARD_TYPE_NAME` ⇒ `"waveshare-esp32-s3-touch-amoled-1.75c"` |
| 显示 | `BOARD_DISPLAY_WIDTH/HEIGHT` ⇒ 466/466；`BPP` ⇒ 16；镜像/偏移/交换 ⇒ 0 |
| LCD 引脚 | CS=12 PCLK=38 DATA0..3=4/5/6/7 RST=1；`BOARD_BACKLIGHT_VIA_PANEL` ⇒ 1（背光走面板 0x51 命令、无独立 GPIO） |
| 触摸 | RST=2 INT=11；SWAP_XY=0 MIRROR_X/Y=1（驱动未接入，常量已备） |
| 音频 | 输入/输出采样率 16000；输入参考通道=1（回声消除）；I2S MCLK=16 WS=45 BCLK=9 DIN=10 DOUT=8 PA=46；I2C 地址 ES8311=0x18 / ES7210=0x40（驱动未接入） |
| I2C 总线 | SDA=15 SCL=14；AXP2101=0x34；TCA9554=0x20（IO 扩展常量已备、未使用） |
| 按键 | BOOT=0；PWR=3 |

- 红线：以上为本板**唯一**硬件参数载体；主工程 sdkconfig/Kconfig 不得出现任何板级参数符号（framework REQ-19 联动）。

**变更记录**
- 20261020_board-waveshare-amoled-175c 迁移登记（F-1 补录承载；来源为参考工程 xiaozhi-esp32-embedded 同板 config.h）

## 3. 板级构建默认值（`sdkconfig.defaults`）

| 配置项 | 值 | 备注 |
| --- | --- | --- |
| `CONFIG_ESPTOOLPY_FLASHSIZE_16MB` / `="16MB"` | 16MB | **该板实配 32MB，注释明示"测试临时按 16MB"**（硬件能力未全量启用，已知有意配置，spec F-1 注记） |
| `CONFIG_PARTITION_TABLE_CUSTOM` + `..._FILENAME` / `CONFIG_PARTITION_TABLE_FILENAME` | 指向本板 `partitions.csv` | 双键同写 |
| `CONFIG_SPIRAM=y` / `MODE_OCT=y` / `SPEED_80M=y` / `CLK_IO=30` / `CS_IO=26` | OPI PSRAM 80MHz | 不配 OCT 则 `mspi_init` 报 wrong PSRAM line mode 并 abort（注释载因果） |

**变更记录**
- 20261020_board-waveshare-amoled-175c 迁移登记；文件曾整删致分区表溢出（假绿根因）后恢复——历史教训留档旧 design，现文件即修复态

## 4. 分区表与 littlefs 镜像契约（F-5/AC-8）

### 4.1 `partitions.csv`（本板）

| 分区 | 类型 | 偏移 | 尺寸 |
| --- | --- | --- | --- |
| nvs | data,nvs | 0x9000 | 0x4000 |
| otadata | data,ota | 0xd000 | 0x2000 |
| phy_init | data,phy | 0xf000 | 0x1000 |
| ota_0 / ota_1 | app | 0x20000 / 其后 | 各 0x3f0000 |
| **assets** | data,littlefs | **0x800000** | **8M（=8388608 字节 ⇒ 等效 2048 块×4096）** |

- 契约：littlefs 分区**名 = `assets`、挂载 = `/assets`**（上游约定回退，2026-09-19 契约翻转轮定稿；`storage`/`/storage` 中间态作废，历史见 requirement.md 分节）。
- 联动：`board_qemu/partitions.csv` 同名 `assets`（尺寸独立演进：QEMU 现 0x9E0000，digital-human V20 波及，与"同名"契约无关）；框架 `storage.cc` 标签/base path = `assets`/`/assets`（判据归 framework）。

### 4.2 镜像生成与烧写链

- 生成器：`main/assets/mkstorageimg/mkstorageimg.c`（旧路径 `tools/mkstorageimg/` **已迁移**，embedded2-api 偏差⑦）——几何**禁写死常量**：`--size <bytes>` 必填、`block_count = size / 4096`（旧 AC-8「BLOCK_COUNT 写死 2048」判据据此重述）。
- 构建接线（工程根 CMakeLists）：`partition_table_get_partition_info(... "--partition-name assets" "offset"/"size")` 推导 ⇒ `add_custom_target(assets_img ...)` 产出 `build/assets.bin` ⇒ `esptool_py_flash_to_partition(flash assets ...)` 进 flash_args；`gen_qemu_flash.sh` 同指 `assets.bin`。
- 判定：镜像字节数 == 选中板 assets 分区尺寸（构建轮产物断言，本迁移轮未复跑）。

**变更记录**
- 20261020_board-waveshare-amoled-175c 迁移登记（原 REQ-8 + 契约翻转轮 + 工具演进/参数化现状对齐）

## 5. 事件与结构契约（板级 ⇄ 框架，F-2/F-3/F-4）

| 契约 | 内容 | 消费/判定归属 |
| --- | --- | --- |
| 链路就绪 | 设备投 `kNetworkUp`（无载荷），置内部在线标记 | framework 网络轴（framework/wifi-provisioning 判据） |
| 链路断开 | 设备投 `kNetworkDown` + 载荷 `NetworkDownInfo{wifi_reason(原始码), kind(分类)}`（事件 ID 不变、载荷扩展=REQ-21） | 框架配网服务分类判定 |
| 连接失败 | `kNetworkConnectFailed` **由框架配网服务补投**（板级不直投，AC-3 对齐修订） | wifi-provisioning AC-20/26/27 |
| 失败文案 | 设备实现读取入口返回 reason 映射中文文案（`MapDisconnectReason`） | 配网页呈现（wifi-provisioning） |
| 有限重连 | 框架计数 `kStaMaxRetry=5`、经设备连接触发入口重连（板级残留扫描须为空） | wifi-provisioning REQ-20（UT-12 其口径） |
| 凭据读取 | 只读 `framework::Provision::kWifiSsidKey/kWifiPassKey` 经统一存储 NVS 后端；本板不写、不新增键 | framework Provision |
| 传输接口供给 | 设备覆写网络接口取用点返回 `EspNetwork`（esp-ml307）实例地址，OTA/WS 在本板可用的前提 | websocket2/ota 组件契约（补录，AC-13 联动） |
| 板级输入 | 键码映射 → protected 输入投递语义事件：BOOT 单击=唤起聆听 / BOOT 长按=恢复出厂 / PWR 短按=熄屏亮屏 / PWR 长按=跳过（framework REQ-31 落点） | framework/主工程状态机 |

### 5.1 断开原因分类映射（板级 `MapToFailureKind`/`MapDisconnectReason` 现状表）

| reason 码 | kind 分类 | 文案 |
| --- | --- | --- |
| AUTH_FAIL(201)/4WAY_HANDSHAKE_TIMEOUT(15) | kPassword（确定性） | 密码错误 |
| NO_AP_FOUND | kNoAp（确定性） | 找不到该 WiFi |
| CONNECTION_FAIL(205)/ASSOC_FAIL(203)/HANDSHAKE_TIMEOUT(204)/AUTH_EXPIRE(2)/ASSOC_NOT_AUTHED(9) | kAuth（确定性） | 连接超时/认证失败 |
| BEACON_TIMEOUT(200) | kTemporary | 信号丢失 |
| 其余 | kUnknown | 连接失败 |
| （连接总超时看门狗） | kTimeout（无 reason 码） | 连接超时 |

- 全部 reason 符号已在 IDF v6.0.2 头文件核实存在（旧轮三个未声明符号致构建阻断，现用码全集有效——embedded2-api 偏差⑤配套修复）。

**变更记录**
- 20261020_board-waveshare-amoled-175c 迁移登记（原字段契约节 + REQ-20/21 上移后的职责口径对齐 + EspNetwork/输入语义两行补录）

## 6. 显示/电源硬件契约（F-6/F-7）

- 帧缓冲：466×466×2 ≈ 434KB，PSRAM、32 字节对齐（`heap_caps_aligned_alloc(32,...)`，尺寸向上取整 32 记录）；送显逐行、经内部 SRAM 行缓冲中转（内部 SRAM 免 cache 同步）。
- 面板：CO5300 QSPI（`esp_lcd_co5300`，`use_qspi_interface=1`）、pclk 40MHz、cmd 32bit/param 8bit、gap(6,0)、厂商初始化序列 `kVendorInit`（照搬参考工程，含 0x51 亮度 0xFF）。
- 背光：面板 0x51 命令写亮度（熄屏=0x00/亮=0xFF），无 GPIO。
- PMU：AXP2101 I2C（0x34，400kHz）——关键寄存器序列（0x22/0x27 关机源与长按 4s；0x80/0x90/0x91 关全轨后 0x82 DC1=3.3V、0x92 ALDO1=3.3V 再 0x90=0x01 使能；0x64/0x61/0x62/0x63 充放电参数）；**初始化顺序硬契约：PMU 先于显示**。
- 热点：`Xiaozhi-<MAC 后两字节大写十六进制>`（读 MAC 失败回落 `Xiaozhi-AB`）、channel 1、max_conn 4、开放热点；默认网关 URL `http://192.168.4.1` 兜底。
- 定时器/常量：连接总超时 `kStaConnectTimeoutMs=30000`；AP_STA 模式切换见 embedded2-api §2。

**变更记录**
- 20261020_board-waveshare-amoled-175c 迁移登记（原 C9 + 参考实现同源现状）

## 7. 迁移与回滚

- N/A：本组件无数据库/NVS 结构迁移；分区契约（assets）变更须双板+框架+烧写链同步（历史翻转轮即为此例）。回滚=回退板组件代码与本板配置文件，随固件重编译生效。
