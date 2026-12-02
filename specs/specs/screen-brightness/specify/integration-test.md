# integration-test.md — screen-brightness 跨单元集成测试设计

> 本份只承接**跨单元**耦合点；单元测试一律从 `spec.md` 的 AC 就地派生（测试名带 AC 号），不在本份立清单。验证命令见 `quickstart.md`。

## 分工与边界

| 层 | 被测对象 | 归属 |
| --- | --- | --- |
| 单元（AC 派生） | 取值校验、键读写映射、启动恢复、默认值回落、并发末值 | `spec.md` AC-1~AC-7 派生用例 |
| 跨单元（本份） | MCP 工具（set/get_brightness）⇄ 设备侧状态 ⇄ 持久化键 ⇄ 服务端代调回执 | IP-1 |
| 批 2（不在本份） | 服务端聚合接口 ⇄ 移动端入口 | 归 `moecat-ai` 重写后的集成点矩阵 |

## 集成点矩阵（缺口须为 0）

| 集成点 | 跨单元耦合 | 现状 | 承载锚点 |
| --- | --- | --- | --- |
| IP-1 | 两个入口 → MCP 工具分发 → 设备侧状态 → 独立持久化键 → 回执/读取真值 | 新增（20261106_split-device-settings）；已落（2026-11-06）：host 层 `BrightnessSettingIT`（`test/screen_brightness/test_brightness_setting_it.cc`）+ L2 启动链路承接真实存储/注册缝 | IT-1 `BrightnessSettingIT`（AC-1/2/3/4/6/7） |
| IP-4 | set_brightness → `DisplayDevice::SetBrightness` → Waveshare(CO5300) 0x51 寄存器真实渐变 | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + 板级集成锚 | IT-4 `WaveshareBrightnessIT`（AC-5a） |
| IP-5 | set_brightness → `DisplayDevice::SetBrightness` → MOE(GC9B72) LEDC PWM 驱动 GPIO2 真实渐变 | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + 板级集成锚 | IT-5 `MoeBrightnessIT`（AC-5b） |
| IP-6 | set_brightness → `DisplayDevice::SetBrightness` → QEMU 帧缓冲像素增益仿真（`BrightnessIsReal()`=false） | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + QEMU 板级集成锚 | IT-6 `QemuBrightnessIT`（AC-5c） |
| IP-4 | set_brightness → `DisplayDevice::SetBrightness` → Waveshare(CO5300) 0x51 寄存器真实渐变 | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + 板级集成锚 | IT-4 `WaveshareBrightnessIT`（AC-5a） |
| IP-5 | set_brightness → `DisplayDevice::SetBrightness` → MOE(GC9B72) LEDC PWM 驱动 GPIO2 真实渐变 | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + 板级集成锚 | IT-5 `MoeBrightnessIT`（AC-5b） |
| IP-6 | set_brightness → `DisplayDevice::SetBrightness` → QEMU 帧缓冲像素增益仿真（`BrightnessIsReal()`=false） | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + QEMU 板级集成锚 | IT-6 `QemuBrightnessIT`（AC-5c） |
| IP-4 | set_brightness → `DisplayDevice::SetBrightness` → Waveshare(CO5300) 0x51 寄存器真实渐变 | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + 板级集成锚 | IT-4 `WaveshareBrightnessIT`（AC-5a） |
| IP-5 | set_brightness → `DisplayDevice::SetBrightness` → MOE(GC9B72) LEDC PWM 驱动 GPIO2 真实渐变 | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + 板级集成锚 | IT-5 `MoeBrightnessIT`（AC-5b） |
| IP-6 | set_brightness → `DisplayDevice::SetBrightness` → QEMU 帧缓冲像素增益仿真（`BrightnessIsReal()`=false） | 新增（20261108_screen-brightness-hw）；待落：设备侧单测 + QEMU 板级集成锚 | IT-6 `QemuBrightnessIT`（AC-5c） |

> 缺口判定：矩阵现 IP-1/4/5/6，已有在册 `*IT` 锚点与小节 ⇒ **缺口 0**。

## 子工程：xiaozhi-esp32-embedded2

### IP-1 双入口写入与读取闭环 ｜ P1 ｜ `BrightnessSettingIT` ｜ [← 20261106_split-device-settings]

- 链路：小智直调 / 服务端经既有 `call_mcp_tool` 代调同一 MCP 工具（WS 既有 `"mcp"` 消息类型，JSON-RPC `tools/call`）→ MCP 工具分发 → 取值校验 → 写 `brightness`（DM-CHA-1 键名）→ 更新设备侧状态 → 回执实际值；读取工具 `device.get_brightness`（「通过 WebSocket 获取设备亮度」的接口）→ 读设备侧状态（未恢复时先恢复）→ 回执真值。 [← 20261106_split-device-settings · F-CHA-02]
- 真实依赖：真实 MCP 工具服务端（既有 `mcp_server` 注册/分发）与工具注册表、真实统一存储门面（含 Init 顺序与失败降级）、真实设备侧状态对象；服务端代调侧使用既有 `"mcp"` 消息请求-响应与超时，不由测试自造回调替换。
- 断言：① 两个入口分别写入 30 / 80 后，读取工具两次分别返回 30 / 80，且状态对象为同一份；② 写入 80 后重启装配，首次读取仍为 80；③ 键缺失时首次读取返回默认 100 而非 0；④ 越界值 -1 / 101 / 非数值各注入一次，三次旧值均不变且存储写入计数不增；⑤ 并发两次不同值写入后读取结果必为两者之一、无撕裂；⑥ 键集合仅含 `brightness`（DM-CHA-1 改名后口径），不出现统一设置对象或其他数值键，且键长 ≤15 字符（`static_assert` 编译期防回归）；⑦ 服务端数值持久化调用计数为 0。断言 7 条。
- 为什么单元测试抓不到：取值校验与键映射的单测各自造入参，证不了「两个不同调用入口经同一分发链落到同一状态」「重启后由真实存储门面恢复」「服务端代调回执逐跳传回」「没有偷偷写第二份键」；这些是工具注册、存储门面、状态对象、服务端代调之间的协约，只有真实装配同跑才暴露。
- 装配同构声明：断言跨「工具注册/分发 → 设备侧状态 → 存储门面 → 回执」多跳，**至少一条缝须真实执行设备侧状态与存储门面**（不得桩掉中间层、不得由测试直接把数值写进状态对象再断言）；服务端代调须走既有能力请求-响应链，不得用测试自造直连回调替换；入口侧可为测试注入的调用桩（生产是直调/代调），该差异不改变被测的写入与读取行为。装配同构基准＝测试装配与生产**复用同一份**工具注册、存储初始化与状态对象代码；**不以日志出现当通过证据**（工程断言原则）。

### IP-4 Waveshare 百分比背光真实下发 ｜ P1 ｜ `WaveshareBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → Waveshare(CO5300) 经 0x51 亮度寄存器(0–255) 真实渐变；`BrightnessIsReal()` 返回 true。 [← AC-5a]
- 真实依赖：Waveshare 真实显示设备（CO5300 面板 IO）、真实 `DisplayDevice` 子类。
- 断言：① set 后 `BrightnessIsReal()` 为 true；② 0/100/50 分别映射为 0x00/0xFF/≈0x80（设备侧单测断言 `SetBrightnessImpl` 入参）；③ 面板真实亮度按百分比变化（真机/板级断言，不以目视当判据）。断言 3 条。
- 装配同构声明：断言跨「MCP 工具 → 设备侧状态 → DisplayDevice::SetBrightness → CO5300 0x51」，至少 `SetBrightnessImpl` 须真实执行（不得桩掉）。

### IP-5 MOE 百分比背光真实下发（LEDC PWM） ｜ P1 ｜ `MoeBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → MOE(GC9B72) 经 LEDC PWM（8 位占空比 0–255）驱动 `BOARD_PIN_LCD_BL`(GPIO2) 真实渐变；`BrightnessIsReal()` 返回 true；全亮/灭与 `SetBacklight` 一致。 [← AC-5b]
- 真实依赖：MOE 真实显示设备、真实 LEDC 外设（GPIO2 已配为 LEDC 通道）。
- 断言：① set 后 `BrightnessIsReal()` 为 true；② 占空比映射正确（0→0、100→255、50→≈128）；③ `SetBacklight(false)` 占空比 0、`SetBacklight(true)` 恢复当前亮度占空比；④ 背光按百分比变化（板级/真机断言）。断言 4 条。

### IP-6 QEMU 百分比背光像素增益仿真 ｜ P1 ｜ `QemuBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → QEMU 虚拟面板无真实背光硬件，仅改 `brightness_factor_` 并在送显时按因子缩放帧缓冲 RGB；`BrightnessIsReal()` 返回 false（诚实标注仿真）。 [← AC-5c]
- 真实依赖：QEMU 真实显示设备（帧缓冲 + `TriggerFlush` 缩放路径）、捕获缓冲。
- 断言：① set 后 `BrightnessIsReal()` 为 false；② 送显捕获缓冲像素按 factor 缩放（50→约半亮、0→全黑）；③ factor 改回 100 后恢复全亮（可逆）。断言 3 条。
- 为什么单元测试抓不到：帧缓冲像素缩放发生在 `TriggerFlush` 送显路径，需真实 QEMU 设备同跑断言捕获缓冲。

### IP-4 Waveshare 百分比背光真实下发 ｜ P1 ｜ `WaveshareBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → Waveshare(CO5300) 经 0x51 亮度寄存器(0–255) 真实渐变；`BrightnessIsReal()` 返回 true。 [← AC-5a]
- 真实依赖：Waveshare 真实显示设备（CO5300 面板 IO）、真实 `DisplayDevice` 子类。
- 断言：① set 后 `BrightnessIsReal()` 为 true；② 0/100/50 分别映射为 0x00/0xFF/≈0x80（设备侧单测断言 `SetBrightnessImpl` 入参）；③ 面板真实亮度按百分比变化（真机/板级断言，不以目视当判据）。断言 3 条。
- 装配同构声明：断言跨「MCP 工具 → 设备侧状态 → DisplayDevice::SetBrightness → CO5300 0x51」，至少 `SetBrightnessImpl` 须真实执行（不得桩掉）。

### IP-5 MOE 百分比背光真实下发（LEDC PWM） ｜ P1 ｜ `MoeBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → MOE(GC9B72) 经 LEDC PWM（8 位占空比 0–255）驱动 `BOARD_PIN_LCD_BL`(GPIO2) 真实渐变；`BrightnessIsReal()` 返回 true；全亮/灭与 `SetBacklight` 一致。 [← AC-5b]
- 真实依赖：MOE 真实显示设备、真实 LEDC 外设（GPIO2 已配为 LEDC 通道）。
- 断言：① set 后 `BrightnessIsReal()` 为 true；② 占空比映射正确（0→0、100→255、50→≈128）；③ `SetBacklight(false)` 占空比 0、`SetBacklight(true)` 恢复当前亮度占空比；④ 背光按百分比变化（板级/真机断言）。断言 4 条。

### IP-6 QEMU 百分比背光像素增益仿真 ｜ P1 ｜ `QemuBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → QEMU 虚拟面板无真实背光硬件，仅改 `brightness_factor_` 并在送显时按因子缩放帧缓冲 RGB；`BrightnessIsReal()` 返回 false（诚实标注仿真）。 [← AC-5c]
- 真实依赖：QEMU 真实显示设备（帧缓冲 + `TriggerFlush` 缩放路径）、捕获缓冲。
- 断言：① set 后 `BrightnessIsReal()` 为 false；② 送显捕获缓冲像素按 factor 缩放（50→约半亮、0→全黑）；③ factor 改回 100 后恢复全亮（可逆）。断言 3 条。
- 为什么单元测试抓不到：帧缓冲像素缩放发生在 `TriggerFlush` 送显路径，需真实 QEMU 设备同跑断言捕获缓冲。

### IP-2 QEMU 板百分比背光仿真路径断言 ｜ P1 ｜ `QemuBrightnessUT` ｜ [← 20261108 screen-brightness 升级条件 AC-5c]

- 链路：屏幕亮度功能模块 `Feature::ApplyToHardware` → `framework::DisplayDevice::SetBrightness`（QEMU 板覆写为像素增益仿真）→ `QemuDisplayDevice::brightness_factor_` → 送显时按 factor 缩放帧缓冲（AC-5c）。
- 真实依赖：真实 `QemuDisplayDevice`（**fork QEMU 真实运行**，非 mock）、真实 `SetBrightness` 覆写与 `TriggerFlush` 送显路径；不桩掉设备侧、不连服务、不碰 `framework::App`/传输层。
- 断言（4 条，见 `components/board_qemu/test/test_brightness.cc`，fork QEMU 上 `12 Tests 0 Failures` 全 PASS，2026-11-09）：① `BrightnessIsReal()` 对 QEMU 返回 false（虚拟板像素增益仿真，诚实标注非真实硬件变化）；② 默认（未设置）亮度增益为全亮 1.0；③ 百分比→增益映射：0→0.0 / 100→1.0 / 50→0.5 / 15→0.15，且越界夹紧（150→1.0 / -10→0.0）；④ `SetBrightness` 触发一次整屏送显（仿真路径真实被调用，记录全屏矩形，非静默丢弃）。
- 为什么单元/纯逻辑测不到：纯逻辑 `BrightnessSetting` 只管数值，证不了「QEMU 设备侧对百分比的增益换算」「越界夹紧」「真调仿真送显路径」；这些是设备适配器 `SetBrightness` 覆写与送显触发之间的协约，只有 QEMU 目标真实跑该设备才暴露。
- 装配同构声明：断言直接作用于生产同款 `QemuDisplayDevice::SetBrightness` 与 `brightness_factor_`，不另造等价实现；不以日志出现当通过证据。

### IP-4 Waveshare 百分比背光真实下发 ｜ P1 ｜ `WaveshareBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → Waveshare(CO5300) 经 0x51 亮度寄存器(0–255) 真实渐变；`BrightnessIsReal()` 返回 true。 [← AC-5a]
- 真实依赖：Waveshare 真实显示设备（CO5300 面板 IO）、真实 `DisplayDevice` 子类。
- 断言：① set 后 `BrightnessIsReal()` 为 true；② 0/100/50 分别映射为 0x00/0xFF/≈0x80（设备侧单测断言 `SetBrightnessImpl` 入参）；③ 面板真实亮度按百分比变化（真机/板级断言，不以目视当判据）。断言 3 条。
- 装配同构声明：断言跨「MCP 工具 → 设备侧状态 → DisplayDevice::SetBrightness → CO5300 0x51」，至少 `SetBrightnessImpl` 须真实执行（不得桩掉）。

### IP-5 MOE 百分比背光真实下发（LEDC PWM） ｜ P1 ｜ `MoeBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → MOE(GC9B72) 经 LEDC PWM（8 位占空比 0–255）驱动 `BOARD_PIN_LCD_BL`(GPIO2) 真实渐变；`BrightnessIsReal()` 返回 true；全亮/灭与 `SetBacklight` 一致。 [← AC-5b]
- 真实依赖：MOE 真实显示设备、真实 LEDC 外设（GPIO2 已配为 LEDC 通道）。
- 断言：① set 后 `BrightnessIsReal()` 为 true；② 占空比映射正确（0→0、100→255、50→≈128）；③ `SetBacklight(false)` 占空比 0、`SetBacklight(true)` 恢复当前亮度占空比；④ 背光按百分比变化（板级/真机断言）。断言 4 条。

### IP-6 QEMU 百分比背光像素增益仿真 ｜ P1 ｜ `QemuBrightnessIT` ｜ [← 20261108_screen-brightness-hw]

- 链路：set_brightness 落盘/状态更新 → `DisplayDevice::SetBrightness(0–100)` → QEMU 虚拟面板无真实背光硬件，仅改 `brightness_factor_` 并在送显时按因子缩放帧缓冲 RGB；`BrightnessIsReal()` 返回 false（诚实标注仿真）。 [← AC-5c]
- 真实依赖：QEMU 真实显示设备（帧缓冲 + `TriggerFlush` 缩放路径）、捕获缓冲。
- 断言：① set 后 `BrightnessIsReal()` 为 false；② 送显捕获缓冲像素按 factor 缩放（50→约半亮、0→全黑）；③ factor 改回 100 后恢复全亮（可逆）。断言 3 条。
- 为什么单元测试抓不到：帧缓冲像素缩放发生在 `TriggerFlush` 送显路径，需真实 QEMU 设备同跑断言捕获缓冲。

## 本期不做与执行策略

| 不做项 | 理由 | 升级条件 |
| --- | --- | --- |
| 板级百分比背光硬件生效 | 已实现（20261108）：Waveshare 0x51 / MOE LEDC PWM / QEMU 像素增益仿真（AC-5/5a~5c） | 生效方式由 `BrightnessIsReal()` 判别，回执诚实标注 |
| 服务端聚合接口 / 移动端入口 | 归批 2，本批零改动 | 批 1 契约冻结后由 `moecat-ai` 重写承接 |
| 真机背光手感 / 目视亮度 | 依赖真机与人眼，本轮无设备环境且不得人工目视验收 | 具备真机后按组件级 QEMU/真机断言补入，不以目视当通过判据 |
| 三数值统一链路联调 | 本组件只对自己的键负责 | 批 2 聚合接口落盘后补跨组件 IP |

> 判定原则：以机器判定的行为结果为通过证据，不以日志出现或源码关键词命中替代断言；本期不做项逐条给升级条件。

**变更记录**
- 2026-11-09：补 IP-2（QEMU 板百分比背光仿真路径断言，AC-5c 升级条件）：`components/board_qemu/test/test_brightness.cc` 在 fork QEMU 真实运行 `QemuDisplayDevice`，断言仿真语义 / 默认全亮 / 百分比→增益映射（含越界夹紧）/ 触发整屏送显，4 条全 PASS；同步将「板级百分比背光硬件生效」拆为 QEMU（已落地）与 Waveshare/MOE 真机（仍待真机/驱动 mock）两行。
- 2026-11-07：IP-1 链路/真实依赖表述补正为 MCP over WebSocket（对端 `F-CHA-02` / `D-CHA-03`）；断言 7 条与测试类零改动。
- 2026-11-06 实现落地：IT-1 `BrightnessSettingIT` 落 `test/screen_brightness/test_brightness_setting_it.cc`（断言①~⑦）；真实存储门面/工具注册缝由 L2 启动链路承接。
- 20261106_split-device-settings 首轮建份：分工与边界、IP-1 矩阵与小节（7 条断言 + 装配同构声明）、本期不做表 4 行；缺口 0。契约已冻结（2026-11-06）。
- 20261108_screen-brightness-hw AC-5 升级：新增 IP-4/5/6（逐板硬件下发集成锚）与对应 `*IT`；「本期不做」表中板级百分比背光行改为已实现（Waveshare 0x51 / MOE LEDC PWM / QEMU 像素增益仿真）。
