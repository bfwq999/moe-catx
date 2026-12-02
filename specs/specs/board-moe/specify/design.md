# plan.md — board-moe 公共·主纲（设计现状）

> 本文是 MOE-CAT XD 板级组件的技术主纲（"怎么做"的现状口径），只引 spec 的 F/AC 编号、不重写需求。分文件：`embedded2-api.md`（板级实现契约 + 与 framework/显示等接口面 + 偏差与对齐记录）、`data-model.md`（板级配置项 / 硬件契约 / 分区与构建期数据；无库表）、`quickstart.md`（端到端验证命令，**命令唯一落点**）、`checklist.md`（决策确认区，临时、按需求 ID 分节）。
>
> 设计前置门禁：`.speckit/constitution.md` **已存在**（跨子工程公共基线：ESP-IDF v6.0.2 / C++ / esp32s3 / 依赖方向与分层原则 / 合规红线）；子工程事实以 `xiaozhi-esp32-embedded2/AGENTS.md`（依赖方向 `main → board_<x> → framework`、声明头入 `include/`、裸名引用、板级=独立组件）+ `docs/board-dev.md`（板级组件五件套模板与设备拆分纪律）+ `docs/device.md`（设备抽象/CreateBoard 链接语义）为准——2026-10-20 迁移时点已读取核对。
>
> **宪法符合性：通过**（以 constitution.md + embedded2 AGENTS.md/board-dev.md 为基准核对；唯一有意偏离=REQ-3 写死层不设板级 Kconfig，已由 REQ-3 裁定与两既有板同款实践定稿，见 checklist.md DEC-2 与 embedded2-api 偏差记录）。

## 1. 技术上下文

| 项 | 取值 |
| --- | --- |
| 语言/版本 | C++（ESP-IDF v6.0.2，idf 版本单一真源见 constitution/embedded2 AGENTS），板级命名空间 `board_moe`，板类落 `framework` 命名空间（工厂可见性需要） |
| 目标平台 | ESP32-S3（模组 ESP32-S3-WROOM-1U-N16R8：16MB Flash + 8MB Octal PSRAM；原理图「32MB」标注与料号冲突，以 N16R8 实测为准） |
| 主要依赖 | IDF：`esp_lcd`（panel_io SPI 命令/像素传输）、`esp_mm`/`esp_cache`（PSRAM 缓存回写）、`esp_driver_i2s`（i2s_std）、`esp_driver_gpio`、`driver/spi_master`、`i2c_master`；托管组件：`espressif/esp_codec_dev` ^1.5.11（ES8311/ES7210 控制面，与原始硬件测试工程同源）；框架：`framework`（Board/DisplayDevice/CodecDevice 抽象、display_font 矢量字体引擎、FRAMEWORK_DECLARE_BOARD） |
| 存储 | 本组件**无 NVS 读写**；分区表随板（`partitions.csv` 含 assets/littlefs 供 framework::storage 挂载 `/assets`，与全工程同名约定）；引脚/常量全部构建期写死 |
| 测试框架 | 结构断言（grep 静态扫描）+ 选板构建 + 实机（条件项）；本组件无 host 单测目录（驱动胶水与 ESP 外设强耦合，可测性说明见 §4） |
| 性能目标 | 无独立量化目标（SC=N/A）；约束：SPI 像素时钟 40MHz（20261108 由 20MHz 提速——整帧送显 104ms→52ms 提数字人 fps；撕裂不敏感于速率见 AC-24，提速治流畅非治撕裂；本 PCB 信号完整性待真机确认，回退改回 20MHz）、送显单块 ≤16 行（11520B）、I2C 400kHz、I2S 16kHz/16bit 立体声、复位延时 10ms/120ms、表内延时按条生效 |
| 约束（AGENTS 红线） | ① 依赖方向 `main → board_moe → framework`，板级不引 main、框架不含板级；② 声明/实现分离：全部 .h 入 `include/`、.cc 留组件根、引用裸名；③ 每设备一个 .cc（REQ-23 纪律，真源 `docs/board-dev.md` §2，注意与 framework requirements 的 REQ-23 编号非同一所指，见 embedded2-api 对齐观察）；④ WHOLE_ARCHIVE 必加（强定义覆盖弱兜底）；⑤ 板特有内容随板组件走（选板机制 REQ-19，framework 承载） |
| 规模/范围 | 设备侧 `components/board_moe/`（8 文件：CMakeLists / idf_component.yml / partitions.csv / sdkconfig.defaults / include/{config.h,moe_devices.h} / moe_board.cc / moe_display.cc / moe_codec.cc）；联动点=工程根 `CMakeLists.txt`（选板注释 + sdkconfig 隔离）与 `main/CMakeLists.txt` + main 四文件（REPL 条件化，REQ-10 唯一授权范围）。硬件事实外部来源：产品规格书 docx（已入 `../artifacts/`）+ 原始硬件测试工程（不在仓，U-2） |

## 2. Project Structure（列全部子工程）

```
xiaozhi-esp32-event-xiaozhi/
├── specs/
│   ├── changes/20261020_board-moe/              # 需求台账（旧各轮原文分节留档 + 完成报告）
│   └── specs/board-moe/                         # 本组件五件套
│       └── artifacts/MOE-CAT_XD_产品规格书_V1.3_主板原理图更新版.docx   # 硬件参考资料原件（字节复制）
├── xiaozhi-esp32-embedded2/                     # 固件工程（唯一部署子工程）· 对应 embedded2-api.md
│   ├── CMakeLists.txt                           # 选板单一决定点 + COMPONENTS 过滤 + 选中板默认值合并 + sdkconfig 按板隔离
│   ├── sdkconfig.defaults                       # 项目级默认（含 4 项板无关必需开关，AC-14）
│   ├── sdkconfig_moe                            # 本板生效的独立构建配置产物（非手工维护）
│   ├── components/board_moe/                    # 本板板级组件（上文规模行文件清单）
│   ├── components/framework/                    # 契约对端：device/board.{h,cc}、display.h、codec.h、display_font/——契约归 framework 组件
│   ├── components/board_qemu/                   # REPL 条件化对象（本板不触达其源，仅 main 按板选择链接）
│   ├── components/board_waveshare_amoled_175c/  # 同纪律参照板（分块送显/写死层同款；其台账 specs/board-waveshare-amoled-175c 迁移进行中）
│   └── main/                                    # 联动仅 REQ-10 范围：CMakeLists 自探测条件化 + application.{h,cc} / xiaozhi/{include/xiaozhi_app.h,xiaozhi_app.cc} 守卫
└── （外部参照，不在仓）MOE_CAT_XD_HARDWARE_TEST_V1/   # 已实机跑通的原始硬件测试工程：board_pins.json 网表核对 + gc9b72_t210b10.c 初始化表 + codec 通路验证（U-2）
```

## 3. 宪法/门禁符合性核对

- 分层：全部改动落 `components/board_moe/**` + 工程根/main 的 REQ-10/AC-14 授权点；框架零改动、既有两板零改动——符合 AGENTS 依赖方向红线与 spec F-2/AC-5。
- 配置随板：板级默认值/分区表/托管依赖全部住本板组件；工程根只保留「存在才合并」逻辑；主配置不含板参数（framework REQ-12/REQ-19 口径，绑 AC-9/AC-14）。
- 复用第三方（总纲 §6.2）：codec 控制面用 `espressif/esp_codec_dev`（原始工程同源验证版本 ^1.5.11）、LCD 走 IDF `esp_lcd` panel_io + 自维护初始化表（registry 无 GC9B72 面板驱动——自绘理由与降级路线见 §4）；不自研 I2S/I2C/SPI 基础设施。
- 实机事实优先：IMU 地址、GPIO3 沿用等冲突项一律以已跑通的原始工程实测为准并留痕（AC-4/工程约束），不凭原理图缩略图臆测。

## 4. 复杂度 / 自研合理性追踪表

| 触发点 | 为什么现在需要 | 更简单方案 / 复用第三方被否的原因 |
| --- | --- | --- |
| GC9B72 裸 panel_io 自绘面板（初始化表 61 条内联 + 窗口/像素自管） | IDF/组件 registry 无 GC9B72 面板驱动组件；点亮依赖原始工程实机验证表，**保序原样下发**是硬约束，套用其它控制器默认表点不亮 | 候选 esp_lcd_panel_* 现成驱动：无该控制器（否）；引入近似控制器驱动改表：破坏「与实机跑通工程逐条一致」的可追溯判据（否）。自研面收敛在显示设备一个 .cc，命令传输仍复用 IDF esp_lcd 设施 |
| 送显走「PSRAM 帧缓冲 → 缓存回写 → 内部 SRAM 中转 → 16 行分块」 | GPDMA 直读 cacheable PSRAM 在部分板不稳定、整帧单笔要求驱动分配内部 SRAM 私有 TX 缓冲会失败——与 1.75C 板同款实测纪律 | 直接单笔整帧传输（否：驱动分配失败）；逐行传输（否：命令开销大且非现码实况——AC-7 迁移轮已按现码把「逐行」对齐为 16 行分块，D-1） |
| main REPL 条件化 cmake 两段自探测 | IDF 组件解析首遍在独立 cmake 进程执行，cache 变量/普通变量/GLOBAL property 均不可见，仅环境变量与磁盘文件可见 | 用 board_qemu 的 Kconfig 符号判板（否：切板后其 Kconfig 不再加载、旧值残留 sdkconfig 不可靠——已落地取代，embedded2-api 偏差②补记） |
| （说明项，非自研触发）本组件无 host 单测 | 显示/音频实现与 SPI/I2S/I2C 外设强耦合，AGENTS「能 host 就不 QEMU」在此不适用；QEMU 亦无 GC9B72/ES8311 模型 | 判据以结构断言 + 选板构建 + 实机条件项三轨承载（quickstart）；若后续抽「初始化表数据/送显分块计算」纯逻辑可落 test/ host 用例——列未闭环候选，非任何 AC 判据 |

## 5. 变更记录

- D-CHA-01（20261123_bargein-echo-gate/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 embedded2-api §8「参考时延校准改写策略收紧」（起播冷却窗 + 单次改写限幅 + 相关度门槛维持）· 原因：moe 真机播报期校准值连续大幅改写破坏 AEC 对齐 → 回声残留 → 应用侧 vadnet 误打断（对端 xiaozhi-service F-18/AC-144~149） · 关联 AC-25 · batchId `20261123_bargein-echo-gate-01` · 对端需求份回写：`spec.md` F-5（AC-25）；机制细节真源：`embedded2-api.md` §8。
- D-CHA-02（20261124_self-echo-loop/SPEC 增量日志）状态 `done` · 方向 需求→设计（裁定回写冻结轮） · 变更项：新增 embedded2-api §9「校准采纳门槛 0.30→0.50 修订 + 静默增益恢复窗 2000ms + 回声相关峰值跨层查询」并回写已裁定值（DEC-B1~B3 全按推荐） · 原因：moe 真机取证回声自打断死循环——增益过早恢复放大回声尾上行被服务端误识别同句重播 + 弱相关校准震荡加剧对齐失稳 + 残留峰值 25984 低于应用饱和拦截线放行误 abort（对端 xiaozhi-service F-18/AC-164~165、design §3.14）；硬件取证（DeskBot V1.1 原理图）确认无参考回环，软件校准为唯一路线 · 关联 AC-25（修订）、AC-26（新增） · batchId `20261124_self-echo-loop-01` · 对端需求份回写：`spec.md` F-5（AC-25 修订 + AC-26 新增）；机制细节真源：`embedded2-api.md` §9。
- 20261108_dh-flush-fix 真机数字人「满屏密集横条 + 表情卡顿」修复：① **撤销 board-moe `FlushFrameRect` 子矩形覆写**（外部华为云码道第二轮未经真机确认引入的局部送显，违反 AC-24 形态纪律②/静态断言「板级不覆写 FlushFrameRect」）——`PushRegion` 整帧逻辑收敛回 `PushFrame`，数字人脏区送显经框架基类退化整帧 TE 对齐（密集横条回到 AC-24 实机判定的「极小且短」1~2 条）；② SPI 像素时钟 20→40MHz（§1，治整帧送显 fps 非治撕裂，回退一行 `#define`）；③ TE 等待自适应降级（连续超时判 TE 缺失即跳过 30ms 空等）+ 命中/超时计数周期日志（供真机确认 GPIO8 TE 健康）。区域 msync 不做（整帧送显本应整帧回写）。真机目视/fps 归用户侧刷机验证（条件项）。
- 20261020_board-moe 自旧 `design.md`（§1 硬件事实表 / §2 组件结构 / §3 显示设计 / §4 音频设计 / §5 构建配置 / §6 测试计划 / §7 偏差①~⑧ / §8 后续批次）拆分迁入：技术上下文/结构/门禁/自研举证归本文件，硬件契约与配置项归 `data-model.md`，实现契约与偏差记录归 `embedded2-api.md`，验证命令归 `quickstart.md`；并**按当前实现对齐**：送显粒度（D-1）、帧缓冲不暴露升格（D-2/AC-12）、初始化表前置收尾措辞（D-4）、REPL 守卫机制取代 CONFIG 符号（D-5/AC-10 注记）、按板配置隔离与工程级开关固化升格常驻契约（D-6/AC-14）、偏差⑥前提修正（dh_display_qemu 已随数字人 V20.5 删除）。设计口径变更点逐条见 `embedded2-api.md` 偏差与对齐记录。

- 20261106_split-device-settings 批 B3（跨组件归属 ambient-light）：新增 D10 灯具适配器 `RgbLedDevice`（`moe_rgb.cc`，覆写 framework `LampDevice::SetRgb`）——`led_strip` RMT 驱动（GPIO43、GRB、max_leds=1 板级常量可配）；只执行不决策（仲裁在应用侧氛围灯状态对象），Init 失败降级不阻断；板级聚合 `GetLamp()` 暴露。验收证据归属 ambient-light 组件（IP-2/IT-2 + `idf.py build`）。

- D-CHA-03（20261128_wake-stop-race/SPEC 增量日志）状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：新增 embedded2-api §10「唤醒采集任务启停并发契约」（启停同互斥临界区 + `running_ ⇒ task_` 有效 + `eTaskGetState`/`DeleteWithCaps` 前判空 + 超时分支回收）· 原因：moe 真机播报期 `StopDetection → eTaskGetState(task_)` 断言崩溃，backtrace 经打包 worktree ELF 逐帧解析坐实；既有 AC-172/173 只约束播报期开检测、未约束并发启停句柄有效性 · 关联 AC-28 · batchId `20261128_wake-stop-race-01` · 对端需求份回写：`xiaozhi-service/spec.md` AC-175（调用方可重入契约）；机制细节真源：`embedded2-api.md` §10。
