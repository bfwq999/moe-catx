# quickstart.md — board-waveshare-amoled-175c 端到端验证指南（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 各 AC/UT 的执行命令、**选板/构建/烧录**与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令）。所有命令在固件工程 `xiaozhi-esp32-embedded2/` 内执行（工程根 `/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。
>
> **诚实声明（2026-10-20 迁移轮）**：本轮受并行批次禁构建约束，**未执行任何构建/烧录/运行命令**——§2/§5 为现状操作指南（供后续轮/人工执行），本轮验证仅 §3/§4 静态断言（已逐条复跑）；构建级最近证据为 wifi-provisioning 台账 round 15（2026-09-21）双板 EXIT=0（当时默认板即 waveshare），真机级 TP-3/TP-12 历轮均未跑、维持待核。

## 1. 选板（命令唯一落点）

```bash
# 方式一（持久）：改工程根 CMakeLists.txt
#   set(BOARD "qemu")  →  set(BOARD "waveshare_amoled_175c")

# 方式二（临时，推荐验证用，不落盘不进 cache）：
export XIAOZHI_BOARD=waveshare_amoled_175c
```

- 本板生效时 IDF 配置落点为 **`sdkconfig_waveshare_amoled_175c`**（非 qemu 板 sdkconfig 按板隔离，首建自动生成）；未选中板组件与其 `sdkconfig.defaults` 完全不参与构建求值。
- **旧口径作废**：旧 spec 的「备份 `sdkconfig` → 删除 → 重编」有效判定属隔离机制引入前的土办法，现由 sdkconfig 隔离 + 下条 reconfigure 核对取代（embedded2-api 偏差⑨）。

## 2. 构建（UT-2 构建主闸，防假绿口径）

```bash
cd xiaozhi-esp32-embedded2
XIAOZHI_BOARD=waveshare_amoled_175c idf.py reconfigure   # 必须先看输出：BOARD = waveshare_amoled_175c
XIAOZHI_BOARD=waveshare_amoled_175c idf.py build          # 期望退出码 0，产出 build/embedded2.bin
# 选板生效硬校验（工厂唯一强符号）：
xtensa-esp32s3-elf-nm -C build/embedded2.elf | grep CreateBoard   # 期望唯一且 T
# 验后恢复默认板（同样须 reconfigure 确认输出 BOARD = qemu 再 build）：
unset XIAOZHI_BOARD && idf.py reconfigure && idf.py build
```

- 假绿教训（wifi-provisioning round 15 修正，本组件继承）：**只 build 不 reconfigure 可能不切板**——reconfigure 输出的 `BOARD = ...` 行与 `build/config/sdkconfig.h` 板宏为准。
- assets 镜像断言（AC-8 构建级）：构建期 CMake 消息含 `assets partition @ 0x800000 (8388608 bytes)`；产物 `test $(stat -c%s build/assets.bin) -eq 8388608`（本板）。
- 运行级依赖：IDF v6.0.2 环境 + 组件管理器可拉取 `esp_lcd_co5300 ^2.0.3`（离线需已有 managed_components）。

## 3. 结构断言组（静态扫描类 AC 判据命令；符号真源见 embedded2-api.md / data-model.md）

```bash
cd xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c

# AC-1/2/6（UT-1：凭据起连、就绪、守卫）：
grep -nE 'kWifiSsidKey|kWifiPassKey|esp_wifi_set_config\(WIFI_IF_STA|WIFI_MODE_STA|esp_wifi_connect' waveshare_network.cc
grep -nE 'IP_EVENT_STA_GOT_IP' waveshare_network.cc | head -2        # 分支内含 up_ = true 与 EmitNetworkUp（审查）
grep -nE 'RequiresProvisioning|sta_configured_|wifi_inited_|TryStartSta' waveshare_network.cc

# AC-3/4（UT-1 修订口径：板级分类投影 + 框架判定；残留负断言）：
grep -nE 'MapDisconnectReason|MapToFailureKind|EmitNetworkDown\(info\)|GetLastConnectError|kStaConnectTimeoutMs' waveshare_network.cc
grep -rnE 'kStaMaxRetry|retry_count_|EmitNetworkConnectFailed' .      # 须为空（机制上移后板级无残留）
grep -nE 'kNetworkConnectFailed|kStaMaxRetry|ConnectWifi' ../../components/framework/provision/provision_service.cc   # cross-spec 联动

# AC-5（UT-1）：
grep -nE 'StartConfigAp|StopConfigAp|WIFI_MODE_APSTA|WIFI_MODE_NULL|ap_up_|wifi_started_' waveshare_network.cc
# AC-13（UT-6，配网协同落点）：
grep -nE 'ScanWifiAps|ConnectWifi|GetLastConnectError|esp_netif_create_default_wifi_sta|StartConnectTimeout|StopConnectTimeout|replay up' waveshare_network.cc include/waveshare_devices.h

# AC-7（UT-1 红线）：
grep -rIn 'esp_wifi' ../../components/framework | wc -l               # 期望 0

# AC-10（UT-3，选板与板级配置）：
grep -nE 'set\(BOARD|XIAOZHI_BOARD|COMPONENTS "main;framework;board_' ../../CMakeLists.txt
grep -nE 'BOARD_PIN_|BOARD_DISPLAY_|BOARD_TYPE_NAME' include/config.h | head
grep -nE 'FLASHSIZE|PARTITION_TABLE|SPIRAM' sdkconfig.defaults
grep -n 'assets,' partitions.csv ../../components/board_qemu/partitions.csv
grep -nE 'esp_lcd_co5300' idf_component.yml
grep -nE 'SRCS|waveshare_(display|codec|pmu|touch|network|wake)\.cc' CMakeLists.txt   # 每设备一 .cc 结构

# AC-11（UT-4，输入归一）：
grep -nE 'kVoiceListening|kFactoryReset|kScreenToggle|kSkip|EmitInput' waveshare_amoled_175c_board.cc
grep -rnE 'HandleKey|kKeyPressed|LogicalKey' .                        # 须为空（REQ-31 删层负断言）

# AC-12（UT-5，上电时序与电源轨）：
grep -nE 'pmu_|display_' waveshare_amoled_175c_board.cc | head -8     # 审查 Init 内 pmu_.Init() 先于 display_.Init()
grep -nE 'i2c_master_bus_add_device|BOARD_I2C_ADDR_AXP2101|wr\(0x82|wr\(0x92|wr\(0x90' waveshare_pmu.cc
# AC-14/UT-7（显示通道）：
grep -nE 'kVendorInit|use_qspi_interface|BlitStrip|FlushFrame|SetBrightnessImpl|lcd_cmd = 0x51|SetFontSize|DrawTextCenteredAt' waveshare_display.cc
grep -rnE '\.ttf|fonts/' .                                            # 须为空（板级不内置字体路径）

# AC-15（TP-16，触摸 CST9217 接入 / 20261025_touch-wake）：
grep -nE 'I2cBus|i2c_bus_' waveshare_pmu.cc                           # PMU 总线句柄保存与取用点
grep -nE 'ESP_LCD_TOUCH_IO_I2C_CST9217_CONFIG|esp_lcd_touch_new_i2c_cst9217|BOARD_PIN_TOUCH_RST|BOARD_PIN_TOUCH_INT|BOARD_TOUCH_SWAP_XY|BOARD_TOUCH_MIRROR' waveshare_touch.cc
grep -nE 'esp_lcd_touch_read_data|esp_lcd_touch_get_coordinates|SetOnClick|on_click_' waveshare_touch.cc   # 轮询读取 + 按压沿 + 归一出口
grep -nE 'RegisterClick|click_count_|last_click_us_|kTripleClickWindowUs' waveshare_touch.cc   # 三击判定（单点/双击不触发，20261025_touch-triple）
grep -nE 'touch_\.SetOnClick|kVoiceListening|touch_\.Init' waveshare_amoled_175c_board.cc                  # 板级装配与语义归一
grep -nE 'esp_lcd_touch_cst9217' idf_component.yml CMakeLists.txt     # 依赖声明
```

- 判定口径：断言以 grep 命中计数与「须为空」扫描为准；控制流类（守卫分支、初始化顺序、幂等、早退、已连接短路）以代码审查双锚，不接受人工目视关键词。
- **已知残留（登记非违例）**：`waveshare_display.cc` Init 内含 TEMP DEBUG 红块段（grep `TEMP DEBUG` 命中）——tasks 未闭环项 T13，清理前该文件任何改动须复核。

## 4. 存储分区契约断言（AC-8 / UT-9）

```bash
cd xiaozhi-esp32-embedded2
grep -nE '^assets,\s+data,\s+littlefs' components/board_waveshare_amoled_175c/partitions.csv components/board_qemu/partitions.csv   # 双板同名命中
grep -nE 'kStoragePartitionLabel\[\] = "assets"|kStorageBasePath\[\] = "/assets"' components/framework/storage/storage.cc
grep -nE 'partition-name assets|flash assets' CMakeLists.txt
grep -nE 'BLOCK_SIZE\s+4096|--size' main/assets/mkstorageimg/mkstorageimg.c    # 几何由 --size 推导（旧写死 BLOCK_COUNT 判据作废）
# 构建级（§2 执行后）：ls -l build/assets.bin ⇒ 8388608（本板 8M 分区）
```

## 5. 真机运行验证（条件项：TP-3 / TP-12，用户执行人工卡点）

**前置**：1.75C 实物 + USB 烧录口 + 真实 2.4G AP（凭据先经配网写入 NVS）；QEMU **无 WiFi/AMOLED，不可代验**。烧录（AGENTS 未单列真机命令，按 IDF 标准流程）：

```bash
XIAOZHI_BOARD=waveshare_amoled_175c idf.py reconfigure && idf.py build
XIAOZHI_BOARD=waveshare_amoled_175c idf.py -p /dev/ttyACM0 flash monitor   # 端口按实际
```

期望日志序列（联网主线 UT-8）：
```
ws175c.pmu: axp2101 configured: DC1/ALDO1=3.3V, screen power on
ws175c.display: tx buffer ready: 32 rows (29824 bytes, internal SRAM DMA)   ← 送显中转缓冲（Init 期预分配）
ws175c.display: display ready: 466x466 RGB565, fb 0x3xxxxxxxx
ws175c-net: wifi ready (config-ap ssid reserved = Xiaozhi-XXXX, not started)
ws175c-net: sta connecting to "<ssid>"
ws175c-net: sta got ip: ...            →（框架网络轴 up、OTA 取址启动）
断开后：sta disconnected（框架配网服务 reconnect n/5 或即时判失败+文案）
```
期望核对（存储/显示 TP-12，旧 C-4）：无 `partition "assets" could not be found` / `storage init degraded` / `Failed to allocate priv TX buffer` / `send color data failed` / `cache msync skipped (err=258)` / `refresh chunk buffer alloc failed` / `draw_bitmap ... failed`。

> **黑屏排障顺序（20261101 缺陷批沉淀，勿再从硬件/供电方向绕圈）**：
> 1. 先看 `tx buffer ready` 行是否出现（缺 → Init 期预分配失败，应用侧内存不足）；
> 2. 再看有无 `draw_bitmap ... failed` / `cache msync` 错误（无错但黑屏 → 查数据路径而非硬件）；
> 3. 数据路径四要件：送显前 **cache 回写**（PSRAM 在 cache 内，不回写则 DMA 读到陈旧数据全 0）、**分块发送**（单事务 ≤ 32KB）、**中转缓冲 Init 期预分配**、**RGB565 字节序大端上线**（`__builtin_bswap16`）；
> 4. **勿用 QSPI 回读判据**：`esp_lcd_panel_io_spi` 的 `rx_param` 不插 dummy，读回的 `00` 是 dummy，不足以判定"面板无响应"；
> 5. 以上均正常仍黑 → 再查供电/接线/屏模组（此时才轮到硬件）。

> **花屏排障（20261101 二次修复沉淀）**：屏幕点亮但**彩色画面花屏**（文字清晰 + 背景彩噪），白/黑与纯文本钟面不暴露 → 几乎必然是 **RGB565 字节序**：屏侧要大端（高字节在前），本工程全链路为小端 → 送显处须逐像素 `__builtin_bswap16`（对齐 MOE 板 gc9b72 的 20261025 修复；官方实机工程经 `lvgl_port swap_bytes=1` 送达同序）。**注意**：勿因"官方 LVGL 不做交换"而删除该交换——官方在 lvgl_port 层已开 `swap_bytes=1`，此误判曾致本板花屏。

- 不可达判定：无真机/无空闲环境时记 `SKIPPED(env)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**。历轮 UT-8/C-4 均未跑（可选、不阻塞收敛），本轮同。

## 6. 已知环境偏差

- 宿主多板并存：工程根默认 `BOARD=qemu`（本板非默认），一切"本板构建通过"结论必须带 reconfigure 板名输出为证。
- 本板 sdkconfig 隔离文件 `sdkconfig_waveshare_amoled_175c` 现状未生成（首建自动出）；Flash 按 16MB 配置（实配 32MB，测试临时）。
- 真机 QSPI 无回读 ACK：PMU 未先上电时显示初始化"成功但黑屏"——排障先查 PMU 日志行。
- 真机**不能**用面板寄存器回读判断"面板是否响应"：`esp_lcd_panel_io_spi` 的 `rx_param` 不插 dummy 时钟，读回首字节恒为 dummy（曾据此误判"面板无响应"，20261101 已作废该判据并移除对应诊断代码）。
- 送显中转缓冲**必须** `Init()` 期预分配：运行时分配会因应用已占用内部 SRAM 而失败（`refresh chunk buffer alloc failed`，静默无画面）。

## 变更记录

- 20261020_board-waveshare-amoled-175c 迁移新建：命令自旧 `design.md`（TP-1~5 + spec 验证手段口径）迁入，按现状重写选板/构建口径（sdkconfig 隔离 + reconfigure 防假绿），新增 §3.5~3.9 补录断言组与 §4 存储契约现状判据；本轮未跑 §2/§5（禁构建约束如实声明）。
- 20261101_board-waveshare-amoled-175c（显示静默黑屏缺陷批）：§5 增补 `tx buffer ready` 期望日志行与黑屏排障顺序（先数据路径三要件 → 后硬件）；§6 增补"QSPI 回读不可作判据"与"中转缓冲须 Init 期预分配"两条偏差。
