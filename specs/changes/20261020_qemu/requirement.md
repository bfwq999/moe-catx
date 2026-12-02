# QEMU（运行环境 + 交互式 REPL）需求台账（合并总工单 20261020_qemu）

> 本工单聚合 qemu 组件（`specs/specs/qemu/`）2026-09-22 ~ 2026-10-20 共 3 个同源原始需求轮 + 1 个迁移对齐补录轮，按时间顺序分节保留原文（照搬旧 `specs/qemu/` 四文件的需求/验收/偏差原文，不丢失追溯）；完成报告见 `20261020_qemu_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/qemu/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/qemu/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n / 契约 / 基线归属。原文中 `say` 板级自持、`-m 8M`/`w25q80 0x2000000` 单 serial、REQ-5 六条语义命令等为**历史事实**（现码已分别演进为应用命令归位、`-m 16M`/octal PSRAM/16MB 双 serial、七条语义命令含 abort），现判据以组件 `spec/` 与 `plan/` 为准。

## 20260922_qemu 运行环境 + 板级 REPL 迁移（REQ-1~8）

- 需求 ID：`20260922_qemu`
- 创建时间：2026-09-22
- 状态：done（结构/构建/round1 运行；运行级 say 中文不在本轮）
- 涉及子工程：xiaozhi-esp32-embedded2
- 来源轮次：embedded2 的 QEMU 内容此前只散落在工程文档（`AGENTS.md` §约束 / `docs/qemu.md` 操作层）与老工程 `xiaozhi-esp32-embedded/specs/qemu/`（REQ-1~8，全指老工程）；根 `specs/` 无 qemu 条目，embedded2 的 QEMU 运行环境 + REPL 无 spec 承载。
- 组件现状入口：`specs/specs/qemu/spec/spec.md`（F-1~F-6 + 契约/基线/约束）

#### 背景 / 目标（原文留档）

- `xiaozhi-esp32-embedded2`（重构工程）当前选板 `BOARD=qemu`，QEMU 是其**唯一的功能验证环境**：显示/音频/网络/状态机/配网等都在 QEMU 上观测。
- 但 QEMU 侧的"为什么"与踩坑目前只在工程文档里以操作口径存在（"必需参数，缺了必崩"），缺少可回滚的知识沉淀，易重演老工程"参数被误删→引发另一个问题"的来回改。
- 老工程在 QEMU 板上有一套交互式控制台 REPL（`telnet 127.0.0.1 5557`，`help` 列命令，可 `wake`/`listen`/`say`…），是 headless 下唯一的命令注入入口；embedded2 的板级只写了「命令→语义事件」的归一表，**没有任何 REPL 任务调用它**，等于该能力缺失。

#### 范围（原文留档）

- 在范围内：embedded2 的 QEMU 运行环境（启动参数基线含逐项"为什么"、持久化镜像、端口纪律、无显示/音频后端降级参数、问题知识库）；embedded2 的 QEMU 板交互式 REPL（`components/board_qemu/` 内自持的 esp_console REPL，UART1，诊断命令 + 语义输入命令归一广播）。
- 非目标：不改 QEMU 虚拟机本身（宿主 `qemu-system-xtensa` 及虚拟设备实现不在本仓库）；不改老工程 `xiaozhi-esp32-embedded` 及其 spec；不涉及真机烧录/串口；REPL 初版**不承载业务命令**（`board`/`net`/`say`/`listen`/`stop` 等依赖应用服务与云端会话，后续扩展）。

#### 原始需求（原文留档）

- **REQ-1（单一事实源）**：embedded2 的 QEMU 运行环境须有单一事实源：权威参数基线、每项参数的"为什么"、持久化镜像流程、端口纪律、降级参数集中记录在 `design.md`；工程文档只保留操作步骤与指向本 spec 的引用，不得各自维护可漂移的"为什么"。（验收绑定 AC-1）
- **REQ-2（知识库结构化）**：每次遇到的 QEMU 环境问题须沉淀为结构化知识库条目（`design.md` §2，编号 QEMU-ISSUE-n），每条含现象/根因/方案/**反例（为何不能改回去）**/状态。新问题的解决必须同时补条目。（AC-1）
- **REQ-3（REPL 可交互）**：QEMU 板须提供可交互的控制台 REPL：经 `-serial tcp::5557`（guest UART1）连接后有提示符，支持 `help`、行编辑与历史（linenoise）；REPL 固件启动后自动就绪、不阻塞其余初始化。（AC-2）
- **REQ-4（板级诊断命令）**：REPL 须提供板级自持的诊断命令（不依赖应用服务）：`version`、`heap`、`tasks`、`restart`。（AC-3）
- **REQ-5（语义命令归一）**：REPL 须把语义输入命令归一为板级语义事件并广播：`wake`/`screen`/`power`/`skip`/`ok`/`prov` → `framework::Board::EventId`（复用既有 `ConsoleCommandToEvent` 归一表）；未知命令须给出可辨识失败反馈，不得静默。（AC-4）**（现码另含 `abort`，见补录轮/AC-8）**
- **REQ-6（归属板级、依赖方向）**：REPL 生命周期与命令注册归板级组件（`components/board_qemu/`），板级不依赖 `main/`（依赖方向 `main → board_<x> → framework` 不可反转）；主工程后续如需业务命令，经板级暴露的注册入口扩展，不得反向把板级逻辑搬进 `main`。（AC-5）**（现码依赖方向已反转为 main→board_qemu，见偏差⑩）**
- **REQ-7（可开关）**：REPL 须可开关：由板级 Kconfig（`CONFIG_BOARD_QEMU_CONSOLE_REPL`，默认 y）控制；关闭时不启动 REPL、不引入 console 组件开销，其余板级功能不受影响。（AC-6）
- **REQ-8（端口纪律）**：端口纪律须可执行自检：用户侧固定占用 5555（monitor/UART0）与 5557（REPL/UART1）；AI 自行启动 QEMU 做验证必须改用其它空闲端口（5590–5599 段），禁止占用 5555/5557。（AC-1/AC-2）

#### 追加轮 changelog（原文留档）

- 2026-09-22：根 `specs/qemu/` 新建，承载 embedded2 的 QEMU 运行环境（REQ-1/2/8）与 QEMU 板交互式 REPL 迁移（REQ-3~7）。同源判定：老工程 `xiaozhi-esp32-embedded/specs/qemu/` 经核对属老工程、非误写，保留；根 specs 此前无 qemu 条目。round1 VERIFY PASS（构建 + QEMU 实测：诊断/语义命令就位）。

## 20260926_qemu-say 业务命令 say（REQ-9，同源追加）

- 需求 ID：`20260926_qemu-say`
- 创建时间：2026-09-26
- 状态：done（BUILD PASS；运行绿 BLOCKED 待复验，见未闭环 V2）
- 涉及子工程：xiaozhi-esp32-embedded2
- 组件现状入口：`specs/specs/qemu/spec/spec.md`（F-7 / AC-7）、`plan/embedded2-api.md` §1/§2、偏差③⑤⑪

#### 原始需求（原文留档）

- **REQ-9（业务命令 say）**：REPL 须支持业务命令 `say`（依赖应用服务与云端会话）：输入 `say <文本>` 把文本当作用户说的话，构造小智协议 `listen` detect 文本消息经云端会话上行；须支持 UTF-8 中文（文本按字节原样拼接与传输，不经任何 ASCII 过滤/截断）；云端未连接/会话未就绪时返回明确失败提示，不得静默。**（原文当时定调：命令在板级自持（board_qemu `QemuBoard::CmdSay`/`OnUserText`），把文本归一为框架 `Board::kUserText` 语义事件广播，由 `app::App::OnEvent` 消费转发 `XiaozhiApp::SendUserText`，应用端零 qemu 代码——该架构现已由「应用命令归位 ReplExtension」反转，见 20261020_qemu 对齐轮/偏差⑪。）**（AC-7）

#### 追加轮 changelog（原文留档）

- 2026-09-26：同源追加 REQ-9/AC-7——REPL 业务命令 `say`（D-3 中 `say` 现迁移；`board`/`net`/`listen`/`stop` 仍待应用服务演进）。经 `board_qemu::RegisterConsoleCommand` 由 `main` 注册（`main → board_<x>` 方向合规）。
- 2026-09-26：同源修复（REQ-9/D-9）——`say 你好` 文本为空、云端无上行。根因非 esp_console 分词（D-7 已修），而是 IDF `linenoise()` 返回前 `sanitize()` 用 `isprint()` 把 UTF-8 中文字节整段过滤，违反 REQ-9「不经任何 ASCII 过滤/截断/不得静默」。修正：REPL 改自写 `ReadLine()` 逐字节入行（UTF-8 原样）；空文本回显 `usage: say <文本>`。构建 PASS；运行侧复验因 AI 侧 QEMU 宿主 signal 11 阻塞，待宿主恢复/用户侧重启 QEMU。

## 20261020_qemu 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_qemu`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=implementing，say 运行复验/脚本重锚未闭环）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「把旧四文件规格 `specs/qemu/` 迁移并重写为聚合根五件套 `specs/specs/qemu/`，并按当前代码实现重新对齐」——经裁定：范围=结构迁移 + 实现对齐；台账=新建 `20261020_qemu`；旧文件不删、不编辑共享索引；纯写文档不跑构建/不启 QEMU。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账 + `artifacts/verify_qemu_spec.py`（复制入新组件目录）；AC-1~7 原号保留，新增 AC-8~10。
- 对齐修正（口径变更点，均按现码事实登记，不改代码）：
  1. **业务 REPL 命令归属反转（应用命令归位）**：旧 REQ-9/D-6「板级自持 say + `Board::kUserText` 事件中转、main 不依赖 board_qemu、application.cc 零 qemu 代码」→ 现码各应用实现 `board_qemu::ReplExtension`（`say`→`main/xiaozhi/xiaozhi_repl.cc`、`human`→`main/digital_human/digital_human_repl.cc`）经 `RegisterReplExtension` 注册、REPL 循环整行 UTF-8 先交 `HandleRawLine`（say 直调 `App::SendUserText`），依赖方向变 `main → board_qemu`（仅 qemu 板链接）。AC-7 可观测结果不变、承载路径重述（偏差⑪）；AC-5 不变量收敛为「板级不反向依赖 main」（偏差⑩）；补录 AC-9（扩展通道机制 + human）。
  2. **QEMU 参数基线漂移**：`-m 8M→16M`、新增 octal 16MB PSRAM（`ssi_psram is_octal/size_mbytes`）、`w25q80` run 脚本 16MB（0x1000000）、显式双 `-serial`（5555+5557）；`.vscode/settings.json` 与 `run_qemu_5557.sh` 现不一致（flash 32MB vs 16MB、单 vs 双 serial）→ 旧「两处必须一致」不变量已破（偏差⑧），新增 AC-10（`check_qemu_params.sh` 可判定一致性 + 漂移登记）。知识库补录 ISSUE-7（octal PSRAM↔mspi_init abort）/ISSUE-8（-m 16M OOM）/ISSUE-9（单 serial→UART1 无 chardev）。
  3. **语义命令补 `abort`**：`ConsoleCommandToEvent` 现含 `abort→kUserAbort`（REQ-22 修复），旧 REQ-5 枚举缺（偏差⑨）→ 补录 AC-8。
- 交叉一致性：`CONFIG_OTA_URL=10.0.2.2`（与 ota 组件）、QEMU codec MMIO `0x6000F000` 系统声音 + boot L2 十二项 PARTIAL（归 xiaozhi-service AC-27/AC-44）、QEMU 空 Start/StopConfigAp（归 wifi-provisioning）核对一致，无冲突需上报。

#### U-x 假设（迁移时点核实依据）

- **U-1**：以 `components/board_qemu/` 现码为行为事实源——`qemu_console_repl.{h,cc}`（ReplExtension 注册表 + MatchReplPrefix + 自写 ReadLine + QemuReplTask 先扩展后 esp_console_run 分发）、`qemu_board.cc`（Init 末启动 REPL、ConsoleCommandToEvent 含 abort）、`qemu_network.cc`（Start/StopConfigAp 空实现）逐项 read/grep 核实。
- **U-2**：`say`/`human` 分别在 `main/xiaozhi/xiaozhi_repl.cc`、`main/digital_human/digital_human_repl.cc`，经 `xiaozhi_app.cc`/`application.cc` 的 `RegisterReplExtension` 注册；工程根/`main/CMakeLists.txt` 仅 `BOARD=qemu` 时链接 `board_qemu`（`XIAOZHI_BOARD_QEMU_REPL`）——核实依赖方向反转。
- **U-3**：`framework::Board::kUserText/kHumanAction` 枚举与 `UserTextInfo/HumanActionInfo` POD 仍在 `device/board.h`（现无投递方，历史遗留）——核实偏差⑪遗留清理候选，本轮不动。
- **U-4**：参数基线三处现状（`run_qemu_5557.sh` EXTRA / `.vscode/settings.json` idf.qemuExtraArgs / `test/boot/run_boot_test.sh` run_once）与固件 `sdkconfig`（SPIRAM OCT、FLASHSIZE 16MB、OTA_URL 10.0.2.2、LIBC_PICOLIBC、CONSOLE_UART_NUM=0、BOARD_QEMU_CONSOLE_REPL=y）逐项核实，据实登记偏差⑧。
- **U-5**：`test/boot/`（run_boot_test.sh / check_qemu_params.sh / check_task_caps.sh）存在、端口纪律（5597、file serial）核实；boot L2 十二项断言主体归属 xiaozhi-service/digital-human，本组件仅登记 REPL 冒烟通道。
- **U-6**：迁移约束——不跑 `idf.py build`、不启 QEMU、不删旧 `specs/qemu/`、不编辑共享索引（specs.md/changes.md/README）、不 git 写；历史运行断言（round1 PASS、round3 BLOCKED、boot L2 PARTIAL）照旧留档不虚构。

#### 完成报告

见同目录 `20261020_qemu_report.md`。

## 验收标准原文留档（AC-1~7，旧 `spec.md` 逐条原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/qemu/plan/quickstart.md`；本节保留旧文原文作追溯。

- **AC-1**（REQ-1/2/8）：C1 五件套存在 + README 登记 qemu（子工程 embedded2，注明与老工程 specs/qemu 分工）；C2 参数表逐项覆盖 `.vscode` `idf.qemuExtraArgs` 每参数且每行含"为什么/风险"；C3 知识库 QEMU-ISSUE-n ≥5 条、每条五小节（`verify_qemu_spec.py` 退出 0）；C4 端口纪律：5555/5557 仅豁免、验证命令 5590–5599。手段：脚本自动判定（C1/C3/C4）+ grep（C2）。
- **AC-2**（REQ-3）：`idf.py build` 退出 0；起 QEMU（AI 侧端口、禁 5555/5557）连 REPL 串口出现 `qemu> `，`help` 输出命令列表。手段：构建 + QEMU 运行实测。
- **AC-3**（REQ-4）：REPL 中 `version`/`heap`/`tasks`/`restart` 各按预期（版本芯片堆/三项堆/任务列表/软重启横幅重现）。手段：REPL 交互实测。
- **AC-4**（REQ-5）：`wake` 后日志出现板级语义事件投递/消费；未知命令失败提示非静默。手段：REPL + 串口日志。
- **AC-5**（REQ-6）：实现文件位于 `components/board_qemu/`；grep 该目录不含 `main/` 头；`main/` 本轮零改动。手段：grep + 代码审查。（现状：方向反转为 main→board_qemu，判据收敛为「板级不反向依赖 main」，见偏差⑩）
- **AC-6**（REQ-7）：`Kconfig` 存在 `BOARD_QEMU_CONSOLE_REPL`（默认 y）、实现以 `#ifdef CONFIG_BOARD_QEMU_CONSOLE_REPL` 条件编译、置 n 仍可构建。手段：grep + 构建。
- **AC-7**（REQ-9）：构建退出 0；QEMU（AI 侧端口）REPL `say 你好世界` 被识别（非 unknown）、回显含中文、串口日志 `listen` detect `text` 为 UTF-8 中文；未就绪返回"会话未就绪"非静默。手段：构建 + QEMU 运行实测。

> 新增（20261020_qemu 对齐补录）：**AC-8** `abort`→kUserAbort 语义命令在位；**AC-9** REPL 应用扩展通道（ReplExtension 注册/枚举 + HandleRawLine 整行 UTF-8 分发 + MatchReplPrefix + human 挂载）；**AC-10** 参数基线三方一致性可判定（check_qemu_params.sh + .vscode↔run 漂移登记）。

## 设计偏差原文留档（旧 `design.md` §5 D-1~D-9）

> 现状口径见 `specs/specs/qemu/plan/embedded2-api.md` §4（偏差①~⑪，含 D-x 溯源）。

- **D-1**：老工程 REPL 的 `configure_uarts()/connect_uarts()`（UART0↔UART1 GPIO 交叉）不迁——QEMU chardev 直连寄存器、交叉冗余且 `uart_driver_install(UART0)` abort 风险（记 QEMU-ISSUE-5）。
- **D-2**：板级↔REPL 以「`void*` + 函数指针 trampoline」注入，不改框架 `Board` 接口。
- **D-3**：老工程 REPL 业务命令（board/net/say/listen/stop）初轮不迁（依赖单体 `Application`/云端会话）；2026-09-26 增量 `say` 随 `XiaozhiApp` 就位而迁移。
- **D-6**：`say` 实现位置修正——初版误写应用端（application.cc），违反「应用端板级无关」→ 改为板级自持产 `Board::kUserText`（POD `UserTextInfo` 1024B 载荷）、`app::App::OnEvent` 消费转发 `XiaozhiApp::SendUserText`；回显经 `ReplWrite` 直写 UART1。**（现状再演进：改由应用 `XiaozhiRepl::HandleRawLine` 直调 `App::SendUserText`，不经 kUserText 中转，见偏差⑪。）**
- **D-7**：`say` 中文参数被 esp_console `split_argv`（isspace 分词，picolibc UTF-8 下误判中文/全角空格高位字节为空白）吞掉→改板级自写循环特判 `say ` 前缀按 ASCII/全角空格切原样文本。（后被 D-9 判定为更上游 linenoise 过滤，此为早期弯路记录）
- **D-8**：自写循环致 `qemu>` prompt 无限空转——`esp_console_new_repl_uart` 内部已起 `esp_console_repl_task`，而 `esp_console_start_repl` 仅向它发 notify；调用者线程跑 linenoise 与内置任务抢 UART1 且 stdio 指 UART0→读不到输入刷 prompt。修正：保留 new_repl 的 UART 初始化、不调 start_repl（内置任务未被唤醒永久阻塞不抢输入），spawn 自有 `QemuReplTask`、任务内 fopen `/dev/uart/<N>` 重设 stdio 到控制台 UART。
- **D-9**：`say 你好` 文本为空的真因——IDF `linenoise()` 返回前 `sanitize()` 用 `isprint()` 逐字节过滤，C locale 下 UTF-8 中文字节（0x80–0xFF 作 signed char 为负）判不可打印整段删除→只剩 `say `、空文本静默。修正：REPL 读行改自写 `ReadLine()` 直接从控制台 UART `FILE*` 逐字节读（UTF-8 原样、零 ASCII 过滤），保留最小行编辑（UTF-8 退格/Ctrl+C/吞 ESC），高级行编辑让位于中文支持；空文本回显 `usage: say <文本>`。
- **D-4**：老工程 `xiaozhi-esp32-embedded/specs/qemu/` 保留不动（核对属老工程，非误写），跨工程引用写全路径、不复制知识库（避免双份漂移）。
