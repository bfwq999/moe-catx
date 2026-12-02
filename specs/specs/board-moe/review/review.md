# review.md — board-moe 代码审核与验证留档（按需求 ID 分节）

> **测试追溯指针**：本留档中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此（依据旧 `specs/board-moe/.loop-state.json` 与 `spec.md` changelog 逐轮留档）；组件现状以 `spec/` 与 `plan/` 为准。命令判据见 `plan/quickstart.md`。

## 首轮：选板 + 配置 + 显示 + 音频（REQ-1~9 → F-1~F-5，2026-10-13）

- **AI 初审**：`XIAOZHI_BOARD=moe idf.py -B build_moe build` 退出码 0，日志 `BOARD = moe (components/board_moe)` + `Project build complete`（AC-1）；默认 qemu 回归构建 0（AC-2）；板型名 `moe-cat-xd` + `FRAMEWORK_DECLARE_BOARD`（AC-3）；`config.h` 引脚与外部网表核对文件逐项对齐（AC-4）；61 条初始化表保序、PSRAM 32B 对齐帧缓冲 + 分块送显（AC-6/AC-7）；ES8311/ES7210 通路与 PA/AUDIO_SEL 电平（AC-8）；assets 分区 + 16MB/Octal PSRAM 配置（AC-9）。
- **中途追加（同日「二」）**：实现期暴露 main 无条件链接 board_qemu（REPL）→ 选中 moe 时 `CreateBoard()` 多重定义——用户裁定回本 spec 追加 REQ-10/AC-10 条件化，不另开 spec（属同域选板机制缺口）。落地后 AC-10 PASS：非 qemu 板无多重定义、qemu REPL 注册保留；AC-5 范围按偏差①调整复述。
- **偏差留痕（旧 design §7①②⑧）**：main 条件化与 cmake 首遍自探测机制；`es7210_codec_cfg_t` 字段按实头文件改写。
- **未做如实登记**：实机点亮/音频试听（无实物；QEMU 无 GC9B72/ES8311 不可代验）→ 后续批次。

## 复核轮：静态核对 + 构建验证（2026-10-14，未接硬件）

- **AI 初审**：引脚**逐项**比对 board_pins.json——22 项全等（0 不一致）；SPI 20MHz/双 codec 地址/IMU 0x6B/360×360/PA 高/SEL 低全部一致；GC9B72 初始化表**逐条**比对原始工程——61=61 完全一致（含 0x3A=0x05、0x11/0x29 各延时 20ms）。
- **发现并修 4 项参数/配置缺陷（旧偏差③~⑥，本迁移轮分别升格 AC-14/AC-14/data-model §4/AC-12）**：
  1. 切板后板级 `sdkconfig.defaults` 被旧 sdkconfig 压住（实测分区表仍指 board_qemu）→ 非 qemu 板按板 `sdkconfig_<BOARD>` 隔离；
  2. 独立 sdkconfig 缺工程级开关 → 链接失败（`uxTaskGetSystemState`）→ 4 项固化主 `sdkconfig.defaults`；
  3. OTA 槽 0x3f0000 余量仅 ~0.36MiB → 对齐既有板扩 0x420000、assets @0x860000/0x7A0000；
  4. 帧缓冲直取会被数字人按 32bpp 越界写 → `GetFramebuffer()` 恒 nullptr（其前提与连带链路本迁移轮按现码改写，见 D-2）。
- **重验**：moe build PASS（`BOARD = moe` + `SDKCONFIG = sdkconfig_moe` + assets 行解析 + app ≈3.58MiB < 槽 4.125MiB）；qemu 回归 PASS（配置未受影响）。
- **仍受限（转未闭环）**：数字人真机渲染通道未打通；网络/IMU/触摸/RGB/电源/按键归一未接入；实机点亮与试听未做。
- **人工终审（历史轮）**：`.loop-state.json` 置 `step: converge / status: review`，AC-1~AC-10 全 PASS 留痕；未推进 done——后续批次与运行级未闭环。

## 20261020_board-moe 结构迁移 + 实现对齐（2026-10-20）

- **AI 初审**：
  - 五件套齐套（spec F-1~F-5 + 未闭环候选 + P-1/P-2 + 基线/约束、unittest TP-1~15、checklists 占位；plan 五份；tasks 历史轮原号归档 + T12~T16；本 review；`.loop-state.json`）+ artifacts 复制件（docx 601984B 双端字节一致、md5 全等）；REQ-1~10 全量映射 F-1~F-5，AC-1~10 原号零变更，新增 AC-11~14。
  - 对齐核实（代码为事实源，grep/read 复跑）：现码 `components/board_moe/**` 与历史验收全部对位；**漂移 6 处**按现码修正文本（D-1 送显 16 行分块非逐行、D-2 帧缓冲不暴露理由改写并升格 AC-12、D-3 显示原语清单补全、D-4 初始化表前/收尾命令精确化、D-5 REPL 守卫已由 CONFIG 符号演进为宏+两段探测、D-6 配置隔离从缺陷修复升格常驻契约 AC-14）；**补录 4 项**（AC-11 音量应用点、AC-12 不暴露契约、AC-13 采集容错与增益、AC-14 配置隔离与工程级开关——B-4 assets 镜像链联动登记 data-model）；**未落地 8 项**如实登记（spec 未闭环候选节，tasks V1/V3~V6 承载：网络、IMU、触摸、RGB、电源、按键输入归一（framework REQ-31 口径）、数字人真机渲染（跨组件）、实机运行级）。
  - 交叉一致性：framework 引用全路径 `specs/specs/framework/`（迁移进行中，旧目录 `specs/framework/` 仍在）——本板不持选板/输入归一机制定义，REQ-31 口径按现码 `device/board.h` 实况引用；发现的编号双所指（REQ-23 在 board-dev.md 与 framework requirements 所指不同）记观察项 V7，不擅改注释。`specs/board-waveshare-amoled-175c` 旧目录引用注「迁移进行中」。
  - 状态口径：旧 `.loop-state.json` status=review（step=converge）与 spec.md 头 status=implementing 并存——迁移后统一 **implementing**（板级台账整体仍有未闭环候选与运行级未跑；review 判定语义并入本文件各轮留档，与新规范样板同构）。
- **静态复跑**：quickstart §3~§6 全 PASS；§1/§2 构建级与 §7 实机级**未复跑/未执行**（并行批次禁构建 + 无实物），记 SKIPPED(build-window)/条件项，不伪造。
- **遗留（转 tasks 未闭环节）**：V1 实机、V2 构建复跑、V3~V5 设备与输入批次、V6 数字人渲染跨组件、V7 framework 编号对账。
- **人工终审**：待用户复核本迁移（结构重切 + 六处口径对齐 + 四条补录；除文本对齐外需求语义无变更、未动固件代码）。

## 20261025_net 网络设备（D6 Wi-Fi）（2026-10-25）

- **AI 初审**：
  - 本轮起因：真机启动日志 `app: 启动模式: 非配网模式（无网络设备，跳过配网停留态）` + 钟面长期 `no time`（SNTP 只在 `kNetworkUp` 后启动）→ 定位本板未提供 D6 网络设备（`MoeBoard` 未覆写 `GetNetwork()`，spec 未闭环候选第 1 项）。
  - 落地：新增 `components/board_moe/moe_network.cc`（与 1.75C 板同构：无线栈底座幂等 / 凭据驱动 STA / 事件→链路事实含 reason 分类 / 30s 连接总超时 / APSTA 配网热点 / 阻塞扫描 / 失败文案 / `EspNetwork` 网络接口）；`moe_devices.h` 增声明；`moe_board.cc` 持成员并覆写 `GetNetwork()`、Init/Poll 接线；CMake `REQUIRES` 增 `esp_wifi` / `esp-ml307`。框架与既有两板零改动（AC-5 范围）。
  - 规格同步：spec 新增 F-7（REQ-12）+ AC-18/AC-19；未闭环候选「网络 Wi-Fi」划除；P-2 初始化链补「再网络」；plan/embedded2-api 增网络设备契约并纠正旧文「GetWake 不覆写」之说（早已覆写）。
- **VERIFY（2026-10-25）**：
  - 构建：`idf.py build` 退出 0（app bin 0x24E3D0，槽余 44%）。
  - 实机（`/dev/ttyACM0`，烧 app 分区）：`moe-net: wifi ready (config-ap ssid reserved = Xiaozhi-6C25, not started)` → `需配网：暂不启动 STA` → `app: 启动模式: 配网模式` → `state: Booting -> Provisioning` → `config ap started: Xiaozhi-6C25` → `DHCP server started on WIFI_AP_DEF with IP: 192.168.4.1` → 配置页 httpd `/`、`/scan`、`/save`、`/status` 就绪。
  - 判定：AC-18 / AC-19 **PASS（结构+构建+实机配网腿）**；「获 IP → kNetworkUp → SNTP 校时」腿待人工在配置页写入 WiFi 后复核，记条件项，不伪造。
- **待人工**：配置页配网一次 → 复核 got ip / 链路就绪 / 钟面真实时间。

## 20261025 显示花屏排查（2026-10-25，诊断轮）

- **起因**：clock-theme 皮肤真机背景彩色噪点（证据链与结论进度见 clock-theme 台账同名节）。
- **本组件临时改动（诊断插桩，修复后回退）**：`moe_display.cc` BlitStrip 增直推调试开关（引擎条带绕过 fb/msync/整帧推送链直接 `PushPixels` 写 GRAM）+ 直推期间 `FlushFrame` 跳过整帧推送。目的：区分「fb/cache 回写链路」与「SPI 大块写 GRAM」两个方向；不改任何正常路径行为（开关为文件内静态常量）。
- **真机操作留痕**：向 `/dev/ttyACM0` 刷诊断构建（app 分区 0x20000，esptool 直刷，未动 assets 分区）；串口确认条带数据与 QEMU 逐条一致。
- **顺带观察（与本问题无关，登记待查）**：ES8311 I2C（dev 0x18）读写全 NACK → `es8311_codec_new` 失败、音频输入/输出不可用（MoeWake err=262）。疑似硬件/总线/上电时序问题，另行排查轮处理。
- **待办**：直推构建屏幕结果（A/B）定修复方向；修复落地后回退直推调试代码并复归原 PushFrame 链路验证。

## 20261025 显示花屏根因修复：RGB565 字节序（2026-10-25）

- **结论（B 结果触发）**：直推已证明正确的条带数据仍花屏 + 文本清晰 + QEMU 正常 ⇒ 数据与竞态全部排除，嫌疑收敛到「线上的字节序」。对照原厂实机跑通工程（`moe-catx/xiaozhi-esp32-moe-cat-xd`，同屏同初始化表同引脚）：其 LVGL port 显示配置明确 `.swap_bytes = 1`——GC9B72 SPI 线上要求**大端 RGB565（高字节在前）**。
- **根因**：本工程全链路（EAF 引擎解码 / `BlitStrip` / `BlitText` / `PushFrame` block 拷贝）均为小端直发，每个彩色像素高低字节在线上颠倒 ⇒ 高频细节画面呈随机彩噪；白 `0xFFFF` / 黑 `0x0000` 交换不变 ⇒ 文本钟面（白字黑底）长期未暴露该缺陷（含 175C 若有同类彩色内容亦需复核）。
- **修复**：`moe_display.cc` `PushFrame` block 拷贝处统一 `__builtin_bswap16` 逐像素交换（fb 保持小端供 `BlitText` 同域 alpha 混合，仅上线一处交换）；直推调试开关关闭、恢复 fb 正常链路。
- **验证**：构建 PASS，待真机刷写（USB 已断开待重连）后确认彩色画面/文字均正常。
- **收尾（验证后）**：移除全部诊断插桩（clock_skin CRC/条带日志、moe_display 直推开关、board_qemu 360 临时尺寸还原 466）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md；spec/checklists.md + plan/checklist.md → specify/checklists.md（合并）；spec/testpoints.md → TP 映射并入 specify/integration-test.md（含 20261025_dma-degrade 增补 TP-19），原文件随旧目录删除；plan/data-model.md → specify/data-model.md；plan/embedded2-api.md → specify/xiaozhi-esp32-embedded2-api.md（改名）；plan/plan.md → specify/design.md；plan/quickstart.md → specify/quickstart.md；plan/unittest.md → specify/integration-test.md（IP-1~IP-5）；spec/20261021_sleep-mode_report.md、spec/20261025_wake-model_report.md → 与 changes 台账不一致 → review/appendix_* 留档；组件根 _tmp_migrate_20261028.py（上轮中断遗留临时脚本）已删除；artifacts/ 原样保留。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 224 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：上轮遗留临时脚本 _tmp_migrate_20261028.py 已删除并在 tasks 追加节登记。
