# plan.md — board-waveshare-amoled-175c 公共·主纲（设计现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本文是 Waveshare 1.75C 真机板组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`embedded2-api.md`（板级实现契约与 framework 接口面 + 偏差记录）、`data-model.md`（板级配置项/Kconfig/引脚常量/分区表等硬件契约，本组件无库表）、`quickstart.md`（选板/构建/烧录与判据命令唯一落点）、`checklist.md`（决策确认区，当前无未闭环 DEC）。
>
> 设计前置门禁：`.speckit/constitution.md` **尚未生成**（本仓无宪法文件，2026-10-20 迁移时点核实），公共红线以子工程 `AGENTS.md` 为准——`xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、声明/实现分离（`.h` 入 `include/`、裸名引用）、选板机制 REQ-19、QEMU 端口纪律 5590–5599、构建勿另建特殊目录）。
>
> **宪法符合性：通过（以子工程 AGENTS.md 为基准核对；constitution 生成后需复检）**

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2），板级命名空间 `board_ws175c` + 匿名实现 |
| 目标平台 | Waveshare ESP32-S3-Touch-AMOLED-1.75C：CO5300 QSPI AMOLED 466×466 / CST9217 触摸 / ES8311+ES7210 音频 / AXP2101 PMU（+TCA9554 IO 扩展，常量已备、驱动未接）/ WiFi STA+AP |
| 主要依赖 | `espressif/esp_lcd_co5300 ^2.0.3`（板专有，`idf_component.yml` 声明）；IDF `esp_wifi`/`esp_netif`/`esp_lcd`/`esp_mm`/`esp_timer`/`driver/i2c_master`/`driver/spi_master`；`78/esp-ml307`（EspNetwork WebSocket/TCP 传输栈，经框架/OTA 消费）；框架 `device/*`（DisplayDevice/CodecDevice/PmuDevice/TouchDevice/NetworkDevice/WakeDevice + `NetworkDownInfo`）、`framework::Provision`/`framework::storage::Storage`（凭据键只读消费） |
| 存储 | 本组件**无 NVS 写入、无库表**；只经 `Storage::nvs().GetStr` 读配网域凭据键；littlefs 分区 `assets` 契约见 data-model §4（挂载实现归 framework storage） |
| 测试框架 | 结构断言（grep 静态扫描）+ 双板 `idf.py build`（防假绿口径）+ 真机日志（可选条件项）；本组件无独立 host 单测目录（板级逻辑与 IDF 驱动类型强耦合，天然不可 host 编译——可测性说明见 §4） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：连接总超时 30s、框架重连上限 5 次（计数在框架、板级无）、SPI QSPI pclk 40MHz、扫描为阻塞式（调用方放宽超时） |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_<x> → framework`，业务不下沉板级/框架间；② 板特有参数只在本板组件（config.h 写死，无板级 Kconfig）；③ 设备只投标准链路事件、不新增枚举（载荷扩展按 wifi-provisioning REQ-21 口径）；④ `.h` 全入 `include/`、裸名引用；⑤ 每设备一 `.cc`（framework REQ-23） |
| 规模/范围 | `xiaozhi-esp32-embedded2/components/board_waveshare_amoled_175c/`（7 个 .cc + include 两件 + CMakeLists/Kconfig 缺省/sdkconfig.defaults/partitions.csv/idf_component.yml，共 1435 行）；配网页面/服务、OTA/WS、状态机机制各归其组件 |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_board-waveshare-amoled-175c/   # 需求台账（旧四文件原文 + 各轮 changelog 分节留档 + 完成报告）
│   └── specs/board-waveshare-amoled-175c/              # 本组件五件套
├── xiaozhi-esp32-embedded2/                            # 固件工程（唯一部署子工程）· 对应 embedded2-api.md
│   ├── CMakeLists.txt                                  # 选板开关（BOARD / XIAOZHI_BOARD / COMPONENTS 过滤 / 板级默认值合并 / assets 镜像烧写链）
│   ├── components/board_waveshare_amoled_175c/         # 本组件（板级聚合 + 六设备适配器 + 板级配置四件套）
│   ├── components/framework/                           # 机制对端：device 抽象、provision（重连判定/失败补投）、storage（assets 挂载）——契约归 framework/wifi-provisioning 组件
│   ├── components/board_qemu/                          # 同构参照板（仅 partitions.csv 同名契约与本板联动）
│   └── main/assets/mkstorageimg/                       # littlefs 镜像生成器（--size 参数化，构建期按分区尺寸调用）
└── xiaozhi-esp32-embedded/                             # 上游参考工程（1.75C 参考实现来源，只对照不依赖）
```

## 3. 宪法/门禁符合性核对

- 分层：全部改动落本板组件与工程根选板配置面；框架零无线栈符号（AC-7 断言计数 0）；板级不感知设备状态（framework REQ-31 落点，AC-11）。
- 配置：板特有参数全部内聚本板组件（REQ-19 口径；本板无 Kconfig、常量写死 config.h，sdkconfig.defaults 仅 IDF 内置开关）——符合"主工程不承载板级参数"红线。
- 复用第三方（总纲 §6.2）：面板驱动用 `espressif/esp_lcd_co5300`（组件管理器）、传输栈复用 `esp-ml307`，无自研驱动基础设施；音频/触摸驱动**未接入**（占位）——接入时须按本表口径选型申报（tasks 未闭环候选）。
- 冻结后复检：2026-10-20 迁移对齐轮未引入新违反（REQ-3/4 口径修正仅登记既成事实，见 embedded2-api 偏差⑤）。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| 网络适配器自研（非复用 esp-ml307 `Network` 的 WiFi 部分） | esp-ml307 的 WiFi 封装与本仓「设备投链路事实 + 框架配网协同」事件契约不同构；本板需要凭据守卫、APSTA 共存、带因断开投影等板级语义 | 直接套 esp-ml307 Wifi 类会绕过 framework NetworkDevice 契约与 wifi-provisioning 判定上移机制；`EspNetwork` 仅取其 WebSocket/TCP 接口供给面（GetNetworkInterface，AC-13 联动） |
| 逐行送显 + 内部 SRAM 行缓冲自研 | QSPI 单笔 434KB 传输触发驱动超大私有 TX 缓冲分配失败；外部 PSRAM 直接 DMA 在部分板不稳定（注释载实测因果） | esp_lcd 无现成"PSRAM 帧缓冲分块可靠送显"件；属板级硬件适配逻辑、体量小、单文件内聚 |
| PMU 寄存器序列照搬参考实现 | AXP2101 电源轨配置为已验证事实（参考工程同款），QSPI 无回读 ACK、错配静默黑屏 | 自研无收益；沿用即可（kVendorInit/寄存器值同源，data-model §6） |

- 可测性现状：板级全部实现依赖 IDF 驱动/FreeRTOS/esp_wifi 类型，不可 host 编译（AGENTS"能 host 就不 QEMU"的客观不适例——无纯逻辑可抽点；reason→kind 映射理论上可抽 host 测，但判据已由静态断言+wifi-provisioning 运行轮覆盖，列后续顺带候选，不立任务）。真机行为只能 1.75C 实物观测（QEMU 无 WiFi/AMOLED），历轮以结构断言+双板构建兜底、真机列可选。

## 5. 跨组件口径引用（一致性锚点）

- **framework**（`specs/specs/framework/`，已迁入五件套）：板级=每板独立组件（REQ-9/12）、板级配置内聚+选板（REQ-19）、每设备一 .cc（REQ-23）、板级自持输入源与语义事件归一（REQ-31）、统一存储（REQ-38）、`kNetworkConnectFailed` 语义（REQ-45③）。本组件承载上述机制的**175C 板级落点**。
- **wifi-provisioning**（`specs/specs/wifi-provisioning/`，已迁入五件套）：REQ-13~17（扫描/真连闭环/失败文案/超时）、REQ-20/21（判定上移/结构化 reason）、REQ-22（退出配网不自伤）——需求动因与行为判据在其台账，本组件承载板级实现落点（AC-13）。
- **websocket2 / ota / transport**（已迁 `specs/specs/<组件>/`）：本板经 `GetNetworkInterface()` 供 `::NetworkInterface*`，是 OTA 取址/WS 建连在本板可用的前提（补录，embedded2-api §3）。
- **wake**（`specs/specs/wake/`，已迁入五件套）：一期降级桩为设计内状态（其 REQ-1/6），二期在本板组件内接入。
- **qemu**（`specs/specs/qemu/`，已迁入五件套）：仅 `partitions.csv` assets 同名契约与本板联动（AC-8）；QEMU 无 WiFi，本板行为不可由其代验。
- **font-render / clock-theme / digital-human**（已迁）：显示输出通道消费点（AC-14），符号真源在各组件 plan。

## 6. 变更记录

- 20261020_board-waveshare-amoled-175c 自旧 `design.md`（设计概述 + 契约 C1~C9 + 测试计划 TP-1~5 + 偏差①~③）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，板级实现契约与接口面对端归 `embedded2-api.md`，Kconfig/引脚/分区/镜像归 `data-model.md`，验证与烧录命令归 `quickstart.md`；并**按当前实现对齐**：REQ-3/4 判定与重连职责上移口径修正（偏差⑤）、配网协同与显示通道等现状能力补录（偏差⑥⑧）、镜像工具形态修正（偏差⑦）、占位设备如实登记。设计口径变更点逐条见 `embedded2-api.md` 偏差段。
