# 接口设计：xiaozhi-esp32-embedded2 子工程 · board-waveshare-amoled-175c 组件（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

- 契约来源：本文件即 embedded2 侧**板级实现契约与 framework 接口面**的定义处（其余子工程文档只引用；硬件参数口径看 `data-model.md`）。
- 落点：`xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c/`（声明集中于 `include/waveshare_devices.h` + `include/config.h`，实现按设备一 `.cc`：`waveshare_amoled_175c_board.cc` 聚合 / `waveshare_display.cc` / `waveshare_codec.cc` / `waveshare_pmu.cc` / `waveshare_touch.cc` / `waveshare_network.cc` / `waveshare_wake.cc`——framework REQ-23）。
- 分层：对框架的**覆写面**见 §1；跨接口流程见 §2；框架/上层**消费本板**的接口面见 §3；内部边界见 §4；偏差与对齐记录见 §5。

## 1. 板级对 framework 的实现契约（覆写 `framework::` 设备抽象）

### `WaveshareAmoled175cBoard`（D0 聚合，覆写 `framework::Board`）  [覆盖 AC-10, AC-12]  [稳定性：契约不变]
- `Init()`：固定顺序 `pmu_.Init() → display_.Init() → codec_.Init() → touch_.Init() → network_.Init() → wake_.Init()`——**PMU 先于显示为硬契约**（电源轨未开时 QSPI 初始化"成功但黑屏"，无回读 ACK）。
- `Poll()`：`pmu → touch → network → display → codec → wake`（事件源优先）。
- `GetDisplay/GetCodec/GetPmu/GetTouch/GetNetwork/GetWake()`：返回成员指针（借出不持有语义归框架）。
- `OnButtonEvent(gpio, long_press)` → `ButtonEventToEvent` keymap → protected `EmitInput(Board::EventId)`：BOOT 单击=`kVoiceListening` / BOOT 长按=`kFactoryReset` / PWR 短按=`kScreenToggle` / PWR 长按=`kSkip`；板级不感知状态（framework REQ-31）。
- `FRAMEWORK_DECLARE_BOARD(...)` 导出唯一 `framework::CreateBoard()` 强定义（链接期选板硬校验，`nm` 判据见 quickstart §2）。

### `WifiNetworkDevice`（D6，覆写 `framework::NetworkDevice`）  [覆盖 AC-1~6, AC-13]  [稳定性：契约不变]
- `Init()`：幂等三段——栈底座（netif/事件循环/`esp_wifi_init`）+ STA/IP 事件注册 + **STA netif 预创建**（须先于首次 `esp_wifi_start`，否则"先热点后 netif"竞态致收包跳 0 崩溃，InstrFetchProhibited 现场注释）→ `TryStartSta()`；重入（`wifi_inited_`）只走 `TryStartSta()`。
- `TryStartSta()`（私有统一入口，Init/重入/ConnectWifi 共用）：`RequiresProvisioning()` 守卫 → 凭据读空守卫 → **`up_` 短路重播 `EmitNetworkUp`**（不重复 connect、不武装看门狗，C26①）→ 模式（`ap_up_?APSTA:STA`）→ `esp_wifi_set_config(WIFI_IF_STA)`（`threshold.authmode=WIFI_AUTH_OPEN`）→ `sta_configured_=true` → 条件 start → `StartConnectTimeout()` → `esp_wifi_connect()`。
- `WifiEventHandler`（static）：`IP_EVENT_STA_GOT_IP` ⇒ `up_=true`+`StopConnectTimeout()`+`EmitNetworkUp()`；`WIFI_EVENT_STA_START` ⇒ 空（连接统一由 TryStartSta 发起，防 "sta is connecting" 冗余）；`WIFI_EVENT_STA_DISCONNECTED` ⇒ `up_=false` + `last_error_` 文案 + `EmitNetworkDown(NetworkDownInfo{wifi_reason,kind})`（**不重连、不投失败事件**——上移框架，§5 偏差⑤）。
- 配网协同覆写：`SupportsProvisioning()=true`；`StartConfigAp()`（幂等；恒 APSTA；开放热点；不等 AP_START 即返回）/`StopConfigAp()`（幂等；已配网⇒切 STA 且**仅 `!up_` 才重连**（round 8 回归：保健康连接与 OTA 握手），未配网⇒`esp_wifi_stop`+NULL 模式+`wifi_started_=false`；netif/SSID 保留复用）/`GetApSsid`/`GetApWebUrl()`（AP netif 网关 IP，网络字节序经 `IP2STR`，取不到回落 `http://192.168.4.1`）/`ScanWifiAps(out)`（阻塞扫描回填 `framework::WifiApInfo`；栈未启动返回 `ESP_ERR_INVALID_STATE` 供页面降级手动输入）/`ConnectWifi()`（凭据守卫后走 `TryStartSta`）/`GetLastConnectError()`。
- 看门狗：`ConnectTimeoutHandler`——到期 `IsUp()` 则**静默自清**（C26② 防误杀健康链路），否则 `last_error_="连接超时"` + `EmitNetworkDown({kind=kTimeout})`。
- 传输供给：`GetNetworkInterface()` 覆写返回成员 `EspNetwork&`（esp-ml307）——OTA/WS 经框架取用（此前基类默认 `nullptr` 曾致 WiFi 板跳过 OTA，补录契约）。

### `Co5300DisplayDevice`（D4，覆写 `framework::DisplayDevice`）  [覆盖 AC-9, AC-14]
- `Init()`：SPI2 QSPI 总线（data0..3/mosi 双套字段同赋防 GPIO0 冲突、octal 线置 NC）→ panel_io（40MHz、cmd32/param8）→ `esp_lcd_new_panel_co5300`（vendor 序列、gap(6,0)）→ 帧缓冲 `heap_caps_aligned_alloc(32, ceil32(w*h*2), PSRAM)` → `Clear()` 铺底。**遗留 TEMP DEBUG 红块段**（§5 偏差⑧，tasks T13）。
- 绘制面：`Clear/DrawText/DrawTextCentered/DrawTextCenteredAt`（矢量字体 `SetFontSize(40)` 经 framework display_font，RGB565 alpha 混合）；`BlitStrip`（clock-theme EAF 条带直拷帧缓冲）；`Refresh()/FlushFrame()`（逐行：PSRAM→内部 SRAM 行缓冲→`esp_lcd_panel_draw_bitmap(0,y,w,y+1)`）；`SetBacklight(bool)`→面板 0x51 亮度命令；`Render(view_id)` 空覆写（数字人/主题渲染由引擎经 Blit/Flush 通道出图）。

### `Axp2101PmuDevice`（D3，覆写 `framework::PmuDevice`）  [覆盖 AC-12]
- `Init()`：I2C 总线 + 0x34 从设备 + 电源轨寄存器序列（data-model §6）。`Poll()` **空**、`IsCharging/GetSoc` 返回固定成员值——**充电/SOC 检测未落地**（如实标注，§5 偏差⑩）。
### `Cst9217TouchDevice`（D1）/ `Es8311CodecDevice`（D5）/ `WaveshareWakeDevice`（D11）
- 触摸/音频：`Init` 返回 ESP_OK 的**占位降级**（引脚/地址常量已备，驱动未接入；codec 静音为属性写入、不产事件）。唤醒：specs/wake 一期设计内降级（`IsAvailable()=false`、启停空操作、永不 `EmitWakeWord`；二期在本组件内接入）。 [现状登记，无 AC——DEC-3]

## 2. 跨接口流程（板级内部）

- 配网↔联网模式机：`StartConfigAp`（APSTA 恒用，STA_START 由 `sta_configured_` 守卫无凭据不连）↔ `StopConfigAp`（三分支回落）；`wifi_started_` AP/STA 共用防重复 start。
- 失败闭环（跨组件）：板级 `EmitNetworkDown(info)` → 框架配网服务订阅：`kind` 确定性/计数≥5 ⇒ Post `kNetworkConnectFailed`（留配网、页面红条）；可重试 ⇒ `sta_retry_count_++` 后 `net->ConnectWifi()`；板级 `GetLastConnectError()` 供页面文案。重连节奏=即发+30s 看门狗（无递增退避，§5 偏差⑤注）。
- 判据真源：以上框架侧行为断言归 wifi-provisioning 组件 specify/quickstart.md，本文件只声明板级参与面。

## 3. 上层/框架消费本板的接口面（对外可见事实）

| 消费方 | 入口 | 契约注记 |
| --- | --- | --- |
| 框架配网服务 | `SupportsProvisioning/StartConfigAp/StopConfigAp/ScanWifiAps/ConnectWifi/GetLastConnectError` | wifi-provisioning REQ-2/13~17 的板级实现 |
| 框架网络轴/OTA | `IsUp`/链路事件/`GetNetworkInterface()` | ota 组件经 `Board::GetNetwork()->GetNetworkInterface()` 取 `::NetworkInterface*`（本板已可用，websocket2 REQ-1/18 联动） |
| 主题/数字人渲染 | `BlitStrip/FlushFrame/DrawTextCenteredAt/Render` | clock-theme REQ-14 / framework REQ-32 输出通道 |
| 状态机熄屏 | `SetBacklight` | 语义事件方向判定在主工程（REQ-31） |
| 应用入口 | `framework::CreateBoard()`（本板强定义） | 链接期唯一性由选板保证（AC-10） |

## 4. 内部模块边界说明（非对外契约）

- 匿名命名空间自由函数：`MapDisconnectReason`/`MapToFailureKind`/`ReadNvsStr`——变更不触发跨子工程评审；分类映射表真源在 `data-model.md` §5.1。
- 板级私有成员（`sta_netif_`/`ap_netif_`/`up_`/`ap_up_`/`wifi_inited_`/`wifi_started_`/`sta_configured_`/`last_error_`/`connect_timer_`/`network_`）定义于 `include/waveshare_devices.h`——对外不可见。

## 5. 偏差与对齐记录

- **偏差①（2026-09-18，实现细节）**：`wifi_started_` AP/STA 共用；APSTA 共存；`kStaMaxRetry=5` 固定计数、**未落指数退避定时**；`threshold.authmode=OPEN`；凭据经 `Storage::nvs().GetStr`+Provision 键。
- **偏差②（2026-09-19，缺陷批）**：帧缓冲改 32 对齐 + `Refresh` 逐行；镜像块数 256→2048 对齐 8M 分区；分区名当时由 `assets`→`storage`。
- **偏差③（2026-09-19，契约翻转，推翻②后半）**：分区/挂载/烧写链/工具注释/文档统一回 `assets`/`/assets`（用户决策）；`BLOCK_COUNT` 仍 2048。
- **偏差④（2026-09 配网轮）**：STA netif 预创建（修收包跳 0）；恒 APSTA（扫描依赖）；`sta_configured_` 守卫；`GetApWebUrl` 网关取值+回落；round 8 `StopConfigAp` 保健康连接。
- **偏差⑤（2026-09-20，wifi-provisioning REQ-20/21 职责上移）**：板级删除 `kStaMaxRetry`/`retry_count_`/`EmitNetworkConnectFailed` 直投与旧三个未声明 reason 符号（`WIFI_REASON_CONNECTION_TIMEOUT`/`ASSOC_EXPIRE`/`NOT_AUTHED`——曾致旧 tasks V-2 构建阻断，现用码全集已在 IDF v6.0.2 核实）；改为断开带 `NetworkDownInfo` 投影 + 30s 看门狗投 kTimeout。旧 AC-3/AC-4 板级直投口径随之废止（spec 已按修订口径承载）。
- **偏差⑥（2026-09-21，C26 竞态修复）**：`TryStartSta` `up_` 短路重播；看门狗到期 `IsUp()` 自清。
- **偏差⑦（镜像工具演进）**：`tools/mkstorageimg/` → `main/assets/mkstorageimg/`；写死 `BLOCK_COUNT` → `--size` 参数推导（构建期从分区表取值，禁常量）；QEMU 分区扩容 0x9E0000（digital-human V20）——"双板同名 + 镜像=分区尺寸"契约不变。
- **偏差⑧（显示演进）**：逐行送显升级内部 SRAM 行缓冲中转（PSRAM 直读 DMA 不稳）；8x8 点阵移除、字体矢量化且加载上移应用层（font-render REQ-11/12）；`BlitStrip/FlushFrame/DrawTextCenteredAt/Render` 通道新增（clock-theme REQ-14）。**未清残留：Init 内 TEMP DEBUG 红块**（tasks T13）。
- **偏差⑨（选板配置演进，20261020 对齐登记）**：旧 UT-2「备份删 sdkconfig」有效判定被 **sdkconfig 按板隔离**（非 qemu 板用 `sdkconfig_<BOARD>`，board-moe 复核引入）+ reconfigure 防假绿口径取代；本板 sdkconfig 隔离文件待首建生成。
- **偏差⑩（未落地如实登记）**：PMU 充电/SOC 检测、CST9217 触摸驱动、ES8311/ES7210 音频驱动、唤醒二期、REQ-4「间隔递增退避」（系统级重连节奏现状即发+看门狗）——均保留标注，不判 PASS（DEC-3/DEC-1）。

## 6. 20261025_touch-wake 增量契约（REQ-10 / F-8 / AC-15 · CST9217 触摸接入）

- **`waveshare_pmu.cc`**：`Axp2101PmuDevice` 增成员 `i2c_master_bus_handle_t i2c_bus_`（Init 创建总线后保存）与取用点 `i2c_master_bus_handle_t I2cBus() const`——触摸共享同一 I2C 主总线（SDA15/SCL14，板级内共享，不改依赖方向；PMU Init 先于 touch Init，装配次序既有契约不变）。
- **`waveshare_touch.cc`**：`Cst9217TouchDevice` 由占位升格真实驱动（组件 `waveshare/esp_lcd_touch_cst9217 ^1.0.3`，与参考工程同源）：
  - `esp_err_t Init()`：`I2cBus()` 为空 → 告警降级（`usable_=false`、任务不创建、无投递）；否则 `esp_lcd_new_panel_io_i2c(bus, ESP_LCD_TOUCH_IO_I2C_CST9217_CONFIG()（从机地址 0x5A 内置宏），scl_speed_hz=400k)` + `esp_lcd_touch_new_i2c_cst9217(io, &cfg, &touch_)`——`x_max/y_max = BOARD_DISPLAY_WIDTH/HEIGHT - 1`、`rst_gpio_num = BOARD_PIN_TOUCH_RST(2)`、`int_gpio_num = BOARD_PIN_TOUCH_INT(11)`、`levels.reset/interrupt = 0`、`flags.swap_xy/mirror_x/mirror_y = BOARD_TOUCH_SWAP_XY/MIRROR_X/MIRROR_Y`（参考工程 1.75 板实机验证同值）。
  - **自持任务 20ms 轮询**（参考工程 AlarmTouchSwipeTask 同款）：`esp_lcd_touch_read_data` + `esp_lcd_touch_get_coordinates`；**按压沿判定**（无触→有触 = 一次点击，释放后再武装防连发）→ 经 `RegisterClick()` 做**三击判定**（相邻点击间隔须 < `kTripleClickWindowUs` 窗口，否则计数重置；累计 3 次才调用 `on_click_` 广播 `kVoiceListening`；单点/双击不触发，防误碰，20261025_touch-triple）。
  - 新增成员 `uint8_t click_count_` / `int64_t last_click_us_` + `static constexpr kTripleClickWindowUs` + 私有 `void RegisterClick()`。
  - `void SetOnClick(std::function<void()>)`：板级注入归一出口；`void Poll()` 空实现（与自持任务并存，保聚合结构）；`bool ReadTouch(int*,int*)` 真实实现（读数据取第一触点，驱动创建失败恒 false）。
- **`waveshare_amoled_175c_board.cc`**：Init 中 `touch_.SetOnClick([this]{ EmitInput(Board::kVoiceListening); });` 置于 `touch_.Init()` 之前；装配次序不变（PMU→显示→音频→触摸→网络→唤醒）。
- **依赖声明**：`idf_component.yml` 增 `waveshare/esp_lcd_touch_cst9217: ^1.0.3`；`CMakeLists.txt` REQUIRES 增 `esp_lcd_touch`、`esp_lcd_touch_cst9217`。
- **唤醒语义**：点击屏幕 → `kVoiceListening`（与 BOOT 单击同向，用户裁定 20261025_touch-wake）；状态相关方向归主工程状态机既有迁移规则，本板与 main 均不新增事件/状态。
