# 接口设计：xiaozhi-esp32-embedded2 子工程（moecat-home · 设备事实采集与上报）

> 组件：`moecat-home`（独立聚合根）｜子工程：`xiaozhi-esp32-embedded2`（ESP-IDF v6.0.2 / esp32s3 / C++）。本份是本组件的 **embedded2 份子工程设计**，随 `20261102_moecat-home` 第 3 轮（用户 2026-11-05 拍板「按 B 落盘」）新增。
> **状态：已冻结**（2026-11-06 契约冻结——11 项 CHK/DEC 由用户拍板全按推荐口径答复并回写，`checklists.md` 分节已删）；**2026-11-08 第 8 轮回流：移除固件 60 s 周期兜底定时器（§1.3/§1.5/§3），由服务端连接层缓存补发，设计份改动中**。
> **单点真源边界**：设备抽象（`PmuDevice`/`BatteryInfo`/`kBatt`）、事件 base 与状态机投影（`ctx_.soc`/`ctx_.charger`）、消息信封 `{"session_id","type","payload"}` 属框架既有机制，**单点在 `components/framework/` 与本工程 `docs/`**，本份只引用不复制；服务端受理与 app 推送契约见同目录 `xiaozhi-esp32-server-api.md`；移动端消费见 `xiaozhi-esp32-mobile-ui.md` §8（模块契约附录，原 `xiaozhi-esp32-mobile-api.md` 2026-11-07 并入）。
> **红线**：依赖方向 `main → board_<x> → framework`（框架与板级不得依赖 `main/`、框架不含板级代码）；业务语义不沉框架/传输层；不改设备通道握手与会话栈；固件**不上报** `mood`（按 B 默认口径心情由服务端维护）。

## C-0 契约分层

| 边界 | 口径 |
|---|---|
| 对外契约（§1） | 板级 PMU 采集事件、触摸/IMU 事件化、两类上行报文 `device_state` / `device_event` 的载荷与时机；被服务端与移动端间接消费，逐条带稳定性标注与变更记录 |
| 内部模块边界（§3） | 板级 `Poll()` 内的寄存器读取与换算、上报节流与合并窗口、测试设值接口——实现细节，不触发跨子工程评审 |
| 不属本份 | 服务端转写与推送（server 份）、首页呈现（mobile 份）、配网/OTA/云端会话等既有应用服务、心情值计算 |
| 永久不属本份 | 把业务心情语义写入框架状态机；板级代码直接发网络帧（须经 `main/` 协议层） |

## 0. 现状取证（2026-11-05 核对）

| 事实 | 落点 | 对本份的约束 |
|---|---|---|
| 框架已定义 PMU 事件面：`kChargerIn`/`kChargerOut`/`kBatt`、`BatteryInfo`、`IsCharging()`/`GetSoc()`、`EmitChargerIn/Out/EmitBatt` | `components/framework/device/pmu.h` | 采集能力直接复用，**不改框架接口** |
| 状态机已把 `kBatt → ctx_.soc`、充电事件 → `ctx_.charger` 投影 | `components/framework/state/state_machine.cc`、`docs/state-machine.md` | 采集侧只需在板级投递事件，业务上下文无需新增字段 |
| AXP2101 板级实现只做 I2C 电源轨配置，`Poll()` 为空；`IsCharging/GetSoc` 返回成员值，另有 `SetSoc/SetCharging` 测试设值接口 | `components/board_waveshare_amoled_175c/waveshare_pmu.cc`、`include/waveshare_devices.h` | 本份的**主缺口**：真实 SOC / 充电采集与事件投递 |
| 全工程无 `EmitBatt(`/`SetSoc(` 的生产调用点 | 同上 + 全局检索 | 采集链当前完全未接通 |
| 设备→服务端上行经 `SendTyped` 类型清册（现有 `pong`/`listen`/`abort`/`mcp`），信封 `{"session_id","type","payload"}`；`ReportToCloud` 目前只转唤醒词 | `main/xiaozhi/xiaozhi_protocol.cc`、`main/xiaozhi/xiaozhi_app.cc`、`components/framework/message/include/message_envelope.h` | 新增两类 `type` 沿用同一分发点与信封，不新建协议层 |
| 板级扩展点文档已列 `ReadTouch`/`IsCharging`/`GetSoc`/`IsUp`，要求 `Poll()` 检测硬件变化并经 `Emit` 投总线 | `docs/board-dev.md` | 触摸/IMU 事件化按既有扩展点落地 |

## 1. 对外契约接口

### 1.1 PMU 电量与充电采集  [覆盖 AC-29（F-9）]  [稳定性：新增实现，接口不变]

- **用途**：板级周期性读取 AXP2101 的 SOC 与充电状态，投递框架 PMU 事件，使设备上下文持有真实电量事实。
- **入参**：无（由板级 `Poll()` 周期驱动）；读取的寄存器地址与 SOC 换算按 AXP2101 数据手册在板级实现期取证，本份不臆造寄存器号。
- **出参/副作用**：SOC 变化 → `EmitBatt(BatteryInfo{soc, charging})`；充电器插入/拔出 → `EmitChargerIn()` / `EmitChargerOut()`；事件经框架状态机投影为 `ctx_.soc` / `ctx_.charger`，并触发 §1.3 上行。
- **失败语义**：I2C 读失败 → 保留上次有效值、留一条可观察日志、不投递事件、不上报；SOC 越界 → 钳制 [0,100]。
- **兼容策略**：`IsCharging()`/`GetSoc()`/`SetSoc()`/`SetCharging()` 签名不变，测试设值接口保留（host 单测与 QEMU 无真实 PMU 时用它注入）。
- **变更记录**：`20261102_moecat-home` 第 3 轮新增。

### 1.2 触摸 / IMU 事件化  [覆盖 AC-31（F-9）]  [稳定性：新增实现，接口不变]

- **用途**：把板级物理输入归一为语义互动事件，供 `main/` 上报。
- **入参**：板级 `ReadTouch()` / 姿态检测（`IsUp()` 等既有扩展点）读到的硬件信号。
- **出参/副作用**：触摸 → 语义事件 `touch`；拿起 → `picked`；摇晃 → `shaken`；经板内归一后投递到既有事件总线，由 `main/` 侧订阅转成上行（§1.4）。
- **失败语义**：信号抖动/重复 → 合并窗口（120 ms）内同类型只投一次；读取失败按无事件处理，不阻塞 `Poll()`。
- **兼容策略**：不新增 framework 事件 base、不改板级 `CreateBoard()` 语义；QEMU 虚拟板无真实触摸时用控制台/REPL 等价输入注入（与 `docs/board-dev.md` 的板内归一纪律一致）。
- **变更记录**：`20261102_moecat-home` 第 3 轮新增。

### 1.3 上行报文 `device_state`  [覆盖 AC-30（F-9）]  [稳定性：新增]

- **报文**：`{"session_id":<str>,"type":"device_state","payload":{"battery":<0-100 int>,"charging":<bool>}}`。
- **触发**：① 首次取得有效 SOC/充电值；② SOC 变化 ≥ 1% 或充电态翻转（即时）。两者取先到者，合并窗口 120 ms 内只发最后一条。〔④ Q4 注记 · 2026-11-08 回流〕**原「③ 周期兜底 60 s」已移除**——服务端在设备 WS 上线 / `device_state` 上报时经进程内缓存补发最新值，固件不再周期轮询（server 份 §1.8 / F-12）；合并窗口 120 ms 同 §1.2 口径。
- **`online`/`bound` 不由设备自报**：由服务端按连接生命周期与 `t_devices` 绑定关系推导（server 份 §1.5）。
- **失败语义**：链路未连接 → 不上报、不缓存队列（最新值覆盖语义，恢复连接后由下一次周期兜底补发）；`SendTyped` 失败留日志、不崩溃。
- **变更记录**：`20261102_moecat-home` 第 3 轮新增。

### 1.4 上行报文 `device_event`  [覆盖 AC-31（F-9）]  [稳定性：新增]

- **报文**：`{"session_id":<str>,"type":"device_event","payload":{"action":"touch"|"picked"|"shaken"}}`。
- **触发**：§1.2 的语义互动事件；每事件一帧，合并窗口 120 ms 内同 `action` 去重。
- **失败语义**：链路未连接 → 丢弃（互动为即时事实，不补发）；非法 `action` 不出帧。
- **`mood` 禁止出现在本报文**：心情由服务端按 `device_event` 累加（server 份 §1.6 / INV-6）。
- **变更记录**：`20261102_moecat-home` 第 3 轮新增。

### 1.5 上报节流、分层与不破坏面

| 项 | 口径 |
|---|---|
| 节流 | 电量：变化 ≥1% / 充电翻转（**移除 60 s 周期兜底**，2026-11-08 回流）；事件：120 ms 合并窗口同类型去重；合并窗口与节流周期从板级 `config.h` 常量或 Kconfig 取，不散落魔数 |
| 分层 | 板级只负责「采集 + 事件投递」；`main/` 的 `xiaozhi_app.cc`（`ReportToCloud` 扩展点）负责「语义事件 → `SendTyped` 上行」；framework 只提供既有 PMU/事件/消息抽象，零业务语义 |
| 禁止 | 板级组件直接引用 `main/` 或发网络帧；在 framework 内新增 `mood`/上行报文类型；改动设备通道握手、鉴权、`AuthManager`、连接索引 |

## 2. 代码落点（`xiaozhi-esp32-embedded2/`）

| 落点 | 增量 | 约束 |
|---|---|---|
| `components/board_waveshare_amoled_175c/waveshare_pmu.cc` | 实现 `Poll()`：读 SOC/充电 → `EmitBatt` / `EmitChargerIn/Out` | 板级自持输入源、`CreateBoard()` 强定义不变 |
| `components/board_waveshare_amoled_175c/include/waveshare_devices.h` | 采集所需成员/常量（如需） | 写死硬件常量走 `config.h` 的 `BOARD_*` |
| `components/board_qemu/`（虚拟板） | 等价输入注入：控制台/REPL 设置 SOC、充电、触发 touch/imu | QEMU 路径无真实 PMU，靠测试设值接口；板级归一逻辑与真机同构 |
| `main/xiaozhi/xiaozhi_app.cc` | `ReportToCloud` 扩展：订阅 PMU/互动语义事件 → 组两类报文 | 业务编排留 `main/`，不沉框架 |
| `main/xiaozhi/xiaozhi_protocol.cc` | `SendTyped` 类型清册新增 `device_state` / `device_event` 两条构造 | 信封格式零改动 |
| `test/<module>/` | host 纯逻辑单测 + QEMU 集成测试（§5） | 与 `test/` 分模块目录纪律一致 |

> 板 `sdkconfig.defaults` / `partitions.csv` 无变更；`managed_components/` 禁止手改；无新增第三方组件依赖。

## 3. 内部模块边界（非对外契约）

- AXP2101 寄存器读取与 SOC 换算、去抖与变化阈值判定、事件合并窗口——均为板级内部实现，不进入跨子工程契约；**「周期兜底计时器」已移除（2026-11-08 回流）**，设备链路断开恢复后由服务端上线钩子 / 上报补发最新值；实现期取证寄存器地址后在该文件注释中留出处（注释用中文）。
- `SetSoc` / `SetCharging` 测试设值接口属板级公开方法但仅供测试注入，不参与生产链路。

## 4. 与服务端/移动端的闭环

```
AXP2101 / 触摸 / 姿态（板级 Poll）
  └→ EmitBatt / EmitCharger* / 语义互动事件（framework 既有事件面）
       └→ main/ ReportToCloud → SendTyped("device_state" | "device_event")
            └→ 服务端 core/handle/ 受理（server 份 §1.1/§1.2）
                 └→ 转写映射 + 心情维护（server 份 §1.5/§1.6）
                      └→ app 帧 state / imu / touch（moecat-app 冻结通道）
                           └→ 移动端 device / home 分区 → 状态条 / 心情卡 / 事件条
```

- 端到端一致性由 `integration-test.md` IP-5 / `MoeCatHomeDeviceStateIT` 断言；`sim` 装配下移动端仍可独立注入帧验收（AC-1~AC-28 不受影响）。

## 5. 验证手段（机判，不挂人工）

- **构建**：工程根目录内 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'` → `idf.py set-target esp32s3` → `idf.py build`；切换板用 `XIAOZHI_BOARD=waveshare_amoled_175c idf.py build`（勿另建 `build_qemu` 等特殊目录）。
- **QEMU**：`./gen_qemu_flash.sh` + 复用镜像启动；**AI 自行验证时端口避开用户占用的 5555/5557，改用 5590–5599 段**；抓取上行帧断言 `device_state` 含 `battery`/`charging`、`device_event` 含 `action`（AC-30/AC-31）。
- **host 单测**：`test/<module>/` 下 Unity 纯逻辑测试——SOC 越界钳制、充电翻转、变化阈值与 120 ms 去重、`mood` 不出现在上行载荷；`ctest` 机判。
- **QEMU 集成测试（ESP-IDF Unity，`-DBUILD_TESTS=1` + fork QEMU）**：注入测试设值 → 断言 `EmitBatt` 投递与 `ctx_.soc` 更新（AC-29）、两类上行帧产物（AC-30/AC-31）。
- 本轮为纯设计文档落盘，**未执行上述命令**；实现期按此清单跑。

## 6. 基线符合性（`xiaozhi-esp32-embedded2/AGENTS.md` 逐条核对）

| 工程条款 | 结论 |
|---|---|
| 依赖方向 `main → board_<x> → framework`；框架不含板级代码 | 适用：采集在板级、上报编排在 `main`、framework 零业务语义 |
| 选板机制 `BOARD` 单一变量 + `COMPONENTS` 过滤 | 适用：不新增板型选项、不改根 `CMakeLists.txt` 选板逻辑 |
| 板特有参数走板组件 `Kconfig`/`sdkconfig.defaults`/`config.h` | 适用：节流周期/阈值若需配置，落板级；主 `sdkconfig` 零板参数 |
| 组件依赖经 `idf_component.yml`；`managed_components/` 禁手改 | 适用：零新增依赖 |
| 测试：QEMU 集成 + host 纯逻辑，统一在 `test/<module>/` | 适用：§5 |
| QEMU 端口纪律（避开 5555/5557） | 适用：5590–5599 段 |
| 编码规范：注释中文 | 适用：本份及后续实现注释一律中文 |

## 7. 变更记录

- `20261102_moecat-home` 第 3 轮（2026-11-05，用户拍板「按 B 落盘」）：新增本份。背景：用户指出「embedded 要采集并推送电池数据」，而此前 `design.md` §1.5 把设备上报当作既有事实、且「moecat 是纯消费方」为 AI 自封定位；本份补齐 PMU 真实采集、触摸/IMU 事件化与两类上行报文（F-9 / AC-29~AC-31 / INV-6~INV-7）。对端同步：`xiaozhi-esp32-server-api.md`、`spec.md`、`design.md`、`data-model.md`、`integration-test.md`、`quickstart.md`、`specs.md`、`changes.md`、报告第 3 轮。
- `20261102_moecat-home` 契约冻结（2026-11-06，11 项 CHK/DEC 全按推荐答复）：头部状态改已冻结；本份无 ⟪待⟫ 载荷标记（`device_state{battery,charging}` / `device_event{action}` 本就定稿），随四份契约一并冻结（受影响 AC-29~AC-31——口径不变，仅定稿）。
- `2026-11-08` 第 8 轮回流（用户纠偏）：移除固件 60 s 周期兜底定时器——§1.3 触发去「③ 周期兜底 60 s」、§1.5 节流表去「60 s 周期兜底」、§3 内部模块边界去「周期兜底计时器」；设备链路断开恢复后由服务端上线钩子 / `device_state` 上报补发最新值（server 份 §1.8 / F-12）。固件不再承担周期轮询，AC-29/AC-30/AC-31 口径不变（仅去兜底触发）。
