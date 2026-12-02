# 确认区（CHK 澄清 + DEC 决策）：qemu（QEMU 运行环境 + 交互式控制台 REPL）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。
> 20261028_specs-rewrite：原 `spec/checklists.md` 与 `plan/checklist.md` 合并为本文件；历史闭环留痕见下（过程细节看 git 与 `specs/changes/20261020_qemu/`）。〔20261116_qemu-afe〕新增本需求分节（CHK-1~3 / DEC-1~3 按推荐闭环留痕，待用户 spec 确认与 ④ 复核后删）。

（暂无待澄清/待决策分节。）

## 20261116_qemu-afe QEMU 板增加 AFE（AEC 参考通道 + 播放期 barge-in）

- 状态：SPEC 已落盘；方案乙（QEMU 供参考通道 + 固件 AEC）已获用户拍板（「推荐乙，先写spec」）。下列 CHK/DEC 按 AI 推荐口径闭环回写（用户未逐条答复形态细节，采推荐落盘留痕，**供用户 spec 确认与 ④ 复核**；如需改口径按 I-4.2 回流）。本分节保留备查、随用户确认后删。

### 覆盖（CHK）
- [x] CHK-1 AEC 参考信号来源（QEMU 无功放回环 ADC 通道）？
  推荐：QEMU 侧旁路参考——play PCM「写向宿主」时刻旁路进 ref 历史缓冲，与 mic 采集按时间戳配对交织 `[mic,ref]`（方案乙的 QEMU 侧实现形态）；不选固件软件回环（moE 式，时延含 QEMU play ring 积压不确定段）
  A: 方案乙（用户 2026-11-16 拍板「推荐乙」）
- [x] CHK-2 与已冻结 F-18/AC-103「QEMU 维持半双工、全双工仅真机 AEC 板（DEC-1）」直接冲突，如何处置？
  推荐：显式 SPEC 回流修订——AC-103 改条件性（具备参考通道能力的 QEMU 与真机 AEC 板同口径全双工，缺能力优雅退化半双工）、DEC-1 增补 QEMU 例外；不绕过冻结契约、不静默改写
  A: 修订（已回写 `../../xiaozhi-service/specify/spec.md` F-18/AC-103 与 design §3.7）
- [x] CHK-3 QEMU 工程（`/home/leiyf/esp/qemu`）改动边界——`esp32s3_qemu_audio.c` 为 xiaozhi 自持定制虚拟设备（非上游第三方），本次列「不改虚拟设备实现」例外？
  推荐：是——例外仅限虚拟音频设备参考通道（`hw/xtensa/esp32s3_qemu_audio.{c,h}`），QEMU 通用模拟能力（CPU/内存/flash/串口/网络）与其余虚拟设备仍不改
  A: 隐含同意（用户拍板方案乙＝接受 QEMU 仓改动）+ 显式确认位留 ④ 复核

### 技术决策（DEC）
- [x] DEC-1 QEMU 侧参考通道形态？
  推荐：**形态 A**——`QEMU_AUDIO_REG_CTRL` 新增 b3=`ref_en` 开关位（默认 0=单声道现状；置 1=rec 流交织 `[mic,ref]` 帧流，置/清位清 ring 防残留）；交织字布局低 16 位=mic、高 16 位=ref（LE 内存序即 `int16 [mic,ref]`）；固件写 CTRL b3 后读回校验探测能力，旧 QEMU 读回不一致即退化 mono（AC-14）
  备选 B（独立 ref ring + 新寄存器）未采：契约面大、改动分散两组寄存器
  A: 推荐 A（采 AI 推荐落盘留痕；如需改 B 按 I-4.2 回流）
- [x] DEC-2 参考旁路点与延迟对齐？
  推荐：旁路点=「play PCM 写向宿主」时刻（pipe 模式 `fifo_drain_thread` / pa 模式输出回调）——最接近真实发声，guest play ring 积压段不引入参考偏差；QEMU 侧按时间戳配对交织、guest 读到的每帧 `[mic,ref]` 同刻；固件**无** ref 环形缓冲、**无** `kRefDelaySamples`（残余=声卡 DAC+空气+麦克风物理时延，与 waveshare 功放回环同构，交 esp-sr AEC 自适应）
  A: 推荐
- [x] DEC-3 AFE 引擎与 barge-in 判定是否复用 F-18 资产？
  推荐：零新增——复用 `main/audio/afe_audio_engine.cc`（`AFE_TYPE_FD` + WebRTC VAD）与 `barge_in_gate.h`（`ShouldTriggerBargeIn` 三条件，生产/单测同源）；`main/CMakeLists.txt` AEC 分支 `XIAOZHI_AEC_CAPABLE` 扩 qemu 板；不把 AEC 算法下沉 QEMU（barge-in 策略属业务、避免与真机板架构分裂）
  A: 推荐

## 已闭环留痕（历史汇总，非待答项）

### 20261020_qemu 结构迁移 + 实现对齐轮（CHK 占位 + DEC-1~DEC-5）

- **组件状态校正（原 DEC-5，旧文件矛盾）**：三 md 头 `status: implementing` 与旧 `.loop-state.json` `review` 矛盾 → 按核实统一 **implementing**（核心运行环境 + REPL 已交付并对齐现状；历史运行级复验 BLOCKED/PARTIAL 留档），current_step `converge`；矛盾留痕记入旧 loop-state `migration_note`。
- **DEC-1 业务 REPL 命令归属（REQ-9/REQ-6/AC-5/AC-7）**：按现码对齐「应用命令归位——各应用实现 `board_qemu::ReplExtension` 经 `RegisterReplExtension` 注册、REPL 循环整行 UTF-8 分发、`say` 直调 `App::SendUserText`、新增 `human`」，依赖方向 `main → board_qemu`（仅 qemu 板链接）＝偏差⑩/⑪；不选「维持旧板级自持 say 描述」（与现码矛盾）、不选「删除 REQ-9」（能力仍在）。结论回写：`./spec.md` F-5/F-7、`./xiaozhi-esp32-embedded2-api.md` §1/§2/偏差⑩⑪、`./design.md` §1/§4；`framework::Board::kUserText/kHumanAction` 遗留符号列清理候选（非本轮，tasks V5）。
- **DEC-2 QEMU 参数基线（REQ-1/AC-1）**：按现码登记基线（`./data-model.md` §1：`-m 16M`/octal 16MB PSRAM/16MB flash/双 serial），新增 AC-10（`check_qemu_params.sh` 可判定一致性）；`.vscode`↔run 漂移记偏差⑧、IDE 侧对齐列未闭环（tasks V4）；不选「保留旧 8M/32MB 单 serial 基线」（与现运行值不符）。
- **DEC-3 语义命令枚举（REQ-5/AC-4）**：现码 `ConsoleCommandToEvent` 含 `abort→kUserAbort`（REQ-22），补录 AC-8，F-4 命令集按现状列全；Kconfig help 未更新记偏差⑨。
- **DEC-4 verify 脚本处置（REQ-1/AC-1）**：`artifacts/verify_qemu_spec.py` 作 artifact 留档、不重跑、不改脚本（内置路径仍锚旧四文件布局，失配记偏差⑦、重锚列未闭环 V1）。结论回写：`./quickstart.md` §7、`./xiaozhi-esp32-embedded2-api.md` 偏差⑦。
- **迁移核查占位（原 spec 侧澄清节，已闭环）**：AC-1~7 编号全保留；新增 AC-8~10 均有既有落码行为与跨组件台账支撑，未引入新能力、未删减 REQ/AC；旧文件矛盾按现码校正并记偏差⑧⑨⑩⑪；历史运行结论留档、迁移轮不重跑、不虚构。交叉一致性：本组件 QEMU 事实与 `specs/specs/xiaozhi-service/specify/`（MMIO `0x6000F000` 系统声音 AC-27、boot L2 十二项 PARTIAL AC-44）、`specs/specs/ota/specify/`（QEMU 构建主闸、OTA_URL 10.0.2.2 口径）、`specs/specs/wifi-provisioning/specify/`（QEMU 空 Start/StopConfigAp）现码核对一致，无冲突需上报。

### 2026-09 ~ 2026-10 实现轮技术决策（已闭环，详见 `./xiaozhi-esp32-embedded2-api.md` 偏差段与 `./design.md` 问题知识库）

- **UART0↔UART1 GPIO 交叉不迁**（2026-09-22，偏差②/QEMU-ISSUE-1）：QEMU chardev 直连寄存器、GPIO 矩阵不参与；照抄老工程反引入 `uart_driver_install(UART0)` abort 风险。
- **板级↔REPL 以函数指针 trampoline 注入、不改框架 `Board` 接口**（2026-09-22，偏差②/QEMU-ISSUE-3）：避免为单板改框架抽象。
- **不 `esp_console_start_repl`、spawn 自有 REPL 任务**（2026-09，偏差④/QEMU-ISSUE-5）：避免与内置任务抢 UART1 空转刷 prompt。
- **自写 `ReadLine` 替 linenoise 读行**（2026-09-26，偏差⑤/QEMU-ISSUE-6）：绕开 `sanitize()` 的 `isprint` ASCII 过滤，保 UTF-8 中文整行。
- **输出经 `ReplWrite` 直写 UART1、picolibc 只动任务级 TLS**（偏差③）：printf 走 UART0 日志、REPL 会话不可见；动全局 stdout 会把全系统日志混入 REPL。

### 20261030_qemu_audio 边界回流（DEC-6）
- **音频 codec 归属拆分（F-8/AC-11）**：用户拍板——「验证 QEMU 支持声音输入输出、不阻塞、不连服务」归 qemu 组件（实测对象为 `components/board_qemu/qemu_codec.cc` MMIO 音频设备）。据此把 spec.md 第41/158行的音频归属裁决拆分为「设备能力验证（REC/PLAY FIFO 读写、限幅/缩放、不阻塞）归 qemu F-8/AC-11」与「会话/音频运行闭环（上行 pacing/削波/连接服务）仍归 xiaozhi-service（AC-27）」；api.md §1 补音频 codec 接口契约段、第80行交叉一致性同步拆分。不选「整体保留 xiaozhi-service」（与用户指定的 qemu 落点冲突、且 codec 代码本就在 board_qemu），不选「整体归 qemu」（会话闭环实质在 xiaozhi-service）。结论回写：`./spec.md` F-8/AC-11 + 第41/158行、`./xiaozhi-esp32-embedded2-api.md` §1 + 第80行、`./tasks/tasks.md` T8。

## 20261101_task-launcher（任务创建点迁移至框架统一门面 · 无待澄清项）
- 状态：无待澄清项（已对照核查）——本组件既有 2 处任务创建点迁移为经框架统一任务门面创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更；本组件 F/AC 正文零改动，迁移任务落 `../tasks/tasks.md`（机制本体与设计真源见 `../framework/specify/` F-9）。

## 20261125_afe-wake-bargein AFE 打断改为唤醒词才打断
- 状态：无待澄清项（本组件 F-9 正文/AC-13 触发源同步 `xiaozhi-service` F-18「VAD 起音→唤醒词命中」改写，运行级仍 `SKIPPED(env)`；AC-12/AC-14/AC-15 零改动；关键裁定归主组件 `xiaozhi-service` 确认区，本组件不重复开项）。

- 20261128_speaking-half-duplex-wake 已闭环（CHK-11 取 A 连带改）：F-9 播报期全双工撤销、AC-13 断言作废改写，AC-12/14/15 资产保留；随主组件「全部按推荐」裁定冻结，本组件无独立待澄清项。
