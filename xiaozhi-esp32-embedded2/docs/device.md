# docs/device.md — 设备与板级抽象机制

> 配套 `AGENTS.md`「设备」分文档。本文只讲**机制**：`Device` 抽象、`Board` 根设备、事件归属纪律、`CreateBoard()` 的弱兜底/强定义链接语义、板级无关性。**具体板级实现（引脚、驱动）不在此范围**，见 `docs/board-dev.md`。

## 1. 抽象设备基类 `Device`（REQ-3 / REQ-15 / REQ-31）

`components/framework/device/device_base.h`：

```cpp
class Device {
public:
    virtual esp_err_t Init() = 0;             // A1 BOOTING 阶段由 Board 依次调用
    virtual void Poll() = 0;                  // 周期轮询 / 中断回调入口
    virtual void OnEvent(esp_event_base_t, int32_t, const void*); // 可选，默认空
    virtual esp_event_base_t Base() const { return nullptr; }     // 产事件设备覆写为对应 base
protected:
    template <typename T> esp_err_t Emit(int32_t id, const T& payload); // 经全局唯一总线投递
    esp_err_t Emit(int32_t id);                                        // 无载荷重载
};
```

要点：

- 设备层**不依赖任何状态类型**——框架内不存在状态枚举 / 设备上下文 / 状态机（REQ-15①）。设备只管硬件。
- 设备的事件**只表达硬件事实**（「充电器插入」「链路断开」「姿态抖动」…），由设备自己产生（框架不对外暴露「让外部构造设备事件」的工厂，REQ-10）。
- 设备经 `EventBus::Instance()` 直接投递（全局单例，不再需要装配阶段注入总线出口，REQ-30）。
- 不产事件的设备（显示 / 灯 / 相机 / 编解码 …）`Base()` 返回 `nullptr`，`Emit` 直接 `ESP_FAIL`，不得投递。

## 2. 事件归属纪律（REQ-15 / REQ-31）

| 来源 | 事件语义 | base |
| --- | --- | --- |
| 子设备（D1–D10） | **硬件事实**（充电器插入、链路断开、电量上报、姿态抖动…） | 各自 `Base()`（如 `kPmuEventBase`/`kNetworkEventBase`） |
| `Board`（D0，根设备） | 板级输入归一后的**语义事件**（唤起 / 熄屏 / 关机 / 恢复出厂）+ 设备级故障 | `kBoardEventBase`（`Board::EventId`） |
| 应用服务模块 | OTA / 配网 / 云端会话 / 音乐 / 睡觉 … **应用语义** | `kAppEventBase`（主工程定义，不进框架） |

三句纪律：

1. 子设备只报硬件事实；设备层不感知状态（REQ-15①）。
2. 板级输入在**板内**完成「物理信号 → 语义事件」归一并经受保护的 `Board::EmitInput()` 直接广播（REQ-31②）；**不再有「逻辑键被按下」硬件事实中间层**。板级只看「哪个键 / 哪种手势 / 哪条控制台命令」，不感知状态。
3. 与状态相关的**方向判定**（如「熄屏态下唤起键应亮屏而非进入 AI 聊天」）归主工程状态机（`AppStateMachine::NextState` 读当前主状态判定，REQ-31③）。

## 3. `Board` 根设备（D0）

`components/framework/device/board.h`：

```cpp
class Board : public Device {
public:
    enum EventId {                       // 本设备 base = kBoardEventBase，id 从 0 起
        kFault = 0,                      // 设备级故障（载荷 = FaultInfo{code}）
        kVoiceListening,                 // 唤起聆听（通话键 / 唤醒键）
        kScreenToggle,                   // 熄屏 / 亮屏切换
        kPowerOff,                       // 关机意图（电源键长按）
        kFactoryReset,                   // 恢复出厂意图
    };
    virtual esp_err_t Init() = 0;        // 实例化并依次初始化 D1–D10 子设备
    virtual void Poll() = 0;
    virtual const char* GetBoardType() const { return "unknown"; }
    // 子设备访问器（默认返回 nullptr，板级覆写）：GetTouch/GetImu/GetPmu/GetDisplay/
    //   GetCodec/GetNetwork/GetRtc/GetLed/GetCamera/GetLamp …
protected:
    esp_err_t EmitInput(EventId id);     // 仅供板级实现内部调用（板级输入归一）
    esp_err_t EmitFault(int32_t code);   // 设备级故障上报（Init/Poll 检测外设失效时）
};
```

- `Board` 是设备管理器根：聚合 D1–D10 子设备，依次 `Init()`，并在 `Poll()` 中轮询各子设备。
- 故障上报：`Board::ReportFault(code)` 内部 `EmitFault(code)` → `kBoardEventBase/kFault` → 状态机迁移到 `kFault`。

## 4. 板级工厂：`CreateBoard()` 弱兜底 + 强定义

`components/framework/device/board.cc` 提供**弱符号兜底**：

```cpp
__attribute__((weak)) Board* CreateBoard() { return nullptr; }  // 未选中任何板型时返回 nullptr
```

每个板级组件在 `.cc` 末尾调用 `FRAMEWORK_DECLARE_BOARD`（框架公共头 `device/board_declare.h`）导出**强定义**：

```cpp
// device/board_declare.h
#define FRAMEWORK_DECLARE_BOARD(BOARD_CLASS_NAME)        \
    namespace framework {                                \
    Board* CreateBoard() { return new BOARD_CLASS_NAME(); } \
    }

// 板级 .cc 末尾：
FRAMEWORK_DECLARE_BOARD(framework::QemuBoard);
```

链接语义（REQ-9 / REQ-12）：

- 选中板级组件以 `WHOLE_ARCHIVE` 注册，使强定义无条件进入链接，确定性覆盖 `device/board.cc` 的弱兜底（避免静态库先命中弱定义而把 `CreateBoard()` 静默变成 `nullptr`）。
- 任一时刻仅一份生效实现：`CreateBoard() == nullptr` 表示「无具体板级」，业务层应容忍（`framework::App::Init()` 返回 `ESP_ERR_NOT_FOUND`，但上下文与状态机已装配完成）。

## 5. 框架板级无关性（REQ-12）

- `components/framework/` **不含任何板级代码、板级目录与板型选项**。
- 板级为独立组件 `components/board_<board>/`，由工程根 `CMakeLists.txt` 的 `BOARD` 变量选中（可用 `XIAOZHI_BOARD` 覆盖），选中后经 `FRAMEWORK_DECLARE_BOARD` 提供唯一 `CreateBoard()` 强定义。
- 框架经 `REQUIRES` 把接口依赖（`esp_event` / `nvs_flash` / `littlefs` / `esp_netif`）传递给依赖方（板级组件、应用组件）。

## 6. 设备域抽象清单（D1–D10）

`components/framework/device/` 下声明各抽象设备（头文件，含义由板级适配器实现）：

`camera.h` / `codec.h` / `display.h` / `imu.h` / `lamp.h` / `led.h` / `network.h` / `pmu.h` / `rtc.h` / `touch.h`，外加聚合声明 `devices.h` / `device_manager.h` 与板级公共 API `board_declare.h`、`board.h`、`board.cc`。

> 各抽象设备的事件 id 与载荷结构定义在其对应头内（产生方定义、消费方按 `(base, id)` 取 `PayloadAs<T>`）。

## 7. 显示落屏居中约束（画布业务，关联 REQ-12）

`DisplayDevice` 的 `BlitStrip(x1,y1,x2,y2, rgb565)` 与 `FlushFrameRect(x1,y1,x2,y2)` 坐标语义是**面板像素坐标**（左上原点，x2/y2 为开区间端点）。面板边长由 `BOARD_DISPLAY_WIDTH/HEIGHT` 决定：QEMU / Waveshare 175C 为 **466×466**，moe 为 **360×360**。

应用层凡以**小于面板**的画布（数字人 / 时钟 / 睡眠表盘均固定 **360×360** 画布）经上述原语落屏时，**必须先把画布坐标平移到面板居中位置**，否则画布被画到面板左上角 `(0,0)`，与上一界面残留错位、露出边框。

居中偏移 = `(面板边长 − 画布边长) / 2`（面板更小则取 0，越界由 `BlitStrip` 边界裁剪收敛）。本工程已有两份**同源**实现，新增画布业务须复用同一算法，**不得**直接以 `(0,0)` 写屏：

- 数字人：`dh_stage_rect(panel_w, panel_h, logic_w, logic_h, &x, &y)`（`main/digital_human/include/dh_stage_layout.h`，零依赖纯函数）；
- 时钟：`ViewportOffset(panel, design)`（`main/clock/include/clock_viewport.h`）。

**反例（已修）**：睡眠 `SleepDial::PushDirty` 曾直接以画布 `(0,0)` 写屏（未加居中偏移），QEMU 下睡眠表盘偏到左上、露出数字人「不想开机」舞台右下残留——截图中左上蓝块即睡眠占位底图 `kPlaceholderBg` 画偏、右下露出数字人舞台未被覆盖部分。修复为复用 `dh_stage_rect` 居中（见 `sleep/sleep_dial.cc`）。

> 沉淀：本约束此前未写入文档，导致同范式实现（数字人 / 时钟已有、睡眠漏掉）漂移。新增任何 360×360 画布落屏业务，默认**必须**居中，并复用上述同源函数。
## 8. 弱网（链路质量）口径

> 面向「WiFi **已连上**、但信号不好」这一类现场问题：TCP 收包靠重传兜、响应时延被显著拉长，
> 沿用固定短超时会把它误判成「服务不可达」，表现为请求反复快速失败、设备迟迟进不了可用态。

### 8.1 框架侧口径（板级无关）

`components/framework/device/network_quality.h`（纯逻辑、零 ESP 依赖、可 host 单测）：

| 符号 | 含义 |
| --- | --- |
| `kWeakSignalRssiDbm`（-75） | 弱信号阈值：RSSI 低于此值视为链路质量差 |
| `kRssiUnknown`（0） | RSSI 未知（以太网 / 4G / QEMU 板 / 未连接），**不判弱**、不误放宽 |
| `IsWeakSignal(rssi)` | 弱信号判定（阈值取 ≤，即 -75 判弱） |
| `ResolveRequestTimeoutMs(base, weak, rssi)` | 按信号强度分档选择请求超时：弱信号 → `weak`，其余 → `base` |

RSSI 分档沿用老工程（`xiaozhi-esp32-embedded`）显示口径的 -65 / -75 两档阈值。

### 8.2 设备侧取数：`NetworkDevice::GetRssi()`

`components/framework/device/network.h`：

```cpp
// 当前无线链路信号强度（RSSI，dBm）；默认 kRssiUnknown（0）= 未知 / 不适用。
virtual int GetRssi() const { return framework::kRssiUnknown; }
```

- 板级有 WiFi 时覆写（`esp_wifi_sta_get_ap_info` 读当前关联 AP 的 RSSI），未连接 / 读不到返回 `kRssiUnknown`。
- 直连设备（以太网 / 4G / QEMU 板）零改动，沿用基类默认值。

### 8.3 板级义务：联网期间关闭 WiFi 省电

弱信号下 Modem-sleep 会显著拉高收包时延（唤醒延迟 + 速率回退）。板级在 `esp_wifi_start()` 之后调用
`esp_wifi_set_ps(WIFI_PS_NONE)`（性能模式），对齐老工程 `xiaozhi-esp32-embedded` 的
`PowerSaveLevel::PERFORMANCE` 处置；当前 `board_moe` 与 `board_waveshare_amoled_175c` 均已落地。

### 8.4 应用侧用法

应用层（如 OTA 取址）按当前信号强度分档设置请求超时：弱信号放宽、信号转好后自动收回基础档。

```cpp
const int timeout_ms = framework::ResolveRequestTimeoutMs(base_ms, weak_ms, net->GetRssi());
http->SetTimeout(timeout_ms);
```

