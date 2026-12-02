# QEMU（运行环境 + 交互式 REPL）完成报告（合并总工单 20261020_qemu）

> 本文件聚合 4 个需求/增轮的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/qemu/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。**迁移轮不跑 `idf.py build`、不启动 QEMU；历史运行结论照旧留档、不虚构新结果。**

## 20260922_qemu

#### [specify→implement] 2026-09-22 首轮（VERIFY round1：REQ-1~8，AC-1~6 全 PASS）

- **实现**：新建 embedded2 的 QEMU 运行环境单一事实源（旧 design §1 参数基线逐项"为什么" + §2 知识库 QEMU-ISSUE-1~6）；板级自持 esp_console REPL（UART1，`components/board_qemu/qemu_console_repl.{h,cc}`，`void*+函数指针` 注入、不反向依赖 main、不改框架 `Board`）；诊断命令 version/heap/tasks/restart；语义命令 wake/screen/power/skip/ok/prov 经 `ConsoleCommandToEvent` 归一广播、未知失败提示；`qemu_board.cc::Init()` 末尾接线；`Kconfig` `BOARD_QEMU_CONSOLE_REPL`(默认 y) + `CMakeLists` 源/依赖 + `config.h` UART 宏。
- **验证**：`idf.py build` 退出 0；QEMU（AI 侧 5595/5596）连 REPL `qemu>` + `help`/`version`/`heap`/`tasks`/`wake` 逐条实测 PASS（round1）；`verify_qemu_spec.py`（旧路径时代）退出 0。
- **偏差**：D-1 GPIO 交叉不迁、D-2 trampoline 注入；同源判定老工程 specs/qemu 保留（D-4）。

## 20260926_qemu-say

#### [implement] 2026-09-26 say 增量轮（VERIFY：BUILD PASS，round2）

- **实现**：`say <文本>` 构造小智协议 `listen` detect 文本消息经云端会话上行，支持 UTF-8 中文；当时定调板级自持（`QemuBoard::CmdSay/OnUserText` 产 `Board::kUserText`、`app::App::OnEvent` 消费转发 `XiaozhiApp::SendUserText`，application.cc 零 qemu 代码）；回显经 `ReplWrite` 直写 UART1。
- **说明**：初版误把 `CmdSay` 写进 application.cc，按架构纪律回退为板级自持（D-6）；**该「板级自持 + kUserText 中转」架构后被 20261020_qemu 迁移核实为已再次演进（应用命令归位），见迁移轮与偏差⑪**。

#### [implement] 2026-09-26 say 中文修复轮（VERIFY：BUILD PASS，运行绿 BLOCKED，round3 PARTIAL）

- **修复链**：红——`say 你好世界` 回显 `>> 已发送文本: `（空）、服务端无上行。初判 esp_console `split_argv` 分词（D-7）→ 真因 IDF `linenoise()` 返回前 `sanitize()` 用 `isprint()` 过滤 UTF-8 中文字节（D-9）。修正：自写 `ReadLine()`（+ `BackspaceUtf8`）逐字节原样入行绕开过滤（Q13）；空文本回显 `usage: say <文本>`（Q14，REQ-9 不得静默）。
- **验证**：`idf.py build` 退出 0（BUILD PASS）。**运行绿 BLOCKED**——AI 侧 QEMU 连续 4 次 signal 11 / guest 卡 "Loaded app from partition"（WSL 宿主劣化，非固件），待宿主恢复/用户侧重启 QEMU 复验（转未闭环 V2）。

## 20261020_qemu 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS）

- **交付**：旧四文件（`specs/qemu/` requirements/spec/design/tasks + `.loop-state.json` + `artifacts/verify_qemu_spec.py`）→ 聚合根五件套 `specs/specs/qemu/`（spec F-1~F-7 + 契约/基线/约束 + P-1/P-2；unittest TP-1~10；plan 五份：plan.md（主纲 + 问题知识库 ISSUE-1~9）/data-model.md（参数基线逐项 + 命令表 + 串口映射 + 常量）/embedded2-api.md（REPL 契约 + 应用扩展通道 + 偏差①~⑪）/quickstart.md/checklist.md；tasks T1~T7 + 未闭环 V1~V5；review 三节归档；`.loop-state.json`）+ `artifacts/verify_qemu_spec.py`（复制留档）+ 本合并总工单。
- **对齐修正**（现码为事实源，逐项 read/grep 核实，不改代码）：
  1. **业务命令归属反转（应用命令归位）**：`say` 现由 `main/xiaozhi/xiaozhi_repl.cc::XiaozhiRepl` 经 `ReplExtension`/`RegisterReplExtension` 注册、`HandleRawLine` 整行 UTF-8 直调 `App::SendUserText`；`human` 由 `DigitalHumanRepl` 注册（新增）；依赖方向 `main → board_qemu`（仅 qemu 板链接）⇒ F-5/F-7 按现状重述、AC-5 不变量收敛「板级不反向依赖 main」（偏差⑩）、AC-7 承载路径重述可观测结果不变（偏差⑪）、补录 AC-9；遗留 `kUserText/kHumanAction` 枚举清理候选记 V5。
  2. **参数基线漂移**：`-m 8M→16M`、octal 16MB PSRAM、`w25q80` run 脚本 16MB、双 serial；`.vscode`(32MB/单 serial) 与 `run_qemu_5557.sh`(16MB/双 serial) 不一致 ⇒ data-model §1 按现码重写、偏差⑧、新增 AC-10（`check_qemu_params.sh` 可判定 + 漂移登记）、知识库补录 ISSUE-7/8/9。
  3. **语义命令补 abort**：`ConsoleCommandToEvent` 含 `abort→kUserAbort`（REQ-22）⇒ 补录 AC-8、偏差⑨（Kconfig help 未更新）。
- **交叉一致性核实**：`CONFIG_OTA_URL=http://10.0.2.2:8003/xiaozhi/ota/` 与 `specs/specs/ota/`（QEMU 构建主闸、slirp 地址口径）一致；QEMU 音频 codec MMIO `0x6000F000` 系统声音 + boot L2 十二项断言 PARTIAL 归 `specs/specs/xiaozhi-service/`（AC-27/AC-44）、QEMU 空 `Start/StopConfigAp` + `ScanWifiAps` 固定列表归 `specs/specs/wifi-provisioning/`；本组件相关条目与上述现码事实一致，无冲突需上报（冲突则以现码为准并记偏差，本轮无）。
- **旧文件矛盾校正**：`.loop-state.json` status `review` vs 三 md 头 `implementing`、REQ-9 say 架构、REQ-5 命令枚举、REQ-1「两处一致」——均按现码校正并留痕（DEC-1~DEC-5）；status 统一 implementing。
- **验证**：**迁移轮不跑构建、不启 QEMU、不重跑 verify 脚本**；quickstart §3/§4 静态判据符合现码（代码审查 + grep）；历史运行断言（round1 PASS、round3 BLOCKED、boot L2 PARTIAL）照旧留档；`.loop-state.json` `ran_build_or_qemu: false`。
- **边界纪律**：仅新建 `specs/specs/qemu/**` 与 `specs/changes/20261020_qemu/**`；不编辑共享索引（specs.md/changes.md/README）、不删旧 `specs/qemu/`、不编辑其他组件、不 git 写。索引改指新路径与旧目录处置由人工/后续统一收口。
- **遗留（转 tasks 未闭环）**：V1 verify 脚本重锚、V2 say 中文运行复验、V3 工程文档"为什么"收口、V4 参数三方对齐、V5 遗留符号清理候选。
- **人工终审**：待用户复核本迁移（结构变更 + 口径对齐；除「业务命令归属反转 / 参数基线对齐」两处现状修正外，需求语义无变更，AC-1~7 原号全保留、新增 AC-8~10 均有落码支撑）。
