# docs/board-dev.md — 如何新增一块开发板

> 配套 `AGENTS.md`「板级开发」分文档。本文讲**新增板级组件的标准流程**。机制背景见 `docs/device.md`（设备抽象、事件归属、`CreateBoard` 链接语义）与 `docs/event.md`（事件投递）。

## 0. 板级 = 独立组件（REQ-12 / REQ-19）

每个板是 `components/` 下的一个**独立 ESP-IDF 组件**，与 `framework` 平级。框架组件不含任何板级代码/板级目录/板型选项。启用哪块板由工程根 `CMakeLists.txt` 的 `BOARD` 变量决定（可用 `XIAOZHI_BOARD` 环境变量临时覆盖）。

**新增一块板的最小改动**：
1. 新建 `components/board_<x>/`（五件套）；
2. 把工程根 `CMakeLists.txt` 的 `BOARD` 改为 `<x>`（或 `XIAOZHI_BOARD=<x> idf.py build`）。

**框架组件零改动、主工程 sdkconfig 零改动**。

## 1. 板级组件「五件套」

以 `components/board_qemu/` 与 `components/board_waveshare_amoled_175c/` 为参考模板。

### 1.1 `CMakeLists.txt`（无条件注册源 + WHOLE_ARCHIVE）

进入构建即表示本板已被选中，故**不做任何 `CONFIG_*` 判断、无条件注册板级源**：

```cmake
idf_component_register(
    SRCS
        "<x>_board.cc"       # 板级聚合 + 逻辑键码 keymap + FRAMEWORK_DECLARE_BOARD
        "<x>_display.cc"     # 每个设备适配器各一个 .cc（REQ-23：不堆在同一 .cc）
        "<x>_codec.cc"
        "<x>_network.cc"
        # … 其余设备适配器
    INCLUDE_DIRS "include"   # 声明头统一入 include/（.cc 留组件根，引用裸名）
    REQUIRES
        framework
        # 本板用到的 IDF 驱动组件（如 esp_lcd / esp_eth / esp_netif / …）
    WHOLE_ARCHIVE            # 强定义无条件进链接，确定性覆盖 framework 的弱兜底
)
```

- **`WHOLE_ARCHIVE` 必加**：保证 `CreateBoard()` 强定义覆盖 `device/board.cc` 的弱符号兜底（避免静态库先命中弱定义导致 `CreateBoard()` 变 `nullptr`）。
- **声明 / 实现分离（布局硬约束）**：板级组件**根目录不放任何 `.h`**——`config.h`、`<x>_devices.h` 等声明头一律入 `include/`，`.cc` 留组件根；`INCLUDE_DIRS` 只暴露 `"include"`，引用一律裸名。
- 板特有参数定义在本目录 `Kconfig`、取值在本目录 `sdkconfig.defaults`，由工程根合并进主 sdkconfig。

### 1.2 `Kconfig`（板特有参数定义，命名空间 `BOARD_<X>_*`）

```kconfig
menu "Board: <板名> (board_<x>)"
    config BOARD_<X>_DISPLAY_WIDTH
        int "Display width (px)"
        default 466
    # … 显示 / 音频 / 网络 / 按键等
endmenu
```

本文件只在「工程根选中本板」时才被 IDF 加载，未选中完全不参与 Kconfig 求值 → 板间参数符号天然隔离，不会与其他板重名冲突。

### 1.3 `sdkconfig.defaults`（板特有参数取值）

与本目录 `Kconfig` 一一对应（`CONFIG_BOARD_<X>_*`，与其他板不重名）：

```ini
CONFIG_BOARD_<X>_DISPLAY_WIDTH=466
CONFIG_BOARD_<X>_DISPLAY_HEIGHT=466
# …
```

构建时由工程根 `CMakeLists.txt` 追加到 `SDKCONFIG_DEFAULTS`，合并进主 sdkconfig。

### 1.4 `include/config.h`（取值层：映射为 `BOARD_*` 宏）

```cpp
#include "sdkconfig.h"
#define BOARD_TYPE_NAME "board-<x>"
#define BOARD_DISPLAY_WIDTH  CONFIG_BOARD_<X>_DISPLAY_WIDTH
// … 所有板特有参数映射为 BOARD_* 宏，板级代码只引用宏、不写死硬件数值
```

> 本工程以 ESP-IDF 为唯一目标平台（REQ-17），直接取自 `sdkconfig.h`，**不保留「无 sdkconfig 时回退兜底值」的分支**。

### 1.5 `<x>_board.cc`（板级聚合 + FRAMEWORK_DECLARE_BOARD）

```cpp
#include "device/board.h"
#include "device/board_declare.h"
#include "config.h"
#include "<x>_devices.h"   // 各设备适配器声明

namespace framework {
class <X>Board : public Board {
public:
    const char* GetBoardType() const override { return BOARD_TYPE_NAME; }
    esp_err_t Init() override {
        display_.Init(); codec_.Init(); network_.Init(); /* … 依次初始化 D1–D10 */
        return ESP_OK;
    }
    void Poll() override { display_.Poll(); codec_.Poll(); network_.Poll(); /* … */ }
    DisplayDevice* GetDisplay() override { return &display_; }
    // … 其它子设备访问器
private:
    board_<x>::<X>DisplayDevice display_;
    // … 各设备适配器以具体类型持有
};
}  // namespace framework

FRAMEWORK_DECLARE_BOARD(framework::<X>Board);   // 文件末尾导出唯一强定义
```

## 2. 设备适配器拆分（REQ-23）

板级组件内**每个设备一个 `.cc`**（不把所有设备实现堆在同一个文件）：

- 声明集中在 `include/<x>_devices.h`（每设备一个类，继承对应 `framework::*Device`）；
- 实现分散到 `<x>_display.cc` / `<x>_codec.cc` / `<x>_network.cc` / `<x>_touch.cc` / `<x>_pmu.cc` …；
- 板级聚合 `<x>_board.cc` 以具体类型持有各设备，并覆写 `GetDisplay()`/`GetCodec()`/… 返回其指针。

> 真机板（如 waveshare）的子设备还需实现 `ReadTouch`/`IsCharging`/`GetSoc`/`IsUp` 等访问器，并在 `Poll()` 中检测硬件变化、经 `Emit`（带 `Base()`）把硬件事实投到总线。

## 3. 板级输入归一（REQ-31②③）

板级**自持输入源**（真机 GPIO/触摸中断、QEMU 控制台 REPL），在板级实现内部完成「物理信号 → 语义事件」归一并经 `Board::EmitInput()` 直接广播：

```cpp
// 板内 keymap 示例（QEMU：控制台命令 → 语义事件）
int32_t ConsoleCommandToEvent(const char* cmd) {
    if (std::strcmp(cmd, "wake") == 0)   return framework::Board::kVoiceListening;
    if (std::strcmp(cmd, "screen") == 0) return framework::Board::kScreenToggle;
    if (std::strcmp(cmd, "power") == 0)  return framework::Board::kPowerOff;
    return -1;
}
// 调用：EmitInput(static_cast<Board::EventId>(ev));
```

纪律：

- 板级只回答「这条输入意味着什么」（唤起/熄屏/关机/恢复出厂），**不感知状态**；
- 「同一语义在不同状态下的方向」（如熄屏态唤起应亮屏）由主工程状态机 `AppStateMachine::NextState` 读当前主状态判定（REQ-31③）；
- 应用服务语义（OTA/配网/音乐…）不进框架，归 `main/` 的 `kAppEventBase`。

## 4. 切换板与工厂唯一断言

```bash
# 永久：改工程根 CMakeLists.txt 的 BOARD
# 临时：环境变量覆盖
XIAOZHI_BOARD=waveshare_amoled_175c idf.py build

# 断言工厂唯一（选板生效的硬校验）：期望 build/embedded2.elf 中 CreateBoard 唯一且为强符号 T
xtensa-esp32s3-elf-nm -C build/embedded2.elf | grep CreateBoard
# 期望输出形如：T framework::CreateBoard()   （只有一个，类型 T；若有两个或类型为 W 则选板/链接错误）
```

## 5. 参考示例

- `components/board_qemu/`：QEMU 虚拟板，聚合 D4 显示 / D5 音频 / D6 网络，输入源为控制台 REPL（`wake`/`screen`/`power` 三条命令）。
- `components/board_waveshare_amoled_175c/`：Waveshare 1.75C 真机板，CO5300 显示 / ES8311+ES7210 音频 / AXP2101 PMU / CST9217 触摸 / WiFi 网络，各设备适配器拆分清晰。
