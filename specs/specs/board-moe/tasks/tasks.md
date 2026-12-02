# 任务清单：board-moe（在途）

## 20261101_task-launcher
本需求目标：把本组件既有 2 个任务创建点经 framework 统一任务门面（TaskLauncher::Launch）创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（机制本体见 framework/specify/spec.md F-9，迁移基线见 framework/specify/design.md §5.2）。本组件 F/AC 正文不改动。

本需求独立验证：构建通过且 `test/boot/check_task_caps.sh` 收口扫描零命中（本组件创建点已非白名单外直接调用）。

- [x] T1 功能：迁移本组件 2 个任务创建点经 TaskLauncher::Launch（原值平移：moe_wake（8192B/优先级5/不绑核/PSRAM，moe_wake.cc:78-80）、moe_touch（3072B/优先级4/不绑核/内部，moe_touch.cc:99））
  - 输入: framework `task/include/task_launcher.h` Launch 签名 + design §5.2 基线表对应行；输出: 2 处改走 Launch、参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变（含 ota 静态栈特例保留原创建形态、仅经门面登记）；验收点: ↔ framework AC-74, AC-79；文件范围: 允许 components/board_moe/moe_wake.cc、components/board_moe/moe_touch.cc（路径以实际仓库为准，实现前核对）；验证命令: `idf.py build` + `bash test/boot/check_task_caps.sh`
  - 依赖: framework/T3

依赖顺序：framework/T3 → T1

## 历史归档：批次台账（2026-10-13 ~ 2026-11-01，master 侧已闭环工作）[converged]

> 合并留痕：以下为 master 侧原 tasks.md 台账整体归档（批次 1 / 复核批次 / 20261101_te-revert），内容原样保留、不再维护；在途工作以本文开头「任务清单（在途）」为准。

> **测试追溯指针**：本清单验收点中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `spec/` 与 `plan/`；需求级交付留档在 `specs/changes/20261020_board-moe/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。历史轮 T1~T11/R1~R8 为旧 `tasks.md` 原号留档（旧编号体系即组件内唯一）；迁移轮起本组件新任务续用 T12+。

## 历史轮归档（2026-10-13 ~ 2026-10-14，旧四文件时代的已闭环工作）[converged]

> 旧 `specs/board-moe/tasks.md` 按批次的清单原样归档于此（原号、原勾状态、原〔REQ/AC〕绑定），证据细节见 `specs/changes/20261020_board-moe/20261020_board-moe_report.md` 与 `review/review.md`。

### 批次 1（当前批 = 选板 + 配置 + 显示 + 音频，2026-10-13）

- [x] T1 落 spec 三分文件（requirements / design / spec / tasks）〔REQ-1…REQ-9〕
- [x] T2 `include/config.h`：按 `board_pins.json` 写死 `BOARD_*` 引脚与硬件常量〔REQ-3 / AC-4〕
- [x] T3 `CMakeLists.txt` + `idf_component.yml`：板级源注册、依赖声明（esp_lcd / esp_mm / esp_codec_dev）、WHOLE_ARCHIVE〔REQ-1〕
- [x] T4 `partitions.csv` + `sdkconfig.defaults`：16MB Flash / assets 分区 / Octal PSRAM〔REQ-4 / AC-9〕
- [x] T5 `include/moe_devices.h`：各设备适配器声明（D4 显示 / D5 音频）〔REQ-5 / REQ-7〕
- [x] T6 `moe_display.cc`：GC9B72 裸 panel_io 驱动（61 条初始化表保序 + PSRAM 32B 对齐帧缓冲 + 分块送显）〔REQ-5 / REQ-6 / AC-6 / AC-7〕
- [x] T7 `moe_codec.cc`：ES8311 + ES7210（I2C + I2S + PA/AUDIO_SEL GPIO）〔REQ-7 / AC-8〕
- [x] T8 `moe_board.cc`：板级聚合 + `GetBoardType()` + `FRAMEWORK_DECLARE_BOARD`〔REQ-2 / AC-3〕
- [x] T11 `main` REPL 依赖条件化：`main/CMakeLists.txt` 自探测选中板并条件纳入 REPL 源 / `board_qemu` 依赖 + `XIAOZHI_BOARD_QEMU_REPL` 宏；`application.{h,cc}` / `xiaozhi_app.{h,cc}` 加宏守卫〔REQ-10 / AC-10〕
- [x] T9 验证：`XIAOZHI_BOARD=moe idf.py -B build_moe build` 通过（日志 `BOARD = moe (components/board_moe)`）+ 默认 `qemu` 回归 build 通过〔AC-1 / AC-2 / AC-10〕
- [x] T10 收敛：偏差回写 `design.md`（3 条），changelog 留痕
- VERIFY（2026-10-13）：AC-1~AC-10 全 PASS（构建级 + 结构级，明细 `.loop-state.json`/`review` 首轮节）。

### 复核批次（2026-10-14，仅静态核对 + 构建验证，未接硬件）

- [x] R1 引脚逐项核对：`config.h` vs `board_pins.json`（权威）→ 22 项全等；SPI 20MHz / ES8311 0x18 / ES7210 0x40 / IMU 0x6B / 360×360 / PA 高 / AUDIO_SEL 低 一致
- [x] R2 GC9B72 上电初始化表逐条比对：本工程 61 条 vs 原始工程 `gc9b72_t210b10.c` 61 条 → 完全一致（含 `0x3A=0x05`、`0x11`/`0x29` 各延时 20ms）
- [x] R3 修「切板后板级 defaults 被旧 sdkconfig 压住」：非 qemu 板改用 `sdkconfig_<BOARD>`（工程根 CMakeLists）〔→ 迁移轮升格 AC-14〕
- [x] R4 修「独立 sdkconfig 缺工程级开关」：4 项固化进主 `sdkconfig.defaults`〔→ AC-14〕
- [x] R5 修「OTA 槽余量不足」：`partitions.csv` 对齐既有板（ota 0x420000 / assets @0x860000 0x7A0000）〔→ data-model §4〕
- [x] R6 修「帧缓冲直取越界」：`GetFramebuffer()` 恒返回 nullptr〔→ 迁移轮 AC-12，理由改写 D-2〕
- [x] R7 复核生效配置：`sdkconfig_moe` = moe 分区表 + 16MB + OCT 80M + CLK30/CS26（与既有真机板同）；qemu 侧配置未受影响
- [x] R8 重新验证：moe build PASS + qemu 回归 build PASS
- VERIFY（2026-10-14）：复核轮全绿（构建双 PASS + 静态核对全等），遗留项转后续批次。

### 旧批次 2/3 计划项（当时未执行、未立 REQ）→ 原样转入下方「未闭环与下轮目标」，不再以勾选任务承载。

## 20261020_board-moe 结构迁移 + 实现对齐 [converged]

- [x] T12 二进制附件复制：`specs/board-moe/MOE-CAT_XD_产品规格书_V1.3_主板原理图更新版.docx` 原样字节复制至 `specs/specs/board-moe/artifacts/`（源文件留原位，旧目录删除由主会话收口）。验证：`stat -c%s` 双 601984 字节 + `md5sum` 全等（5c15543d…0cb8）。〔← 20261020_board-moe〕
- [x] T13 五件套落位：`spec/`（spec.md F-1~F-5 + 契约不变量 + 未闭环候选 + P-1/P-2 + 基线/约束；unittest.md TP-1~15；checklists.md 历史 CHK 摘要 + 迁移占位）+ `plan/`（plan.md / data-model.md / quickstart.md / checklist.md / embedded2-api.md）+ 本 tasks + `review/review.md` + `.loop-state.json`。〔← 20261020_board-moe〕
- [x] T14 实现对齐核实（代码为事实源逐项 grep/read）：REQ-1~10/AC-1~10 全部对位现码（`components/board_moe/**` 8 文件 + 工程根/main 联动点）；漂移 6 处修正（D-1 分块送显 / D-2 帧缓冲契约理由 / D-3 原语清单 / D-4 表前置收尾 / D-5 REPL 守卫演进 / D-6 配置隔离升格）；补录 4 项入册（AC-11~14，B-1~B-4）；未闭环候选 8 项如实登记（网络/IMU/触摸/RGB/电源/按键归一/数字人真机渲染/实机运行级）。〔← 20261020_board-moe〕
- [x] T15 迁移自检：REQ-1~10 全量映射 F-1~F-5（映射表见 spec.md 开头）；AC-1~10 原号零变更 + 新增 AC-11~14；TP-1~15 每条 AC ≥1 TP、每条 TP 回链 AC；命令归 quickstart、符号归 plan（F 正文无实现符号）；framework 交叉引用写全路径、REQ 编号对账差异记观察项不擅改。〔← 20261020_board-moe〕
- [x] T16 静态复跑：quickstart §3~§6 结构断言迁移轮全 PASS（板型名/守卫四点/表条数 61/对齐分配与分块常量/音量与容错断言/sdkconfig_moe 关键项/主 defaults 四开关）；构建级（§1/§2）与实机级（§7）**未复跑/未执行**（并行批次禁构建 + 无实物），状态双轨记 spec 汇总表。〔← 20261020_board-moe〕
- 收口移交主会话（不在本组件任务范围，仅登记）：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引改指新路径；旧 `specs/board-moe/` 四文件 + `.loop-state.json` + docx 原位处置。

## 20261021_sleep-mode 睡眠模式（板级前置：分区几何 + PWM 背光）

本需求目标：为睡眠资产腾出 assets 分区空间，并提供 `brightness` 命令所需的 0..100 级背光调节落点。
本需求独立验证：moe 板构建退出码 0 + 分区表几何与 quickstart 断言一致 + 背光 PWM 调用点静态命中。

- [ ] T25 分区表几何调整：`components/board_moe/partitions.csv` 改 ota_0/ota_1 各 `0x300000`（ota_0 起 0x20000、ota_1 起 0x320000）、assets `0x9E0000`（起 0x620000），挂载标签 `assets` 与双 OTA 不变；文件头注释补「睡眠资产腾位 + 首次必须整片烧录、OTA 不能跨表升级」。输入：sleep 组件资产清单（约 765KB）；输出：新几何分区表；不变量：总容量不超 16MB 末址 0x1000000、assets 标签不变；验收点：↔ sleep/F-1（资产可装载）、TP-X2；文件范围：允许 `components/board_moe/partitions.csv`、其注释与 `sdkconfig_moe` 相关项；验证命令：`XIAOZHI_BOARD=moe idf.py build`（含 assets 镜像生成不超容）。依赖：sleep/T-2
- [ ] T26 PWM 背光实现：显示设备以 LEDC PWM 驱动背光线（GPIO2），`0..100` 线性映射占空比、默认 100，并覆写框架亮度设置入口（框架侧默认空实现）。输入：亮度值 0..100；输出：占空比写入；不变量：不得破坏既有 `SetBacklight(bool)` 开关语义与背光初始化时序（`Init` 内点亮）；验收点：↔ AC-17、UT-18；文件范围：允许 `components/board_moe/moe_display.cc`、`components/board_moe/include/moe_devices.h`、`components/framework/device/display.h`（仅加虚方法默认实现）；验证命令：`XIAOZHI_BOARD=moe idf.py build` + quickstart §6 静态断言。依赖：无

依赖顺序：T25 → sleep 资产装载；T26 可并行（文件不重叠）

## 20261025_net 网络设备（D6 Wi-Fi：STA + 配网热点 + 扫描）

本需求目标：本板提供网络设备，解除「无网络设备 → 配网/OTA/主题下载/SNTP 校时全部降级」的现状（时钟态因此长期显示 no time）。
本需求独立验证：moe 板构建退出码 0 + 网络能力符号断言 + 实机（无凭据进配网态 / 有凭据联网并完成 SNTP 校时）。

- [x] T27 声明与聚合：`include/moe_devices.h` 增 `WifiNetworkDevice`（与 1.75C 板同构：配网六能力 + 底层网络接口 + STA 主链路私有方法/状态）；`moe_board.cc` 持成员、`Init()` 建网络、`Poll()` 轮询、覆写 `GetNetwork()`；`CMakeLists.txt` 增 `esp_wifi` / `esp-ml307` 依赖。输入：框架 `NetworkDevice` 接口面；输出：板级网络设备装配；不变量：不改 framework、不改既有两板、不引 main 头；验收点：↔ REQ-12 / AC-18 / AC-19；文件范围：`components/board_moe/**`；验证命令：`idf.py build`。依赖：无
- [x] T28 实现：新增 `moe_network.cc`（无线栈底座幂等 / 凭据驱动 STA / 事件→链路事实（含 reason 分类）/ 连接总超时 / APSTA 配网热点启停 / 阻塞扫描 / 失败原因文案）。输入：NVS 凭据 + 无线事件；输出：链路事实事件与配网能力；不变量：初始化失败仅告警降级、不阻断显示/音频；验收点：↔ AC-18 / AC-19；文件范围：`components/board_moe/moe_network.cc`；验证命令：构建 + 符号断言。依赖：T27
- [ ] T29 验证：构建 PASS + 实机烧录（无凭据→配网态日志；有凭据→got ip/链路就绪；钟表由 no time 变为真实时间）。验收点：↔ AC-18 / AC-19；依赖：T28
  - 进展（2026-10-25）：构建 PASS；实机 PASS（`moe-net: wifi ready` → `需配网：暂不启动 STA` → `启动模式: 配网模式` → `config ap started: Xiaozhi-6C25` + `DHCP server started on WIFI_AP_DEF with IP: 192.168.4.1` + 配置页 httpd 就绪）。**剩余**：配网写入凭据 → 复核 got ip / kNetworkUp / SNTP 校时（需人工在配置页操作 WiFi）。

依赖顺序：T27 → T28 → T29

## 20261025_te-sync 整帧送显 TE 同步（防动画撕裂）

本需求目标：真机皮肤动画界面出现横向撕裂条带/残留（软件链路日志零错误、引擎单任务串行已排除软件竞态），根因为整帧直写 GRAM（约 104ms/帧 @20MHz）与面板自刷新扫描竞速且未接 TE 同步——启用 TE 帧起始同步送显。
本需求独立验证：moe 板构建退出码 0 + TE 静态断言（0x35 下发 / GPIO8 中断 / 送显前等待 / 超时兜底）+ 实机目视动画皮肤无撕裂（条件项，用户侧）。

- [x] T30 TE 同步送显：`moe_display.cc` 初始化收尾（0x29 后）幂等重发 0x35 0x00（0x35 已含在 61 条表内，面板持续输出 TE 脉冲、此前固件从未监听 GPIO8）；GPIO8 输入 + 边沿中断注册，ISR 释放二值信号量；`PushFrame` 开头先排空旧信号量再等 TE 帧起始（约 30ms 超时兜底：信号缺失直接送显，不阻塞不报错）。输入：TE 硬件契约（data-model LCD_TE=8）；输出：扫描同步的整帧送显；不变量：61 条初始化表本体不变、分块送显与缓存回写纪律不变、TE 缺失降级为无同步送显；验收点：↔ AC-20；文件范围：`components/board_moe/moe_display.cc`、`components/board_moe/include/moe_devices.h`；验证命令：`XIAOZHI_BOARD=moe idf.py build` + quickstart §5 静态断言。依赖：无
  - 进展（2026-10-25）：构建 PASS（`Project build complete`，app 0x24E9B0 / 槽余 44%）；静态断言命中（0x35 锚点 / BOARD_PIN_LCD_TE / TeEdgeHandler / kTeWaitTimeoutMs / PushFrame 排空+等待）；实机目视（动画皮肤无撕裂条带）待用户烧录确认。

## 20261101_te-revert 送显形态回退（横纹问题结论与纪律）

本轮目标：消除用户侧「钟表更新不连贯 + 画面切换时明显横条纹」。结论：**问题不在撕裂**，三轮尝试
（分片 + 片级 TE 对齐 / 区域级缓存回写 / pclk 20→40MHz / 底图 RGB565 有序抖动）全部未命中，且
「片级 TE 对齐」把横条从 1~2 条**放大为满屏密集横条**（画面被逐片向下推进，每片边界一条新旧分界）。
处置：**全量回退**到 20261025_te-sync 形态（整帧一次 TE 对齐 + 连续写完 + 20MHz），代码与 spec 同步回退，
仅保留现象登记与形态纪律（见 spec AC-24 / api 契约「送显形态纪律」）。真机确认：横条回到「非常小且短」，
判定为该屏 20MHz 下的物理下限（非缺陷）。

- [x] T34 全量回退送显形态改造（代码 + spec + 台账）：撤销板级 `PushRegion` / `WaitTeFrameStart` /
  `MsyncRegion` / `FlushFrameRect` 覆写与 pclk 提速，恢复最初版整帧送显；撤销应用层脏区送显与
  帧率/送显诊断日志；撤销底图抖动；spec 侧删除本轮新增的 AC / 任务 / 契约段与两条工单。
  保留他人并发改动（帧缓冲互斥 `FrameLock`、`kTaskJoinWaitMs` 1000、network 等）不动。
  验收点：↔ AC-24；文件范围：`components/board_moe/**`、`main/clock/**`、`specs/specs/board-moe/**`、
  `specs/specs/clock-theme/**`、`specs/specs/digital-human/**`、`specs/changes/changes.md`；
  验证命令：`idf.py build` + `ctest --test-dir <clock_wire>`。**状态：PASS（构建 PASS：app 0x1ff8f0 /
  槽余 49%；host ctest 8/9——`clock_pack_roundtrip` 因打包器脚本 `build_clock_theme.py` 未在仓而失败，
  与本条无关；真机目视 PASS——横条回到「非常小且短」）。**
- [ ] T35（不排期，仅登记）若日后仍要消除切换瞬间那 1~2 条分界，仅两条低风险路径：pclk 提到 40MHz
  （整帧直写 104ms → 52ms，分界持续时间减半；**未实机验证**，改回一个常量即可）或切换瞬间背光遮蔽
  （整帧写入期间关背光、写完点亮，代价是切换时黑一下 50~100ms）。两者均须先真机目视确认。

## 未闭环与下轮目标

- **V1 实机运行级（UT-15，AC-6/AC-8 运行段 + 偏差⑦复核）**：屏幕点亮、440Hz 试听、GPIO3(strapping) 启动行为——需 MOE-CAT XD 实物与烧录窗口；历史与迁移轮均未执行，不判 FAIL。
- **V2 构建级复跑**：AC-1/AC-2/AC-10 构建段迁移后未复跑（并行批次禁构建窗口，SKIPPED(build-window)）——待空闲窗口跑 quickstart §1/§2 双板构建补记。
- ~~**V3 网络批次**~~（**已立 REQ-12 / F-7**，20261025_net）：Wi-Fi STA + 配网热点 + 扫描与 1.75C 板同构，见 T27~T29。
- **V4 外设批次（追加 REQ-12~15 候选）**：IMU（QMI8658A 0x6B/WHO_AM_I 0x05）、触摸（原生电容 9/10/11）、RGB（WS2812 RMT 43）、电源（BAT_ADC/VOL_ADC 4/5 + 充电状态）。
- **V5 按键输入归一（追加 REQ-16 候选，framework REQ-31 口径）**：GPIO0 单击/长按 → 板内归一语义事件（唤起/熄屏切换等），经 `EmitInput` 板内投递；当前本板无任何输入源。
- **V6 数字人真机渲染通道（跨组件，归 `specs/specs/digital-human/`）**：本板原语已就位（BlitStrip/FlushFrame），数字人门控仍查帧缓冲直取非空——解锁改动属该组件后续条目，本板不越权改 main。
- **V7 framework 编号对账（观察项）**：板内注释引用的 REQ-12/19/23/31/38 等 framework 口径编号在 framework 组件迁移收口后复核一致性（尤其 REQ-23 双所指，见 embedded2-api §5 观察项）；纯注释卫生问题，不改行为。

## 20261025_wake-model（REQ-17 / AC-21 · assets 分区扩容）

本需求目标：本地唤醒模型资源出厂预置（跨组件 `specs/specs/wake/` REQ-23/AC-28）需 ~286KiB，原 assets 分区余量不足（差 ~16KiB）——压缩 OTA 双槽、扩容 assets。
本需求独立验证：分区表静态断言（四行取值）+ moe 构建退出码 0 + assets 镜像（含模型）生成成功。

- [x] T31 分区表调整：`components/board_moe/partitions.csv`——ota_0/ota_1 `0x420000`→`0x3F0000`（保持等大，各缩 192KiB；ota_0 结束 0x410000 恰 64KiB 对齐、无空洞）、assets `0x860000,0x7A0000`→`0x800000,0x800000`（8MiB，末端对齐 0x1000000=16MB）；表头注释同步（OTA 槽取值理由 + assets 容量依据）。输入：wake REQ-23 模型体积实测（292,609 B）；输出：扩容后分区布局；不变量：OTA 双槽等大、单槽余量（当前 app ≈2.31MiB）≈1.57MiB、Flash 末端 16MB 对齐、挂载标签不变；验收点：↔ AC-21；文件范围：`components/board_moe/partitions.csv`；验证命令：`idf.py -B build_moe build`。依赖：无
  - 进展（2026-10-25）：设计初值 0x418000/0x7B0000@0x850000 经构建实测三轮修正——① app 分区 64KiB 对齐（0x438000 非对齐致 ota_1 顺接 0x440000 与 assets 重叠，CSV Error: Partitions overlap）；② 0x7B0000、③ 0x7B8000 均差 littlefs 4KiB block 元数据（No more free space）；终版 0x3F0000 / 0x800000@0x800000，详见需求台账修订记录。
- [x] T32 构建验证：moe 构建退出码 0，分区表解析成功，assets 镜像（含 `wake_word` 模型）生成成功不超限。验收点：↔ AC-21 + wake AC-28②。依赖：T31 + wake T58。文件范围：无码改。
  - 进展（2026-10-25）：PASS——`Project build complete` EXIT=0；分区表解析 `ota_0/ota_1 @4032K`、`assets @0x800000 8M`；assets 镜像生成成功。1.75C 板构建阻断缺陷（CMakeLists 引用不存在的 `waveshare_display_bringup.cc`）已由同源 T14b（board-waveshare-amoled-175c，2026-10-25）删除该引用修复；本轮复核 `XIAOZHI_BOARD=waveshare_amoled_175c idf.py -B build_175c build` EXIT=0、产物齐全，与本需求改动无冲突。

## 未闭环与下轮目标（20261025_wake-model 增量）

- 运行级：分区表变更后**真机须全量重烧**（旧烧录镜像的分区表认知失效）；烧录后复核启动链路与唤醒模型加载（与 wake AC-28③ 同一用户侧窗口）。

## 20261025_touch-wake（REQ-14 / AC-22 · 点击屏幕触发唤醒）

本需求目标：接入原生电容触摸 TC1/TC2/TC3（GPIO9/10/11），任一「按下→释放」手势在板内归一为 `kVoiceListening`（与 BOOT 单击同向，用户裁定）广播，实现点击屏幕触发唤醒。
本需求独立验证：quickstart §9 静态断言 + moe 构建退出码 0 + 实机触摸触发唤醒（条件项）。

- [x] T33 触摸驱动接入：新文件 `components/board_moe/moe_touch.cc`（`board_moe::NativeTouchDevice : framework::TouchDevice`）+ 声明入 `include/moe_devices.h`——IDF 原生触摸驱动建控制器/三通道（BOARD_PIN_TC1~TC3）、默认滤波、初始扫描标定阈值（benchmark × 1.5%）、活动/释放回调（ISR→任务通知）、按压沿判定经 `SetOnClick` 板级注入回调广播；创建失败告警降级不阻断。输入：config.h TC 引脚常量；输出：触摸→语义归一通路；不变量：依赖方向 `main → board_moe → framework`、不新增事件/状态、无坐标输出（ReadTouch 恒 false）；验收点：↔ AC-22；文件范围：`moe_touch.cc`、`include/moe_devices.h`、`moe_board.cc`、`CMakeLists.txt`；验证命令：quickstart §9 + `XIAOZHI_BOARD=moe idf.py -B build_moe build`。依赖：无
  - 进展（2026-10-25）：落地——IDF v6 驱动为 `esp_driver_touch_sens`（touch_sens.h，S3 touch V2）；`touch_event_callbacks_t`/`touch_channel_config_t` 零初始化+赋值规避 `-Werror=missing-field-initializers`（首轮构建实测修正）。
- [x] T34 验证：quickstart §9 断言组全命中 + moe 构建退出码 0（EXIT=0，app 0x251800 / 槽余 41%）+ 默认板（工程根 BOARD=moe）回归 EXIT=0 + 工厂唯一 `CreateBoard` T 单符号；实机点击屏幕触发唤醒归用户侧（条件项）。验收点：↔ AC-22 PASS（结构+构建级）。依赖：T33。

## 20261025_touch-triple（防误碰 · 连续三击才触发）

本需求目标：点击屏幕触发唤醒改为**连续三击**才归一广播（相邻间隔窗口内、单点/双击不触发），规避误碰。同源追加（REQ-14/F-8/AC-22 行为修正，不改需求编号）。
本需求独立验证：quickstart §9 三击断言 + moe 构建退出码 0 + 实机连续三点击触发唤醒（条件项）。

- [x] T35 三击判定：在 `moe_touch.cc` 触摸检测任务中，原「按压沿→直接广播」改为经 `RegisterClick()` 累计点击（成员 `click_count_`/`last_click_us_` + `kTripleClickWindowUs` 窗口常量）；相邻点击间隔超窗口则重置计数，累计 3 次才调 `on_click_` 广播 `kVoiceListening`；`include/moe_devices.h` 补声明与成员。输入：T33 已有按压沿判定；输出：三击触发、单点/双击不触发；不变量：依赖方向/不新增事件状态/降级口径不变；验收点：↔ AC-22（三击口径）；文件范围：`moe_touch.cc`、`include/moe_devices.h`；验证命令：quickstart §9 + `XIAOZHI_BOARD=moe idf.py -B build_moe build`。依赖：T33
  - 进展（2026-10-25）：落地——`RegisterClick()` 累加点击（窗口 500ms），MOE 构建 EXIT=0，§9 三击断言命中（RegisterClick/click_count_/last_click_us_/kTripleClickWindowUs）。
- [x] T36 验证：quickstart §9 三击断言命中 + moe 构建 EXIT=0（app 0x251800 / 槽余 41%）；实机连续三点击屏幕触发唤醒、单点/双击不触发归用户侧（条件项）。验收点：↔ AC-22（三击口径）结构+构建级 PASS。依赖：T35。
  - 进展（2026-10-25）：实机首启观察（用户侧日志）：`moe-touch: native touch ready (TC1/TC2/TC3 = GPIO9/10/11)` 三通道创建+标定成功，系统正常 Booting→Clock→绑定模拟，无崩溃/panic；日志中 `device reports readiness to read but returned no data` + `USB_UART_CHIP_RESET` 为**主机侧 monitor 多实例占用/USB 掉线**（观察工具问题，非固件），ES8311 I2C nack / MoeWake err=262 为已登记的音频未接入缺口（spec 已标注，不影响三击归一广播）。**剩余**：实机三击是否生效待加埋点后复核（见 T37）。
- [x] T37 调试埋点（豁免建 spec：仅定位问题、不改功能行为/契约，可随时删）：`moe_touch.cc` 三击判定链路加 INFO 埋点——`press edge` / `release edge` / `click N/3 登记` / `click window expired (间隔ms > 阈值ms)，计数重置` / `triple-click fired -> emit kVoiceListening`，便于实机判定三击是否生效与误碰来源。文件范围：`moe_touch.cc`；验证命令：`XIAOZHI_BOARD=moe idf.py -B build_moe build`（EXIT=0）。依赖：T35
  - 进展（2026-10-25）：落地，构建 EXIT=0；日志 tag `moe-touch`。

## 20261025_dma-degrade（AC-23 / TP-19 · 送显低内存/DMA 失败降级测试闭环）

本需求目标：把 AC-23/TP-19（送显路径在内部 DRAM 紧张 / SPI DMA 失败时优雅降级——中转块分配失败→`usable_=false` 不崩溃、块推送失败→break 不卡死看门狗、DMA 源恒为内部 SRAM 中转块不直交 PSRAM）落成**真实可执行的错误注入测试**，补上本次故障暴露的"资源约束/错误注入"测试盲区（呼应 implement / converge / plan skill 新增的「错误注入 + 资源约束」强制纪律）。本需求为 `board-moe` 组件内同源增量，spec 侧 AC-23/TP-19 已落盘（先改 spec 再改码，顺序铁律）。
本需求独立验证：moe QEMU 集成测试（`-DBUILD_TESTS=1` + fork QEMU）注入内存/外设失败，断言降级成立且不触发 `task_wdt`；构建退出码 0。

- [ ] T38 可注入封装（若需）：`moe_display.cc` 把内部 SRAM 中转块分配（`heap_caps_aligned_alloc(32,…,INTERNAL|8BIT)`）与块送显（`PushPixels`/SPI DMA）抽为可 mock 的弱符号/wrapper（如 `MoeAllocateRefreshBlock()` / 经 `panel_io_` mock），使测试能在目标环境注入失败而**不改生产行为**。输入：现 `Init`/`PushFrame` 分配与送显点；输出：可注入封装；不变量：生产调用语义不变、DMA 源恒为 `refresh_block_`（不直交 PSRAM）、`BlitStrip` 只写 fb_；验收点：↔ AC-23 + embedded2-api 送显失败语义；文件范围：`components/board_moe/moe_display.cc`、`components/board_moe/include/moe_devices.h`；验证命令：`XIAOZHI_BOARD=moe idf.py -B build_moe build`。依赖：无
- [ ] T39 错误注入集成测试：新增 `test/board_moe/test_display_dma_fail.cc`（QEMU 集成测试，ESP-IDF Unity + `-DBUILD_TESTS=1` + fork QEMU）——① mock 中转块分配返回 nullptr → 断言 `Init` 返回 `ESP_ERR_NO_MEM`、`usable_==false`、后续 `PushFrame` 安全跳过（不崩溃、不触发 `task_wdt`）；② mock `PushPixels`/SPI DMA 返回失败 → 断言当前帧 break、不重试死循环、无 `task_wdt` 触发；③ 符号断言 `BlitStrip` 输出恒经帧缓冲、`PushFrame` DMA 源恒为 `refresh_block_`（无 PSRAM 直交）。输入：T38 封装点 + AC-23/TP-19；输出：可运行注入测试；不变量：仅测试侧 mock、不降生产行为；验收点：↔ AC-23 / TP-19；文件范围：允许 `test/board_moe/test_display_dma_fail.cc`、复用 `moe_display.cc` 封装点；验证命令：`XIAOZHI_BOARD=moe idf.py -B build_moe build -DBUILD_TESTS=1` 后 fork QEMU 跑该 Unity 用例（QEMU 端口避开用户占用的 5555/5557，用 5590 段）。依赖：T38

## 20261028_specs-rewrite
- [x] 落盘结构重写：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md（自 embedded2-api.md 改名））；unittest.md 按 IP/IT 改写；api/ui 前缀统一为子工程目录全名；引用路径全部改写；内容与判据零变更。
- 说明：spec/testpoints.md 的 TP 映射并入 integration-test.md（含 TP-19）；两个 *_report.md 与 changes 台账不一致移入 review/appendix_*；上轮遗留临时脚本 _tmp_migrate_20261028.py 已删除；artifacts/ 原样保留。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。

## 20261124_self-echo-loop 板级三案（门槛 / 恢复窗 / 相关峰值查询 / 日志纪律）
本需求目标：board-moe 四项增量——校准采纳门槛 0.30→0.50（AC-25 修订）、静默增益恢复窗 2000ms（AC-26）、最近批次互相关峰值查询接口（AC-165 对端）、采集热路径日志纪律（AC-27）；服务端与固件应用侧归 xiaozhi-service 分节 T63~T68。
本需求独立验证：host 单测（门槛常量 / 恢复窗守卫纯函数 / 相关峰值接口）全绿 + XIAOZHI_BOARD=moe idf.py -B build_moe build 退出码 0；真机 wdt 不复抓 / 播完 2s 内无 37.5dB 恢复日志为运行级条件项。
- [x] T40 校准采纳门槛收紧（↔AC-25 修订）：moe_devices.h:266 kRefCalAcceptCorr 0.30f→0.50f（DEC-B1 已裁定），注释补 20261124 修订缘由。不变量：校准算法本体（搜索窗/步进/限幅/冷却窗）零变更；文件范围：允许 components/board_moe/include/moe_devices.h，禁改 moe_codec.cc 校准算法；验证命令：XIAOZHI_BOARD=moe idf.py -B build_moe build 退出码 0 + grep 常量。依赖：无
- [x] T41 静默增益恢复窗守卫（↔AC-26，先写先红）：恢复判据扩为「静默命中 AND 距播报结束 ≥ kMicDuckRecoverHoldUs(2000ms)」——StopOutput 记 last_output_stop_us_，Read 恢复分支（moe_codec.cc:365-380）加守卫；判据抽纯函数 ShouldRecoverMicGain(now_us, last_write_us, last_output_stop_us) host 可测。不变量：降档触发与播报期降档语义零变更、Write 侧启动检测（:486）零变更；文件范围：允许 components/board_moe/moe_codec.cc、components/board_moe/include/moe_devices.h、test/codec/；验证命令：host ctest（codec 组）+ moe 构建退出码 0。依赖：无
- [x] T42 相关峰值查询接口（↔AC-26/AC-165 对端）：CalibrateRefDelay 既有互相关计算按 Read 批次滚动更新 last_echo_corr_peak_（atomic float）+ 方法 LastEchoCorrPeak()；无参考/未播放返回 0（应用层语义＝放行）。不变量：校准采纳分支（:558）零变更、不新增算法、atomic 线程安全；文件范围：允许 components/board_moe/moe_codec.cc、components/board_moe/include/moe_devices.h；验证命令：moe 构建退出码 0。依赖：无
- [x] T43 采集热路径日志纪律（↔AC-27）：[MIC] 统计窗 5s→30s（新常量 kMicStatWindowUs）、ESP_LOGI→ESP_LOGD、统计行补 mic_slot 当前声道；Read() 正常返回路径零新增阻塞调用。不变量：Read 采集语义与返回值零变更、统计口径不变；文件范围：允许 components/board_moe/moe_codec.cc、components/board_moe/include/moe_devices.h；验证命令：moe 构建退出码 0 + grep 统计窗常量。依赖：无
- [x] T44 板级单测与构建验证 + IT-6 回填：test/codec/ 新增 host 用例（①门槛 0.50 在位且采纳分支以之为准 ②ShouldRecoverMicGain：静默<窗不恢复 / 静默≥窗且距播报结束≥2000ms 恢复 / 句间停顿 1.2s 不恢复 ③LastEchoCorrPeak 无信号返回 0）；moe 构建退出码 0；测试类回填 integration-test.md IT-6。文件范围：允许 test/codec/、specs/specs/board-moe/specify/integration-test.md（回填段）；验证命令：host ctest（codec 组）+ moe 构建。依赖：T40, T41, T42, T43
- 可并行组：{T40}；T41/T42/T43 同文件 moe_codec.cc 串行；依赖顺序：T40 ∥ (T41→T42→T43) → T44

## 20261128_speaking-half-duplex-wake 播报期退出 AEC/参考回环
本需求目标：播报期停参考回环写入与 mic ducking、让位板级 wake 独占 mic，校准/增益资产保留
本需求独立验证：播报期无 ref_ring 写入与 24dB 降档日志；host mic_gain 用例全绿、moe 构建绿
- [x] T45 播报期停参考回环写入 + mic 维持常规增益——`moe_codec.cc` 的 `Write()` 中 `ref_ring_` 写入按 playing 门控停止、播报期不降 mic 增益（24dB duck 不触发）以保障裸麦 wake 检出；AC-25/26/27 常量与纯函数资产保留不删（↔AC-170/174）。不变量：`Read()` 采集语义与返回值零变更、AC-27 热路径纪律不回归、DAC/ADC 初始化解耦不变；文件范围：允许 `components/board_moe/moe_codec.cc`、`components/board_moe/include/moe_devices.h`；验证命令：moe 构建 + 静态 grep（播报期门控分支在位）；依赖：无
- [x] T46 增益门控核验（验证方式调整：播报期不 duck 无新纯函数、改静态断言）——静态 grep `moe_codec.cc` Read 恒 `kMicAnalogGainDb`、无 ducking 调用点；既有 `test/codec/test_mic_gain_gate.cc` 纯函数与 AC-25 校准常量资产保留不改（资产化口径，↔AC-174）。文件范围：允许 `test/codec/test_mic_gain_gate.cc`；验证命令：`./test/run_all_host_tests.sh codec` + moe 构建；依赖：T45
- 依赖顺序：T45→T46

## 20261128_wake-stop-race 唤醒启停并发根治（AC-28 / 对端 AC-175）
本需求目标：moe 真机播报期 `StopDetection → eTaskGetState(task_)` 断言崩溃根治——启停同互斥临界区、句柄有效性不变量、超时分支回收
本需求独立验证：moe 构建 EXIT=0 + 静态断言（互斥覆盖 + null 守卫 + 超时删除）+ 真机播报期高频启停无断言（运行级条件项）
- [x] T47 启停互斥 + 句柄有效性不变量（↔AC-28）：`moe_wake.cc` 的 `MoeWakeDevice::StartDetection`/`StopDetection` 全程加互斥（`SemaphoreHandle_t` 递归互斥，Init 创建、在 Stop 内部不递归调用自身），`running_` 翻转与 `task_` 写入/回收同临界区；`eTaskGetState(task_)`/`DeleteWithCaps(task_)` 前加 `task_ != nullptr` 守卫，等待挂起循环设超时上界（如 1s）防句柄失效后无限等。不变量：对外接口签名/返回语义零变更、`CaptureTask` 先 Give 后 Suspend 握手不变、`running_==true ⇒ task_` 有效在册；文件范围：允许 `components/board_moe/moe_wake.cc`、必要时 `components/board_moe/include/moe_devices.h`；验证命令：`XIAOZHI_BOARD=moe idf.py -B build_moe build` EXIT=0 + 静态 grep（锁覆盖 + null 守卫 + 超时上界）。依赖：无
- [x] T48 超时分支回收任务（↔AC-28）：Stop 的 1s 超时分支补 `framework::task::DeleteWithCaps(task_)` 回收活任务后 `task_ = nullptr`，不得只置空遗留；确认 `codec_->StopInput()` 与缓冲释放在两分支都执行。不变量：删除走门面（先 Unregister 后删）、不重复删除、CaptureTask 自挂起语义不变；文件范围：同 T47；验证命令：moe 构建 + 静态 grep（超时分支含 DeleteWithCaps）。依赖：T47
- [x] T49 静态断言测试 + 构建回填（↔AC-28 / 对端 AC-175）：新增/复用 test/ 静态检查（`test/boot/check_task_caps.sh` 增规则：moe_wake 启停函数体含互斥守护与 eTaskGetState 前 null 守卫 + 超时分支删除）+ moe 构建全绿。文件范围：允许 `test/boot/check_task_caps.sh`、`specs/specs/board-moe/specify/integration-test.md`（无新 IP/IT，仅静态断言锚点登记）；验证命令：`bash test/boot/check_task_caps.sh` + moe 构建。依赖：T47、T48
- 依赖顺序：T47→T48→T49；代码落点：`xiaozhi-esp32-moe` worktree（分支 `xiaozhi-esp32-moe`），文档落主干组件目录
