# spec.md — qemu 需求清单（QEMU 运行环境 + 交互式控制台 REPL · embedded2）

> **测试追溯指针**：单元测试自本清单各 AC 就地派生（判据命令唯一落点 `./quickstart.md`）；跨单元集成测试设计见 `./integration-test.md`，旧 `UT-n`/`TP-n` 编号全部保留映射，对照见该文件「旧 TP/UT → 新落点映射」表。

status: implementing（F-1 运行环境基线/知识库、F-2~F-6 REPL 骨架（连接/诊断/语义/归属/开关）、F-7 应用 REPL 命令通道、F-8 音频输入输出能力均已交付并对齐现状；历史运行级复验留档：诊断/语义命令 round1 实测 PASS、`say` 中文运行绿 round3 BLOCKED（宿主 signal 11）、启动链路 L2 PARTIAL——不虚构新结果；〔20261116_qemu-afe 已交付〕F-9 QEMU 板 AEC/AFE（参考通道 + 全双工 barge-in）③ IMPLEMENT 完成归档：AC-12/14/15 全判据 PASS（QEMU 仓 build EXIT=0 + L5 meson 单测 6/6；固件 build EXIT=0 + L1-QEMU UT 14/14 含 AC_11 复跑与 AC_12 新用例；host 21/22 模块绿、唯一失败为既有环境缺口零交集；L2 启动链路 PASS），协商/AFE MR 装配运行级实证 PASS；AC-13 ①~③ 音频场景与 ④ 旧 QEMU 对照 SKIPPED(env) 留证——不伪造 PASS；〔20261117_qemu-wake 已交付〕F-10 QEMU 本地唤醒检测 + 称呼命令词检测（统一模型根目录树 /assets/wake_word + `CONFIG_MODEL_IN_SDCARD` + codec 采集双检测器，命中经 `EmitWakeWord` 走既有链路，框架与应用层零改动）③ IMPLEMENT 完成归档：AC-16/17/19/20/21/23 PASS（UT 18/18 锚点/降级矩阵/三板 clean 重建/L2 PASS/16M 探针 mn6 真加载/零复位）；AC-18/22 detect 计算步运行级 BLOCKED(sim)（esp-sr SIMD 在 fork qemu 确定性崩溃，F-CHA-06 qemu 板 StartDetection 关断、真机板完整，升级条件=真机验收/qemu 底座回流）——不伪造 PASS）

索引：
- 需求台账（旧四文件原文按轮分节留档 + U-x 核实 + 完成报告）：`specs/changes/20261020_qemu/`（旧 `specs/qemu/` requirements/spec/design/tasks 的 REQ-1~9 原文、AC-1~7 原文、QEMU-ISSUE 知识库、D-1~D-9 偏差与 2026-09-22~09-26 各轮 changelog 按轮迁入，不丢失追溯）
- 设计（怎么做）：`./`（design.md 主纲含问题知识库 / data-model.md 参数基线与命令表常量 / xiaozhi-esp32-embedded2-api.md REPL 接口契约与偏差 / quickstart.md 端到端验证 / integration-test.md 跨单元集成测试设计）——**实现符号（路径/文件名/函数名/常量/配置键/参数串）的单点真源在 specify/ 设计份，本清单只引用不定义**
- 任务（按什么顺序做）：`../tasks/tasks.md`（按需求 ID 分节）
- 评审留档：`../review/review.md`；每轮 VERIFY 明细：`../.loop-state.json`

> **结构迁移口径（2026-10-20）**：本组件自旧四文件结构（`requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入聚合根五件套，并**按当前实现重新对齐**。REQ-1~9 按**能力域**单一维度重切为 F-1~F-7；**AC-1~7 编号全部保留原号**，下游 plan/tasks/review 的 AC 引用不受影响；新增 AC-8~10（均为现码已落地但旧清单未承载的现状能力，见各条）。
>
> **两处最大实现对齐修正**（详见 `./xiaozhi-esp32-embedded2-api.md` 偏差段与本清单开头映射表）：
> 1. **业务 REPL 命令归属反转（应用命令归位）**：旧 REQ-9/D-6/D-7/D-9 把 `say` 定义为**板级自持**（`QemuBoard::CmdSay` 产 `Board::kUserText` 语义事件、`application.cc` 零 qemu 代码、`main` 不依赖 `board_qemu`）。当前实现改为**各应用实现板级暴露的 REPL 扩展接口并注册到板级注册表**（`say`→小智应用、`human`→数字人应用），依赖方向变为 `main → board_qemu`（仅选中 qemu 板时链接），板级 REPL 循环把整行原始 UTF-8 输入分发给各扩展。板级**只保留诊断/语义命令**，不再承载业务命令实现。
> 2. **QEMU 运行环境参数基线漂移**：旧 design §1.1 记 `-m 8M` + `w25q80 0x2000000(32MB)`、无 PSRAM 声明、仅第 2 个 `-serial tcp::5557`；当前工程文档/脚本改为 `-m 16M` + **octal 16MB PSRAM**（`ssi_psram is_octal/size_mbytes`）+ `w25q80 0x1000000(16MB)` + 显式两个 `-serial`（5555+5557）。且 `.vscode/settings.json` 与 `run_qemu_5557.sh` 两处现**不一致**（flash 32MB vs 16MB、单/双 serial），旧「两处必须保持一致」的不变量已破，新增一致性自检脚本 `check_qemu_params.sh`（AC-10）。
>
> **正文即现状**：各 F/P 条目正文为该条目**当前最终设计的完整描述**，读者只读正文即得全貌；末尾变更记录仅为需求 ID 回链日志。

## REQ → F 映射表（组织变更 · 需求口径按现状对齐）

| 旧 REQ | 去处 | 处置理由 |
| --- | --- | --- |
| REQ-1、REQ-2、REQ-8 | **F-1 QEMU 运行环境单一事实源（参数基线 · 端口纪律 · 问题知识库）** | 三者同属「运行环境知识沉淀与可自检」能力域；原 AC-1 即以 C1~C4 一并承载 |
| REQ-3 | **F-2 REPL 可连接、可交互** | 独立能力域（连接通道 + 提示符 + 行编辑历史） |
| REQ-4 | **F-3 板级自持诊断命令** | 不依赖应用服务的板级能力 |
| REQ-5 | **F-4 语义输入命令归一广播** | 命令→语义事件归一 + 未知可辨识失败；含现状新增 `abort`（补录 AC-8） |
| REQ-6 | **F-5 REPL 归属板级与依赖方向** | 分层纪律；现状依赖方向已反转，按实对齐（AC-5 重述 + 偏差） |
| REQ-7 | **F-6 REPL 可开关** | Kconfig 门控能力 |
| REQ-9 | **F-7 应用 REPL 命令通道（say / human · 应用命令归位）** | 正文按现状改写为「板级暴露扩展注册表 + 应用注册」；`say` 语义归属 xiaozhi-service、`human` 归属 digital-human，本组件承载板级通道（补录 AC-9） |

> 新增对齐项（有实现无在册）：**AC-8**（F-4 · `abort` 语义命令）、**AC-9**（F-7 · REPL 扩展注册表通道机制 + `human` 挂载）、**AC-10**（F-1 · 参数基线三方一致性自检脚本 `check_qemu_params.sh`）。AC-1~7 原号全保留。

## 组件契约与不变量

- **单一事实源**：embedded2 的 QEMU「为什么」只在本组件（参数基线逐项依据、问题知识库、端口纪律、REPL 设计契约）沉淀；工程文档（`AGENTS.md` / `docs/qemu.md`）只留操作步骤与指向本组件的引用，不得各维护一份可漂移的「为什么」（承 REQ-1）。
- **端口纪律**：用户侧固定 5555（monitor/UART0）与 5557（REPL/UART1）；AI 自行启动 QEMU 做验证一律改用 5590–5599 段，禁止占用 5555/5557（承 REQ-8）。
- **依赖方向（现状）**：`main → board_<x> → framework` 不可反转。REPL 归属板级组件；业务命令（say/human）现由各应用经板级暴露的**扩展注册表**注册（`main → board_qemu`，选中 qemu 板时），板级不反向 `#include` 任何 `main/` 头（承 REQ-6，方向语义按现状重述，见偏差）。
- **UTF-8 纪律**：REPL 输入路径不得对文本做任何 ASCII 过滤/截断；中文参数原样入行、原样上行（承 REQ-9，现由板级自写读行 + 整行分发保证，见 F-7 与知识库 QEMU-ISSUE-6）。
- **运行载体交叠（跨组件一致性）**：本组件承载 QEMU **运行环境与 REPL 通道**；QEMU 虚拟板的其他事实——**QEMU 音频 codec 设备的输入输出能力验证**（REC/PLAY FIFO 读写、增益缩放、不阻塞）归本组件（F-8/AC-11）；**QEMU 音频 AEC 参考通道与交织帧能力**（播放参考旁路、`[mic,ref]` 交织契约、ref_en 控制、旧 QEMU 退化）归本组件（F-9/AC-12~15）；**QEMU 本地唤醒检测能力**（复用共享检测器 + assets 模型 + codec 采集，命中报硬件事实；含 WakeNet 主唤醒与 MultiNet 称呼命令词检测，`SetWakeCommand` 口径与 moE/waveshare 板同构）归本组件（F-10/AC-16~23，20261117_qemu-wake；原归 wake 组件的 D11 板级降级实现随本需求改写，wake 侧仅保留抽象契约与 AC-2 口径同步）；**会话/音频运行闭环**（上行 pacing/削波/连接服务、barge-in 的会话打断语义与服务端即时 abort）、启动链路 L2 十二项断言仍归属 `specs/specs/xiaozhi-service/specify/`（其 F-18/AC-100~104，AC-103 已按本组件 F-9 修订为条件性）；配网模拟（QEMU 空 Start/StopConfigAp、模拟扫描列表）归属 `specs/specs/wifi-provisioning/specify/`；`say` 上行的会话语义归属 `specs/specs/xiaozhi-service/specify/`、`human` 动作语义归属 `specs/specs/digital-human/specify/`。冲突时以现码为准并记偏差。

## 需求条目（F-n · AC 就近挂载）

> **切分维度：能力域**（单一维度；端口纪律/知识库/运行载体等跨功能约束单列小节、不占 F 号）。
> **符号口径**：F 正文与 AC 判定句只写可观测结果与行为语义；实现符号（路径/函数名/常量名/配置键/参数串）仅在 AC「验证手段」括注中出现、单点真源在 `./`（specify 设计份）。

### F-1 QEMU 运行环境单一事实源（参数基线 · 端口纪律 · 问题知识库）

embedded2 的 QEMU 运行环境须有**单一事实源**：权威启动参数基线、每个参数的「为什么/风险」、持久化镜像流程、端口纪律、无显示/无音频后端时的降级参数、以及每次踩坑沉淀的**结构化问题知识库条目**（每条含 现象/根因/方案/**反例（为何不能改回去）**/状态），集中于本组件的设计现状（`./design.md`）。工程文档不得再各自维护可漂移的「为什么」。

- 参数基线须与**当前实际生效值**一致（现状：guest 内存 16M、octal 16MB PSRAM、16MB flash、PA 后端 16kHz/mono、两路 serial 落 UART0/UART1、hostfwd 转发配网页），逐项依据与风险随条目留档；出现崩溃/进配网/无声等反常须先查参数基线，不得据此乱改 sdkconfig 或配网逻辑。
- 端口纪律可执行自检：文档/脚本中出现的 5555/5557 仅属**豁免**（用户侧固定端口的配置值本身或纪律描述文字）；AI 侧验证命令一律 5590–5599。
- 知识库条目持续增补：新问题的解决须同步补条目（含反例，防回退）。

**验收标准**：
- **AC-1（绑 REQ-1 / REQ-2 / REQ-8）**：运行环境有单一事实源且可自检。验证手段：本组件五件套就位；`./design.md` 问题知识库 `QEMU-ISSUE-n` ≥ 5 条、每条含「现象/根因/方案/反例/状态」五小节；`./data-model.md` 参数基线逐项覆盖当前 `run_qemu_5557.sh` 的 `EXTRA` 与 `.vscode/settings.json` 的 `idf.qemuExtraArgs`（含「为什么/风险」）；端口纪律：5555/5557 仅豁免命中、验证命令 5590–5599。判据脚本 `../artifacts/verify_qemu_spec.py`（C1/C3/C4；**注意其内置路径仍锚旧 `specs/qemu/` 四文件布局，迁移后须重锚——见 `./quickstart.md` 与偏差⑦，历史运行断言照旧留档不重跑**）。**状态：结构与内容 PASS（2026-10-20 迁移对齐：知识库随参数演进补录 octal-PSRAM/serial/`-m 16M` 三条新踩坑，条目由 6 增至 ≥9）；verify 脚本按旧路径的历史 PASS 留档，脚本重锚列未闭环 V1。**
- **AC-10（新增，绑 F-1，源自现码 `check_qemu_params.sh`）**：QEMU 启动参数与固件配置的一致性**可判定**——存在把「固件 sdkconfig ↔ QEMU 参数」固化为可跑检查的脚本（PSRAM 模式 octal ↔ `ssi_psram is_octal`/size、flash 16MB ↔ `w25q80 size=0x1000000`、OTA 地址 slirp 口径 `10.0.2.2` 非不可达 LAN IP、`CONFIG_SPIRAM_IGNORE_NOTFOUND` 保底）。验证手段：`test/boot/check_qemu_params.sh` 存在并逐项 grep 判据（见 quickstart）。**状态：脚本 PASS（历史留档；本轮不重跑构建/参数脚本）；核对发现 `.vscode/settings.json` 的 `w25q80=0x2000000(32MB)` 与 `run_qemu_5557.sh` 的 `0x1000000(16MB)` 不一致、且 IDE 侧只给单个 `-serial`（与 run 脚本双 serial 不同）——记偏差⑧（旧「两处必须一致」不变量已破）。**
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-1/2/8，2026-09-22 首轮；正文按现状对齐参数基线：`-m 8M→16M`、新增 octal 16MB PSRAM、`w25q80 0x2000000→run 脚本 0x1000000`、双 serial；补录 AC-10 参数一致性自检）

### F-2 REPL 可连接、可交互

QEMU 板须提供**可交互的控制台 REPL**：经第 2 个 `-serial`（guest UART1，用户侧 tcp::5557）连接后出现提示符，支持 `help`、UTF-8 原样行输入与基础行编辑/历史；REPL 在板级初始化末尾自动就绪、以自持后台任务承载、**不阻塞其余初始化**，且不与框架内置 REPL 任务争抢同一 UART。

- 就绪时序：REPL 落在板级 `Init()`（状态机订阅已就位之后），命令触发的事件有订阅者消费。
- 通道：UART1（QEMU 第 2 个 serial，chardev 直连寄存器、不经 GPIO 矩阵）；无需任何 GPIO 交叉接线（记知识库 QEMU-ISSUE-5）。

**验收标准**：
- **AC-2（绑 REQ-3）**：REPL 可连接、可交互。判定（现状口径）：改动板级 REPL 后 `cd xiaozhi-esp32-embedded2 && idf.py build` 退出 0；起 QEMU（**AI 侧端口 5590–5599，禁止 5555/5557**）连 REPL 串口出现提示符 `qemu> `，输入 `help` 输出命令列表（含诊断/语义命令与已注册应用命令）。验证手段：构建 + QEMU 运行实测（socket 连 REPL 端口）。**状态：round1 构建 + QEMU 实测 PASS（2026-09-22，诊断/语义命令就位）；迁移轮不动码、不重跑，历史结论留档。**
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-3，2026-09-22；正文按现状补充「自持任务不抢 UART」「就绪时序」两条实现约束的语义，符号见 plan）

### F-3 板级自持诊断命令

REPL 须提供**不依赖应用服务的板级诊断命令**：`version`（固件版本/芯片型号/rev/核数/空闲堆）、`heap`（当前/历史最小/最大空闲块）、`tasks`（任务数 + 任务列表）、`restart`（软重启）。

**验收标准**：
- **AC-3（绑 REQ-4）**：诊断命令可用。判定：REPL 中 `version` 输出版本/芯片/空闲堆；`heap` 输出三项堆信息；`tasks` 输出任务列表；`restart` 触发软重启（串口日志重现启动横幅）。验证手段：REPL 交互实测（同 AC-2 会话）。**状态：round1 QEMU 实测 PASS（2026-09-22）；历史留档。**
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-4，2026-09-22）

### F-4 语义输入命令归一广播

REPL 须把**语义输入命令归一为板级语义事件并广播**（复用板级既有「命令 → 语义事件」归一表），未知命令须给出可辨识失败反馈、不得静默。现状语义输入命令集合（按现状对齐补录 `abort`）：`wake`（唤起聆听）、`screen`（熄屏/亮屏切换）、`power`（关机意图）、`skip`（跳过，配网/绑定界面离线降级退出）、`ok`（确认，配网/绑定界面）、`prov`（手动重配网）、**`abort`（主动退出当前会话/应用，回退钟表态）**。

**验收标准**：
- **AC-4（绑 REQ-5）**：语义输入命令归一并广播。判定：REPL 输入 `wake` 后串口日志出现板级语义事件被投递/消费的证据（板级日志 + 上层状态变化）；未知命令返回失败提示（`unknown input command: <cmd>`）而非静默。验证手段：REPL 交互 + 串口日志观测。**状态：round1 QEMU 实测 PASS（wake 等，2026-09-22）；历史留档。**
- **AC-8（新增，绑 F-4，源自现码 `abort`→`kUserAbort`，REQ-22 修复轮）**：`abort` 语义输入命令在位——归一表把 `abort` 映射为「主动退出当前会话/应用、状态机从运行态回退钟表态」的语义事件并广播；`Kconfig` help 文本现未枚举 `abort`（记偏差⑨）。验证手段：对板级 `qemu_board.cc` 归一表 grep `abort` 命中 + `framework::Board::kUserAbort`（真源见 specify 设计份）。**状态：PASS（代码审查 + 构建随 boot L2 轮；运行留档）。**
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-5，2026-09-22）；AC-8 为对齐补录（旧 REQ-5 命令枚举缺 `abort`，现码已有）

### F-5 REPL 归属板级与依赖方向

REPL 的生命周期与命令注册归**板级组件**（`components/board_qemu/`）；板级实现**不反向依赖 `main/`** 头（依赖方向 `main → board_<x> → framework` 不可反转）；框架 `Board` 接口不因单一板型而改造（板级与 REPL 之间以「上下文指针 + 函数指针」注入解耦）。

**验收标准**：
- **AC-5（绑 REQ-6，方向按现状重述）**：REPL 归属板级、依赖方向未反转。验证手段：REPL 实现文件位于 `components/board_qemu/`；对该目录 `*.cc/*.h` 扫描板级反向 `#include "application"`/`"main/…"` 返回空（板级不依赖 main）；框架 `Board` 接口无板型专属改动。**状态：PASS（代码审查 + grep，见 quickstart）。**
  - **方向对齐说明（偏差⑩）**：旧 AC-5/D-6 曾要求「`main` 不依赖 `board_qemu`、`application.cc` 零 qemu 代码、say 完全板级自持产 `kUserText` 事件」。现状反转——业务命令归应用、经板级扩展注册表挂载，故 **`main` 在选中 qemu 板时依赖 `board_qemu`（`main → board_qemu` 合规）**、`application.cc`/`xiaozhi_app.cc` 会 `#include "qemu_console_repl.h"` 注册扩展。不变量收敛为「**板级不反向依赖 main**」（仍成立），而非「main 不依赖 board_qemu」。切换非 qemu 板时须将 `board_qemu` 从 main 依赖移除（工程根 CMake 注释）。
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-6，2026-09-22）；方向语义按现状重述（偏差⑩）

### F-6 REPL 可开关

REPL 须可开关：由板级 Kconfig 配置项（默认开）控制；关闭时不启动 REPL、不引入 console 组件开销，其余板级功能不受影响；未启用时 REPL 对外入口均为空实现（返回不支持），调用方无需条件编译。

**验收标准**：
- **AC-6（绑 REQ-7）**：REPL 可开关。验证手段：`components/board_qemu/Kconfig` 存在 `BOARD_QEMU_CONSOLE_REPL`（默认 `y`），实现以 `#ifdef CONFIG_BOARD_QEMU_CONSOLE_REPL` 条件编译（未启用分支空实现存在）；置 `n` 时仍能构建通过。判据命令见 quickstart。**状态：PASS（结构/构建面，round1 2026-09-22；n 侧对照构建按时间允许补做一次，记未闭环 V2）。**
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-7，2026-09-22）

### F-7 应用 REPL 命令通道（say / human · 应用命令归位）

板级 REPL 须暴露**应用命令注册通道**：各应用实现板级约定的 REPL 扩展接口（提供命令清单 + 整行原始文本处理回调）并在应用初始化时注册到板级注册表；板级 REPL 在启动时统一挂载已注册命令（并入 `help`），REPL 循环把**整行原始 UTF-8 输入**先交各扩展处理、未消费再回落标准命令分发。承载能力：
- **`say <文本>`**（小智应用注册）：把文本当作用户说的话经云端会话上行（会话语义归属 `specs/specs/xiaozhi-service/specify/`）；支持 UTF-8 中文原样（不做任何 ASCII 过滤/截断）；文本为空回显用法提示；会话未就绪返回明确失败提示、不得静默。
- **`human <…>`**（数字人应用注册）：驱动数字人表情/接管/主题热替换（动作语义归属 `specs/specs/digital-human/specify/`），本组件仅承载「经注册通道挂载应用命令 + UTF-8 整行分发」的板级机制。
- **UTF-8 输入纪律**：中文整行原样进入扩展回调（板级自写读行绕开任何 `isprint`/ASCII 过滤，见知识库 QEMU-ISSUE-6）；前缀命令的「命令名 + 原样文本」切分由板级公共辅助统一提供（ASCII 空白与全角空格 U+3000 剥离）。

**验收标准**：
- **AC-7（绑 REQ-9，归属按现状重述）**：REPL 业务命令 `say` 可用且支持中文。判定（现状）：改动后构建退出 0；QEMU（**AI 侧 5590–5599，禁止 5555/5557**）REPL 输入 `say 你好世界` 被识别（非 unknown），回显含中文文本，串口日志出现 `listen` detect 文本消息且 `text` 为 UTF-8 中文；云端未连接/会话未就绪时返回「会话通道未就绪」提示而非静默。验证手段：构建 + QEMU 运行实测（REPL 会话回显 + 串口日志核对 JSON）。**状态：BUILD PASS 各轮；运行侧「say 中文上行」为红→修复→待复验——round3（2026-09-26）修复 linenoise `sanitize` 过滤后构建退出 0，运行绿 BLOCKED（AI 侧 QEMU 连续 4 次 signal 11 / guest 卡 Loaded app，WSL 宿主劣化，非固件）；归属已由「板级自持产 kUserText」反转为「应用注册 ReplExtension 直调 SendUserText」（偏差⑪，见 F-5/F-7）。历史结论留档，不虚构新结果。**
- **AC-9（新增，绑 F-7，源自现码 REPL 应用扩展通道）**：板级 REPL 扩展通道可用——板级暴露「应用命令注册表 + 整行原始文本处理回调 + 『前缀 + 原样文本』UTF-8 解析」公共能力；REPL 启动时挂载各应用已注册命令并并入 help；输入分发先交各扩展（整行原始 UTF-8）、未被消费再走标准命令；未启用 REPL 时注册函数仍可安全空记录（不破坏链接）。`human` 命令经此通道挂载即为现状可观测能力（动作行为判据归 digital-human 组件，启动链路 REPL 冒烟 `human on/sad/off` 为其运行留档）。验证手段：对板级 REPL 头/源文件 grep 扩展接口符号与分发循环符号（`ReplExtension`/`RegisterReplExtension`/`HandleRawLine`/`MatchReplPrefix`/`StartConsoleRepl`，真源见 specify 设计份）。**状态：PASS（代码审查 + 构建；启动链路 REPL human 冒烟随 xiaozhi-service/digital-human 轮留档 PARTIAL）。**
- 变更记录：
  - 20261020_qemu 新增本条（原 REQ-9，2026-09-26 同源追加）；正文按现状改写为应用命令归位（偏差⑪）；AC-9 为对齐补录（注册表机制 + `human`，旧清单无承载）

### F-8 QEMU 音频输入输出能力（REC/PLAY FIFO 不阻塞验证）

QEMU 虚拟板音频 codec（MMIO 0x6000F000 系统声音）须提供**不依赖云端会话的声音输入输出能力**：经 `StartInput`/`Read` 从 REC FIFO 取得宿主麦克风/系统声音样本（16kHz/16bit/mono），经 `StartOutput`/`Write` 向 PLAY FIFO 送样播放；读写在 FIFO 空/满时**快速返回、不阻塞**（无 WebSocket/会话依赖，区别于 xiaozhi-service 的会话音频运行闭环）。音量缩放（`ApplyVolume`）与写入限幅（`Write` 截断到 int16 范围）须生效。`present_` 由 MMIO 签名 `0x51415544` 判定，未在 patched QEMU 下运行则 `Read` 静音返回 0、不阻塞。

- 实现符号（单点真源见 `./xiaozhi-esp32-embedded2-api.md` §1 音频 codec 接口段）：`QemuCodecDevice::StartInput`/`Read`/`StartOutput`/`Write`/`ApplyVolume`、`QEMU_AUDIO_REG_REC_AVAIL`/`QEMU_AUDIO_REG_DATA`/`QEMU_AUDIO_REG_PLAY_FREE`；落点 `components/board_qemu/qemu_codec.cc`。

**验收标准**：
- **AC-11（绑 F-8，本次新增，归口 qemu 组件）**：QEMU 音频 codec 输入输出可用且不阻塞、不连服务。判定（现状口径）：在 patched QEMU 实例下，`StartInput` 后 `Read` 能从 REC FIFO 读到 `>0` 的样本（宿主系统声音已打通，非静音 memset），且 REC FIFO 空时 `Read` 快速返回 0 不阻塞；`StartOutput` 后 `Write` 能把样本写入 PLAY FIFO（PLAY ring 有空闲时写入、满时快速返回已写入数，不阻塞）；`Write` 对超幅样本截断到 int16 范围（`>32767→32767`、`< -32768→-32768`）；`ApplyVolume` 按音量(0-100)缩放写路径 PCM；**连续录音及播放（稳定性，本次扩展）**：循环多次 `Read`（每轮立即返回、`got>=0`、不卡死；patched 下累计样本、非 patched 下恒 0）与多次 `Write`（每轮立即返回、`put>=0`、PLAY FIFO 满时返回 `put<请求数` 仍不阻塞、不卡死），验证长时间/多次调用下行为稳定。验证手段：QEMU 实例（AI 侧 5590–5599，禁 5555/5557）下经 boot 级音频探针或 REPL 扩展验证 REC/PLAY 通；纯接口级可静态 grep `qemu_codec.cc` 的 `Read`/`Write`/`StartInput`/`StartOutput` 符号与限幅分支（真源见 api.md §1）；**已实现** L1-QEMU UT `components/board_qemu/test/test_codec.cc`（REC/PLAY 设备能力 + 不阻塞 + 不连服务）+ host 纯逻辑测试 `test/codec/test_codec_pcm.cc`（锁死 `ClampPcm` 限幅 / `VolumeToScale` 缩放边界，AC-11 限幅/缩放判据的精确落点）。**状态：已交付（含连续录音播放扩展）——host 纯逻辑测试 ctest 全绿（机器核验）；L1-QEMU UT（含 `AC_11_codec_continuous_record_playback` 连续录音播放用例）编译链接通过（EXIT=0），运行级 REC/PLAY 连续行为待空闲 patched QEMU 实例复测，环境不满足记 `SKIPPED(env)`、不伪造 PASS。**
- 变更记录：
  - 20261030_qemu_audio 新增本条（声音输入输出能力验证，按用户拍板归口 qemu 组件；会话/音频运行闭环仍归 xiaozhi-service，把"QEMU 音频 codec 设备能力验证"从 xiaozhi-service 边界收回本组件 F-8/AC-11）
  - 20261030_qemu_audio 增量（连续录音播放）：AC-11 加连续稳定性判据；L1-QEMU UT 新增 `AC_11_codec_continuous_record_playback` 循环 Read/Write 不阻塞用例（编译链接通过，运行级待 QEMU 复测）

### F-9 QEMU 板 AEC/AFE（参考通道与播放期全双工 barge-in）

> **20261128_speaking-half-duplex-wake 回退口径（CHK-11 取 A，已裁定冻结，取代本节全双工播报期描述）**：播报期全双工上行 + AFE wakenet 打断整体撤销——QEMU 板播报期一律抑制上行（同 xiaozhi-service AC-170），思考期持续上行（AC-171）；播报期唤醒走板级裸麦 WakeNet（同 wake AC-30 / xiaozhi-service AC-172），AC-13 原「播放期不暂停上行 + 唤醒词打断」运行级断言作废、改写为「播报期上行帧计数 = 0 + 板级 wake 命中打断」；F-9 的参考通道/交织帧能力（AC-12/14/15）资产保留但播报期不参与。本节以下原文为 20261116_qemu-afe / 20261125_afe-wake-bargein 历史留档，勿作为现状引用。

QEMU 虚拟板须具备**与真机 AEC 板同口径的声学前端能力**：虚拟音频设备把播放出去的 PCM 作为**参考信号**、与宿主麦克风采集交织成 `[mic, ref]` 帧供固件读取（等价真机硬件参考通道语义，如 waveshare ES7210 ch0=mic/ch1=功放回环）；固件音频 codec 以交织帧契约输出（跨板契约统一），复用 F-18 已交付的 AFE 引擎（AEC 回声消除 + VAD）消回声后播放期持续上行；播放期用户**唤醒词命中**（AFE 内置 wakenet 在消回声后信号检出，20261125_afe-wake-bargein 修订；原「用户起音/VAD」触发源已废止）即发 `abort` 打断播报（barge-in，协议复用零新增帧类型）。QEMU 侧参考通道**可开关**（固件按 AEC 需要启用，默认维持单声道）；不具备参考通道能力时（旧 QEMU）固件自动退化为单声道输入与既有半双工，**不得回声自激**。

- 参考通道语义：参考样本取自「播放 PCM 写向宿主声卡/FIFO」时刻（最接近真实发声），QEMU 侧与 mic 采集按时间戳配对交织，固件读到的每帧 `[mic, ref]` 同刻；残余物理时延（宿主声卡播放/采集缓冲 + 空气传播）与真机功放回环同构，交 AEC 自适应——固件侧**不需要**软件回环参考延迟缓冲。
- 交织帧契约：音频输入 `Read` 的 `samples` 参数为**总交织样本数**（帧数 = `samples/2`，每帧 `[mic, ref]`），与 waveshare / moE 板跨板契约统一（承 F-18 moE 补做轮「统一到交织契约」口径）；`input_reference()` 返回 true、`input_channels()` 返回 2（真源见 `./xiaozhi-esp32-embedded2-api.md`）。
- barge-in 口径与 `specs/specs/xiaozhi-service/specify/` F-18 同源：播放期不暂停上行、AFE 消回声后持续 OPUS 编码上送；本地 AFE 内置 wakenet 检出**唤醒词**即经既有 `SendAbortSpeaking` 发 abort（VAD 起音不再触发本地打断，20261125_afe-wake-bargein）；服务端中断与即时 VAD abort 语义归 xiaozhi-service（AC-101 触发源改写 / AC-102 零改动）。全双工启用范围自本条起由「仅真机 AEC 板」扩为「真机 AEC 板 + QEMU 虚拟板（具备参考通道能力时）」——xiaozhi-service AC-103/DEC-1 已同步修订。
- 能力探测与退化：固件启动探测 QEMU 音频设备的参考通道能力（含旧 QEMU 二进制兼容）；未提供时输入维持单声道、`input_reference()` 返回 false、AEC 不启用、维持既有半双工（同 AC-103 修订前口径）。
- AFE 引擎零新增：复用 `main/audio/afe_audio_engine.cc`（F-18 T-21 交付，`AFE_TYPE_FD` + WebRTC VAD）；`XIAOZHI_AEC_CAPABLE` 编译开关扩到 qemu 板（真源见 design.md）。

**验收标准**：
- **AC-12（绑 F-9，本需求新增）**：QEMU AEC 参考通道与交织帧契约在位（QEMU 侧 + 固件侧双侧）。判定：QEMU 侧虚拟音频设备存在播放参考旁路与 `[mic,ref]` 交织输出、参考可开关（默认关）且旧格式（单声道）不破（验证手段：对 QEMU 仓 `hw/xtensa/esp32s3_qemu_audio.c`/`include/hw/xtensa/esp32s3_qemu_audio.h` grep 参考旁路/交织/开关位符号，真源见 `./xiaozhi-esp32-embedded2-api.md` §1）；固件侧 `Read` 按交织帧契约输出（`samples`=总交织样本数、帧数=`samples/2`）并覆写 `input_reference()`=true、`input_channels()`=2（验证手段：对 `components/board_qemu/qemu_codec.cc` grep 交织输出与覆写符号）；两端构建退出 0。**状态：PASS（2026-11-16 ③ 交付：静态 grep 全命中 + QEMU build EXIT=0 + 固件 build EXIT=0 + L1-QEMU AC_12 用例绿 + L5 meson 单测绿；运行级协商日志实证，见 quickstart §8/§9）。**
- **AC-13（绑 F-9，本需求新增；20261125_afe-wake-bargein 触发源改写）**：QEMU 板播放期全双工与 barge-in（运行级，口径同 xiaozhi-service AC-100/101 的 QEMU 载体）：QEMU 板启用参考通道后，TTS 播报期间不暂停上行（上行帧计数 > 0）、采集经 AFE 消回声后持续上送；播放期宿主侧注入**含唤醒词的音频**（AFE 内置 wakenet 在消回声后信号命中，原「注入人声触发 VAD 起音」口径废止）即发 `abort`（串口日志可见 `SendAbortSpeaking`/abort 上行，服务端 `tts stop` 归 xiaozhi-service 断言）；纯回声（仅播放、无注入唤醒词）与不含唤醒词的人声不得触发本地 abort（消回声有效、非自激、VAD 不再触发打断）。验证手段：QEMU 实跑（AI 侧 5590–5599 端口纪律，播放 TTS + 宿主 mic 注入含唤醒词音频）+ 串口日志观测 + 构建退出 0；环境不满足记 `SKIPPED(env)`，不伪造 PASS。**状态：原全双工/AC-13 断言已于 20261128 作废改写（回退口径见本节首段）；历史 SKIPPED(env) 留档：①~③ 需宿主声卡回放/采集注入 + 可达服务端、④ 需旧 QEMU 二进制对照物——均不可得。**
- **AC-14（绑 F-9，本需求新增）**：无参考能力优雅退化：QEMU 音频设备未提供参考通道能力（旧 QEMU 二进制 / 未启用参考开关）时，固件探测后维持单声道输入（`input_reference()` 返回 false、`input_channels()` 返回 1）、AEC 不启用、播放期维持既有上行抑制（半双工）；不得因缺参考通道崩溃、阻塞或回声自激。验证手段：固件侧 grep 能力探测与退化分支（真源见 design.md）+ 旧口径半双工行为不破 + 构建退出 0。**状态：PASS（探测退化分支静态 grep + L1-QEMU 非 patched 分支断言 false/1 + 构建 EXIT=0；探测点细化 F-9-CHA-01 见 design §5.2；④ 旧 QEMU 二进制对照 SKIPPED(env)）。**
- **AC-15（绑 F-9，本需求新增）**：不回归 F-8 音频设备能力：交织/参考通道改动后 AC-11 全判据不退化——REC/PLAY FIFO 读写不阻塞、不连服务、写入限幅（`ClampPcm`）、音量缩放（`ApplyVolume`）、连续读写稳定、`present_` 签名探测与静音退化均保持；既有 L1-QEMU UT 与 host 纯逻辑测试全绿。验证手段：AC-11 派生用例复跑（`components/board_qemu/test/test_codec.cc` + `test/codec/test_codec_pcm.cc`）+ 构建退出 0。**状态：PASS（L1-QEMU UT 14/14 含 AC_11 三用例复跑；host test/codec + test/xiaozhi（barge_in/aec_uplink_gate）绿；全量 host 21/22、唯一失败 clock_pack_roundtrip 为既有环境缺口零交集）。**
- 变更记录：
  - 20261116_qemu-afe 新增本条（QEMU 板 AEC/AFE：用户指令「给qemu也增加aef」+ 拍板方案乙「QEMU 供参考通道 + 固件 AEC」；AC-12~15；连带修订 xiaozhi-service F-18/AC-103/DEC-1 全双工范围口径与本组件工程约束「不改虚拟设备实现」例外）
  - 20261116_qemu-afe ③ IMPLEMENT 交付（2026-11-16）：QEMU 仓自持纯逻辑模块 `esp32s3_qemu_audio_ref.{h,c}` + 设备接线（CTRL b3/ref 历史逐出最旧/双点互斥旁路/in_cb 交织）+ L5 单测；固件 codec 惰性探测（EnsureDetected）+ 覆写 + StartInput/StopInput 流格式恒定；main/CMakeLists AEC 分支扩 qemu + AudioInputTask 运行时通道 + barge-in 参考资格门；qemu_wake 核对零改动。实现细化回写 **F-9-CHA-01**（design §5/§7、api §1）。
  - 20261125_afe-wake-bargein 触发源改写（F-CHA-09）：F-9 正文与 AC-13 的播放期本地打断触发源由「VAD 起音」改为「AFE 内置 wakenet 唤醒词命中」（同 xiaozhi-service F-18/AC-101），VAD 起音不再触发本地 abort；AC-12/AC-14/AC-15 零改动（受影响 AC-13）。
  - 20261128_speaking-half-duplex-wake 回退（F-CHA-09 连带，CHK-11 取 A 已裁定冻结）：F-9 播报期全双工上行 + AFE wakenet 打断撤销，AC-13 原运行级断言作废改写为「播报期上行 = 0 + 板级 wake 命中打断」；AC-12/14/15 参考通道与交织帧能力资产保留但播报期不参与；根因见 `../../changes/20261128_speaking-half-duplex-wake/requirement.md`（受影响 AC-13）

### F-10 QEMU 虚拟板本地语音唤醒检测（真检测）

QEMU 虚拟板须具备**从宿主麦克风音频真检测唤醒词**的能力，替代原「本地唤醒降级桩 + REPL `wake` 语义命令等效输入」的形态：设备启动时从 assets 分区加载共享唤醒模型，能力可用时据实上报可用性；检测开启后经板级音频 codec 输入读 16kHz 单声道 PCM 喂入共享检测器；命中即产出「检测到唤醒词」的板级硬件事实事件，走既有收敛入口进入会话（会话语义归 `specs/specs/wake/`、`specs/specs/xiaozhi-service/`，本组件只承载板级检测与报事实）。原「无本地检测模型」的降级假设作废；但模型或音频后端缺失时仍须**优雅降级**（能力查询为假、开关空操作、不产虚假事件、不崩溃）。框架设备抽象与应用层唤醒链路零改动（承 wake AC-4/AC-23/AC-27 冻结契约）。

**20261118_wakenet-switch 改写**：MultiNet 称呼命令词检测**移除**（20261116_role-prompt 的 `SetWakeCommand`/`bot_name` 口径随其 AC-126~130 一并废止）——本板回归**单一 WakeNet 检测器**，并承接 wake F-7 的唤醒词模型热更新装载能力面：应用按 OTA/WS 下发的所选模型名（OTA 恒携带三键 / WS 帧，契约真源 xiaozhi-service AC-134/135）调 `SetWakeWordModel`，本地缺模型则由应用侧 `WakeModelUpdate` 下载落盘后装载；缺失/非法模型 ⇒ 优雅降级保持默认词，不崩（符号真源见 wake api §6 与本组件 api wake 段）。

- 输入：板级启动（默认词模型装载）；应用按状态开合检测（承 wake AC-16）；codec REC FIFO 的宿主麦克风 PCM（F-8 设备能力）；模型资产 = assets 分区统一模型根 `/assets/wake_word`（仅出厂默认词 wn9l_nihaoxiaozhi_tts3；下载的新模型由应用侧写入同根）；应用侧所选唤醒词模型名下行（OTA/WS，`SetWakeWordModel` 装载）。
- 输出：可用性查询结果（模型就绪为真、否则为假）；检测开启/关闭（幂等、不可用时空操作返回成功）；唤醒词模型热装载结果（`SetWakeWordModel`：成功 ESP_OK / 模型缺失 ESP_ERR_NOT_FOUND / 非法名拒绝）；命中时产出携带唤醒词的硬件事实事件（词值来自检测器，检测器词值随装载模型变化）。
- 采集口径：ref_en 交织帧生效时取每帧 mic（ch0，低 16 位）降混为单声道；mono 时直取样本；喂入采样率与模型声明一致（16kHz）；单一 WakeNet 检测器（MultiNet 喂点移除）。检测在板级自持任务内循环，读空时快速让出、不阻塞。
- 边界/异常：模型缺失/损坏 ⇒ 可用性为假、不产事件、不崩；切换目标模型缺失/非法 ⇒ `SetWakeWordModel` 优雅降级（保持默认词装载、不崩）；音频设备未在 patched QEMU 下运行 ⇒ 采集读静音、不产虚假唤醒；重复开/关 ⇒ 幂等；停止检测须释放采集任务与缓冲、不悬垂。
- 变更记录：`20261117_qemu-wake` 新增本条（用户「给 qemu 增加 wake 能力 / 直接调用 wake 模型」；归 qemu 聚合根；联动 wake AC-2 判定句同步，见 `specs/specs/wake/specify/spec.md`）。
- 变更记录：`20261117_qemu-wake` CHK-2 裁定扩围（用户「multinet 一并做」，否决「称呼检测维持降级不在本期」推荐）：MultiNet 称呼命令词检测并入本期，新增 AC-21~23；模型资产 `main/assets/multinet`（mn6_cn）随本需求入库烤入镜像，连带兑现 xiaozhi-service AC-130 的 waived 升级条件（烧录侧放置 `/assets/multinet`）。
- 变更记录：`20261118_wakenet-switch` MultiNet 称呼链路移除（用户裁定，承 xiaozhi-service F-CHA-03 / wake F-CHA-03）：AC-21~23 废止、F-10 正文改写为单 WakeNet 检测器 + 唤醒词热更新装载承载面（`SetWakeWordModel`）、新增 AC-24（受影响 AC-21~AC-24）。

**验收标准**：
- **AC-16（绑 F-10，本需求新增）**：QEMU 本地唤醒能力查询**据实返回**——模型资产就绪且加载成功时可用性为真（日志出现模型就绪锚点、无 `wake model not found`）；模型缺失/损坏时为假且不崩溃（warn 降级、不 abort）。验证手段：启动日志断言（真/假两分支）+ 静态断言可用性查询实现为检测器状态而非恒假常量（实现符号见 `./xiaozhi-esp32-embedded2-api.md`）。**状态：待实现（设计出口待裁定，不判 PASS）。**
- **AC-17（绑 F-10，本需求新增）**：检测开启后 PCM 采集链路成立——codec 输入被打开、板级采集任务从 REC FIFO 读样本并喂入检测器；ref_en 交织时喂入为 ch0(mic) 降混单声道、mono 时直取；喂入采样率与模型采样率一致（16kHz）；读空时快速让出不阻塞。验证手段：静态 grep（codec StartInput/Read + 降混分支 + Feed 调用，真源见 api/design）+ 运行级日志（采集就绪锚点）；降混纯逻辑可抽 host 单测锁定。**状态：PASS（静态 grep 全命中 + host 降混单测 4 用例 + 运行级采集链到达证据：qemu detect 崩溃回溯实证 RunCapture→Feed→model_detect 全链执行；「检测开启后」运行级采集锚点被 F-CHA-06 detect 门抑制——升级条件见 AC-18）**
- **AC-18（绑 F-10，本需求新增）**：命中唤醒词产出硬件事实事件——宿主注入含唤醒词音频时日志出现「检测到唤醒词」并产出板级唤醒事件（下游收敛入口/会话启动归 wake/xiaozhi-service，本组件只验事件产出与词值透传）；**负例**：静音或非唤醒词音频持续输入**不得**产出事件（防虚假唤醒）。验证手段：QEMU 实跑（AI 侧 5590–5599，宿主 mic 注入含唤醒词音频）+ 串口日志观测（正例命中 + 负例零事件）；环境不满足记 `SKIPPED(env)`，不伪造 PASS。**（本期部分不做：运行级命中在 fork qemu 不可执行——esp-sr 2.4.7 预编译 wakenet9l detect 的 dl_tie728 SIMD 汇编在 qemu 确定性 IllegalInstruction（F-CHA-06，qemu 板 StartDetection 已按仿真边界关断 detect 计算步）；升级条件：真机验收轮执行 / qemu 底座补齐 esp-sr 指令仿真（I-8.5 跨仓需求回流）。采集链路成立证据见 AC-17。）**
- **AC-19（绑 F-10，本需求新增）**：能力不可用时优雅降级且不崩溃——模型缺失或音频设备未在 patched QEMU 下运行时，可用性为假、开/关检测为空操作返回成功、不产事件、不重启/abort；停止检测后采集任务与缓冲正确释放（不悬垂句柄）；重复开/关幂等。验证手段：非 patched QEMU / 无模型两分支静态与运行断言 + 任务卸载观察。**状态：待实现。**
- **AC-20（绑 F-10，本需求新增）**：框架与应用层零改动——本能力全部在板级组件闭环，framework 设备抽象、`main/` 应用层唤醒链路与服务端零改动，不因新增本地检测而修改其文件；第三类板「无该设备即降级」口径（wake AC-27）不破。验证手段：改动文件清单限定在 `components/board_qemu/` + 各组件 spec 文档（git diff 面）；`main/` 与 framework 唤醒相关文件零 diff。**状态：待实现（静态判据）。**
- **AC-21（绑 F-10，本需求新增，20261117_qemu-wake CHK-2 扩围）**：称呼命令词装载与能力据实——`/assets/multinet` 资产就绪时 `SetWakeCommand(拼音)` 返回成功且日志出现称呼命令词装载锚点；空串清除停用；未装载称呼时 MultiNet 喂入零参与（不产命令词事件、无额外算力）。MultiNet 模型缺失时 `SetWakeCommand` 空操作返回成功、WakeNet 主唤醒不受影响（独立降级）。验证手段：静态 grep（板级 `SetWakeCommand` override + MultiNet 可用性分支，实现符号见 `./xiaozhi-esp32-embedded2-api.md`）+ 运行级日志锚点（装载/清除两分支）。**状态：待实现。〔20261118_wakenet-switch 废止：MultiNet 称呼链路移除，本 AC 不再适用；替代判据见 wake F-7 AC-30~33 与本组件 AC-24〕**
- **AC-22（绑 F-10，本需求新增，20261117_qemu-wake CHK-2 扩围）**：称呼命令词命中产出硬件事实——宿主注入含称呼命令词音频时日志出现「检测到称呼命令词」并产出板级唤醒事件（词值 `bot_name`，走既有收敛入口，会话语义归 wake/xiaozhi-service）；**负例**：未装载称呼（或静音/非称呼音频）持续输入**不得**产事件。验证手段：QEMU 实跑（AI 侧 5590–5599，宿主注入称呼命令词音频）+ 串口日志观测；环境不满足记 `SKIPPED(env)`，不伪造 PASS。**（本期部分不做：同 AC-18——detect 计算步 qemu 仿真不可执行（F-CHA-06）；升级条件：真机验收轮 / qemu 底座指令仿真补齐。装载/清除锚点已 UT 实证见 AC-21。）**〔20261118_wakenet-switch 废止：MultiNet 称呼链路移除，本 AC 不再适用〕**
- **AC-23（绑 F-10，本需求新增，20261117_qemu-wake CHK-2 扩围；F-CHA-05 v3 修订资产形态）**：唤醒模型资产以**统一模型根目录树**入库与镜像在位——`main/assets/wake_word/{wn9l_nihaoxiaozhi_tts3/, mn6_cn/, fst/commands_cn.txt}`（md5 与 esp-sr 2.4.7 原始模型一致；esp-sr mn6 的 fst/参数构建必须文件系统读取、`esp_srmodel_init` 目录模式全局单例扫描 ⇒ 双检测器共用该根，工程级 `CONFIG_MODEL_IN_SDCARD=y`）；两检测器加载锚点运行级实证（「本地语音唤醒已就绪」+「MultiNet(mn6_cn) freq/chunksize」）；三板构建退出 0 且 assets 不越容量（总量 ≈3.9MB，三板均容纳）。验证手段：三板构建退出 0 + UT 运行级装载锚点 + md5 对账。**状态：待实现。〔20261118_wakenet-switch 废止：mn6_cn/fst 资产随 MultiNet 移除；统一模型根仅保留默认词目录，替代判据见本组件 AC-24〕**
- **AC-24（绑 F-10，20261118_wakenet-switch 新增）**：MultiNet 移除零残留 + 单检测器形态 + 热装载降级——全仓 grep 无 `EspMultiNet`/`SetWakeCommand`/`mn6_cn` 命中；`main/assets/wake_word/` 仅含默认词模型目录（mn6_cn/fst 移除）；`SetWakeWordModel` 缺失模型返回 `ESP_ERR_NOT_FOUND` 且保持默认词装载不崩、非法名拒绝；三板构建退出 0。验证手段：静态 grep + L1-QEMU UT（降级分支）+ 三板构建。**状态：待实现。**

## 流程描述（跨功能 · 同组件端到端）

### P-1 QEMU 启动到 REPL 就绪与命令分发（现状）

生成并复用持久化镜像（含 storage 预格式化，防每次进配网）[F-1] → 按参数基线起 QEMU（第 1/2 路串口分别落日志口 UART0 与 REPL 口 UART1，两路都须给全，否则 REPL 口无 chardev）[F-1] → 板级初始化末尾（主状态机订阅已就位之后）启动 REPL、就绪不阻塞其余初始化 [F-2] → 挂载板级诊断/语义命令并统一挂载各应用已注册的业务命令、并入 `help` [F-3][F-4][F-7] → REPL 以板级自持的单一任务读取控制台串口（不与框架内置读取争抢同一串口）[F-2][F-5] → 逐行：整行原始 UTF-8 输入 [F-7] 先交各应用扩展处理（say/human，中文原样上行）、未被消费再回落标准命令分发（诊断/语义）[F-3][F-4] → 语义命令经板级归一表投语义事件广播、未知命令可辨识失败 [F-4]。
- 对应测试：TP-2~TP-7（落点见 `./integration-test.md` 旧 TP/UT 映射表）。实现符号（启动脚本/参数串/接口/任务）见 `./design.md` 与 `./xiaozhi-esp32-embedded2-api.md`，命令见 `./quickstart.md`。
- 变更记录：
  - 20261020_qemu 新增（串联 F-2~F-7 现状主线；含应用命令归位分发与自写读行）

### P-2 QEMU 环境异常处置回路（知识库驱动）

出现反常（0x105 无限重启 / 每次进配网 / hiss 底噪 / 启动即退 / say 中文吞空 / human 无效）→ 先查 `./design.md` 问题知识库对应 `QEMU-ISSUE-n`（现象/根因/方案/**反例**）→ 按基线补参数或改宿主环境，**不得据反常乱改 sdkconfig/配网逻辑**（防回退）→ 新问题解决须回补知识库条目。
- 对应测试：UT-1（知识库完整性）。
- 变更记录：
  - 20261020_qemu 新增（原 REQ-2 知识库能力的运行流程化表达）

## 成功度量 SC

- N/A（本组件为运行环境与输入通道，AC 已覆盖功能级判据；无独立量化性能目标）。

## 跨功能性基线

- **可构建**：本组件任何改动后默认（qemu）板构建退出码 0、产出镜像（验证手段：构建主闸，见 quickstart）。绑 AC-2/AC-5/AC-6/AC-7/AC-9。
- **端口纪律**：AI 自启验证实例只用 5590–5599，禁占 5555/5557（用户侧固定）；boot L2 测试 UART0 落盘、REPL 走 5597（同段）。绑 AC-1/AC-2/AC-7。
- **UTF-8 不丢失**：REPL 输入路径零 ASCII 过滤/截断（自写读行逐字节入行、整行分发）。绑 AC-7/AC-9。
- **单一事实源收口**：工程文档「为什么」指向本组件、不再各自维护（REQ-1 收口，旧 docs/qemu.md 收口列未闭环 V3）。

**验收标准**：
- （本组件跨功能判据已就近并入 F-1~F-7 的 AC-1~10，不另设基线专属 AC；构建回归闸见 quickstart §1。）

## 工程约束（不占 F 号）

- **分层红线**：REPL 落 `components/board_qemu/`；板级不反向依赖 `main/`（AC-5 现状收敛口径）；业务命令归应用、经板级扩展通道注册（依赖方向 `main → board_qemu`，仅 qemu 板）。
- **运行载体边界（非目标，20261116_qemu-afe 修订）**：不改宿主 `qemu-system-xtensa` 的通用模拟能力（CPU/内存/flash/串口/网络等）；**虚拟音频设备实现（`hw/xtensa/esp32s3_qemu_audio.c`，xiaozhi 自持定制、非上游第三方）自 F-9 起列为例外**——为 AEC 参考通道可改（播放参考旁路 + `[mic,ref]` 交织 + 参考开关位），其余虚拟设备（显示/网络等）仍不改；不涉及真机烧录/串口（`idf.py flash monitor`）；QEMU 虚拟板**音频 codec 设备的输入输出能力验证**（REC/PLAY FIFO 读写、限幅/缩放、不阻塞）归本组件（F-8/AC-11）、**AEC 参考通道与交织帧能力**归本组件（F-9/AC-12~15）；**会话/音频运行闭环**（含 barge-in 会话打断语义、服务端即时 abort）、**启动链路 L2 断言**仍归 `specs/specs/xiaozhi-service/specify/`；**配网模拟（空 Start/StopConfigAp、模拟扫描）**归 `specs/specs/wifi-provisioning/specify/`；`say` 会话语义归 xiaozhi-service、`human` 动作语义归 digital-human。本组件承载运行环境 + REPL 通道 + QEMU 虚拟板音频设备能力（F-8/F-9）。
- **交叉一致性（迁移核实结论）**：本组件所述 QEMU 事实与 `specs/specs/xiaozhi-service/specify/`（AC-27 MMIO 系统声音、AC-44 启动链路 L2 十二项断言 PARTIAL）、`specs/specs/ota/specify/`（QEMU 构建主闸、OTA slirp `10.0.2.2` 地址口径）、`specs/specs/wifi-provisioning/specify/`（QEMU 空 StopConfigAp）现码一致；冲突以现码为准（已记偏差⑧⑨⑩⑪）。
- 变更记录：
  - 20261020_qemu 新增（原范围/非目标 + 交叉一致性核实，2026-10-20）

## 验收原则（判定口径）

- 结构断言（grep 静态扫描）+ 代码审查为第一事实源；运行级断言（QEMU REPL 交互、say/human 上行、boot L2 启动链路）依赖空闲 QEMU 实例（AI 侧 5590–5599）与可达服务端——环境不满足（端口被占/实例卡 boot/宿主 signal 11）时记 `SKIPPED(env)`/`BLOCKED` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**；历史运行结论（round1 PASS、round3 say 运行 BLOCKED、boot L2 PARTIAL）照旧留档、迁移轮不重跑。
- 符号真源在 specify/ 设计份（design.md / data-model.md / xiaozhi-esp32-embedded2-api.md），命令真源在 quickstart.md；本清单不承载实现符号（验证手段括注除外）与命令，避免双写漂移。
- 迁移轮不执行 `idf.py build`/不启动 QEMU（任务约束），所有运行断言均为历史留档。

## 验证状态汇总（截至 2026-10-20 结构迁移时点）

| 组 | 状态 |
| --- | --- |
| AC-1（单一事实源 + 知识库 + 端口纪律） | 结构/内容 PASS（参数基线按现状对齐、知识库补录新踩坑）；verify 脚本历史 PASS，脚本重锚列 V1 |
| AC-10（参数一致性自检脚本） | 脚本 PASS（历史留档）；发现 .vscode ↔ run 脚本 flash/serial 不一致 → 偏差⑧ |
| AC-2 / AC-3 / AC-4（REPL 连接 / 诊断 / 语义） | round1 QEMU 实测 PASS（2026-09-22，历史留档，不重跑） |
| AC-5（归属/方向） | PASS（代码审查 + grep；方向语义按现状重述，偏差⑩） |
| AC-6（可开关） | 结构/构建 PASS；n 侧对照构建列 V2 |
| AC-8（`abort` 补录） | PASS（代码审查 + 构建随 boot L2 轮；符号在码未在册 → 补录） |
| AC-7（`say` 中文） | BUILD PASS 各轮；运行绿 **BLOCKED**（round3 宿主 signal 11，非固件）；归属反转对齐（偏差⑪） |
| AC-9（REPL 扩展通道 + human） | PASS（代码审查 + 构建；boot L2 REPL human 冒烟随 xiaozhi-service/digital-human PARTIAL 留档） |
| AC-12~15（F-9 AEC 参考通道/全双工/退化/不回归） | 已交付（2026-11-16 ③ IMPLEMENT：静态断言全命中；L5 meson 单测 6/6；L1-QEMU UT 14/14 含 AC-11 复跑 + AC-12 新用例；固件/QEMU 双端 build EXIT=0；L2 启动链路 PASS；协商与 AFE MR/AEC/VAD 装配运行级实证；AC-13 ①~③ 音频场景 + ④ 旧 QEMU 对照 SKIPPED(env) 留证） |
| AC-16~20（F-10 QEMU 本地唤醒真检测） | 已交付（2026-11-18 ③ IMPLEMENT：UT 18/18（AC_16 就绪锚点/降级分支矩阵）+ 静态组全命中 + 三板 clean 重建 EXIT=0 + L2 PASS + 16M 探针；AC-18 detect 计算步运行级 BLOCKED(sim)（F-CHA-06，升级条件=真机/qemu 底座回流）） |
| AC-21~23（F-10 MultiNet 称呼命令词检测 + 模型资产） | 已交付（2026-11-18 ③ IMPLEMENT：UT 装载锚点「称呼命令词已装载: xiao qi」+ 独立降级分支矩阵 + 统一模型根 md5 对账 + 三板构建 EXIT=0 + 16M mn6 真加载锚点；AC-22 同 AC-18 BLOCKED(sim)）。〔20261118_wakenet-switch：本组 AC 已废止——MultiNet 称呼链移除，历史交付记录留档〕 |
| AC-24（F-10 MultiNet 移除零残留 + 热装载降级） | 待实现（20261118_wakenet-switch，SPEC 冻结批次 `20261118_wakenet-switch-01`） |

## 20261101_task-launcher 迁移登记（条目变更记录）
- 20261101_task-launcher 任务创建点迁移至框架统一任务门面：创建路径收口、任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（无受影响 AC——F/AC 正文零改动；机制本体见 `../framework/specify/spec.md` F-9，迁移任务落 `../tasks/tasks.md`）。

## 20261116_qemu-afe 变更登记（条目变更记录）
- 20261116_qemu-afe QEMU 板增加 AFE（AEC 参考通道 + 播放期 barge-in）：用户指令「给qemu也增加aef」；取证纠正「QEMU 无真实音频」误判（虚拟音频桥接宿主真实声卡、真实回声存在）；用户拍板方案乙「QEMU 工程供参考通道 + 固件侧 AEC（复用 F-18 AFE 引擎）」——新增 **F-9/AC-12~15**；修订「运行载体边界」（虚拟音频设备实现列为 F-9 例外可改）与「运行载体交叠」（AEC 参考通道归本组件）；连带修订 `../xiaozhi-service/specify/spec.md` F-18/AC-103 与 design §3.7、DEC-1 口径（全双工范围由「仅真机 AEC 板」扩为「真机 AEC 板 + QEMU 具备参考通道时」）；形态采推荐 A（CTRL ref_en 开关位 + 旧 QEMU 优雅退化，留痕 checklists 待复核）；原始需求留档 `../../changes/20261116_qemu-afe/requirement.md`。③ IMPLEMENT 未开始（用户明令先 spec 后实现）。

## 20261117_qemu-wake 变更登记（条目变更记录）
- 20261117_qemu-wake QEMU 虚拟板增加本地语音唤醒真检测：用户「给 qemu 增加 wake 能力，qemu 能不能直接调用 wake 模型？」→「改」→ 归属裁定「spec 放到 qemu 中」+ 联动裁定 A（在 qemu worktree 内同步改 wake spec，不另建 wake 分支）。新增 **F-10/AC-16~20**；修订 design §5.4（原「`qemu_wake.cc` 零改动、无交织降混落点」结论作废，改为真检测实现与交织取 ch0 降混）、api 新增 wake 段、integration-test 新增 IP-5/IT-5、checklists 新增本需求分节；联动 `wake` 组件 AC-2 判定句「两板可用性恒假」→「不具能力板恒假 / QEMU 据实」同步（只改判定句、不建 wake 分支、不动 wake 其余条目）；原始需求 `../../changes/20261117_qemu-wake/requirement.md`。复用现有 `xiaozhi-esp32-qemu` worktree（分支 merged 状态、不带 `-b` 复用）。设计出口卡点待裁定，③ IMPLEMENT 未开始。
- SPEC 增量（需求↔设计双向）：`F-CHA-03` 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项 F-10/AC-16~20 · 原因 本地唤醒由降级桩升级为真检测、复用既有 wake 模型与 codec 采集 · 关联 AC-16~20 · batchId `20261117_qemu-wake-01` · 对端 design §5.4 / api wake 段 / IT-5 同步。
- 20261117_qemu-wake 设计出口裁定回写（7a→7b）：CHK-1/3/4、DEC-1/2/3 采推荐；**CHK-2 用户裁定「multinet 一并做」**（否决「维持降级不在本期」推荐）——MultiNet 称呼命令词检测并入本期：F-10 扩围新增 **AC-21~23**；design §5.7 增 MultiNet 接线与 `/assets/multinet` 资产入库（连带兑现 xiaozhi-service AC-130 waived 升级条件，其契约文本零改动）；api wake 段补 `SetWakeCommand` 契约；integration-test IP-5 增 IT-6；checklists 本需求分节裁定回写后删除。
- SPEC 增量（需求↔设计双向）：`F-CHA-04` 状态 `pending-impl-sync` · 方向 澄清裁定回写→需求+设计 · 变更项 F-10 扩围/AC-21~23 · 原因 CHK-2 用户裁定 multinet 并入本期（否决维持降级推荐） · 关联 AC-21~23 · batchId `20261117_qemu-wake-01` · 对端 design §5.7 / api wake 段 / IT-6 同步。
- SPEC 增量（实现→需求回流）：`F-CHA-06` 状态 `pending-impl-sync` · 方向 实现→需求+设计 · 变更项 AC-17/18/22 运行级定性 · 原因 esp-sr 2.4.7 wakenet9l detect（dl_tie728 SIMD）在 fork qemu 确定性 IllegalInstruction（同 PC 0x420b2e82；栈 8192 无变化排除溢出；qemu 含 ee.* 系排除 ISA 全缺）→ qemu 板 StartDetection 按仿真边界关断 detect 计算步（模型加载/装载/采集链/事件出口代码保留，真机板不受影响） · 关联 AC-17/AC-18/AC-22 · batchId `20261117_qemu-wake-01` · 对端 design §5.7 / IT-5/IT-6 同步。
- SPEC 增量（设计→需求回流）：`F-CHA-05` 状态 `pending-impl-sync` · 方向 实现→设计→需求 · 变更项 AC-23 资产形态修订（v3 统一模型根目录树） · 原因 UT 三轮实证——mn6 fst/参数构建必须文件系统读取（buffer 不可用）+ esp_srmodel_init 目录模式全局单例缓存（双检测器须共用扫描根）⇒ 资产改 `/assets/wake_word/{wn9l_nihaoxiaozhi_tts3, mn6_cn, fst}` 目录树 + `CONFIG_MODEL_IN_SDCARD=y` · 关联 AC-16/AC-21/AC-23 · batchId `20261117_qemu-wake-01` · 对端 design §5.7 / api wake 段同步。

## 20261118_wakenet-switch 变更登记（条目变更记录）

- 20261118_wakenet-switch **F-CHA-07**（需求方向变更回流，状态 `pending-impl-sync`；用户 2026-11-19 批量拍板按推荐 + 授权直接 ③ IMPLEMENT，7a/7c 豁免）：MultiNet 称呼命令词检测移除（用户「去掉 multinet 唤醒，改用 esp wakenet；固件端只放一个默认模型，支持热更新；服务端固化 wake 模型清单，绑定设备选唤醒词下发对应模型」，原话留痕 `../../changes/20261118_wakenet-switch/requirement.md` §2）——F-10 正文改写为单 WakeNet 检测器 + 唤醒词模型热更新装载承载面（`SetWakeWordModel`，机制真源归 wake F-7）；AC-21/22/23 废止标注、新增 AC-24；需求侧联动 xiaozhi-service F-CHA-03 / wake F-CHA-03 / moecat-device F-CHA-04；对端 design §5.7、api wake 段、IT-5/IT-6 同步（batchId `20261118_wakenet-switch-01`）。归因：需求方向变更非规范漏洞，按 I-4.6 不登记 feedback。
