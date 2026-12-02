# 接口设计：xiaozhi-esp32-embedded2 子工程 · qemu 组件（现状）

- 契约来源：本文件即 embedded2 侧 `board_qemu` REPL 接口契约的定义处；命令名/参数/常量口径见 `data-model.md`，验证命令见 `quickstart.md`。
- 落点：`xiaozhi-esp32-embedded2/components/board_qemu/`（`include/qemu_console_repl.h` + `qemu_console_repl.cc` + `qemu_board.cc` 接线）。
- 分层：对外契约见 §1；跨接口流程见 §2；内部模块边界见 §3；偏差与对齐记录见 §4。

## 1. 对外契约接口（`namespace board_qemu`）

### `StartConsoleRepl(void* ctx, ConsoleCommandHandler handler)` —— 启动 REPL  [覆盖 AC-2, AC-5, AC-6, AC-9]  [稳定性：契约不变]
- 入参：`ctx`（板实例借用指针）+ `handler`（命令归一回调，`esp_err_t(*)(void*, const char*)`）；以「上下文指针 + 函数指针」注入，REPL 不反向依赖具体板型（偏差②/D-2）。
- 出参：`esp_err_t`——重复调用 `ESP_ERR_INVALID_STATE`；未启用 `CONFIG_BOARD_QEMU_CONSOLE_REPL` 时 `ESP_ERR_NOT_SUPPORTED`（调用方无需 `#ifdef`）。
- 失败语义：`esp_console_new_repl_uart` 失败 `ESP_LOGE` 返错；REPL 任务创建失败 `ESP_LOGE` 返 `ESP_FAIL`。
- 处理逻辑（现状）：UART1 建 esp_console repl（prompt `qemu> `）→ 显式恢复 UART0 非阻塞（绝不调 `use_driver`，否则无驱动 UART0 触发日志递归死循环崩溃）→ 注册板级诊断/语义命令 `kCommands` → **遍历 `ReplRegistry()` 挂载已注册应用扩展命令** → 注册 help → 设输出 sink → `xTaskCreatePinnedToCore(QemuReplTask,…)`（**不调 `esp_console_start_repl`**，内置任务不被唤醒、不抢 UART，见 §2/偏差④）。
- 变更记录：`20261020_qemu` 迁移登记（含应用扩展挂载循环，为现状新增，偏差⑩/⑪）。

### `RegisterConsoleCommand(const esp_console_cmd_t* cmd)` —— esp_console 命令扩展点  [覆盖 AC-5]  [稳定性：契约不变]
- 用途：注册额外 esp_console 命令；须 `StartConsoleRepl` 已起 REPL 后调用（esp_console 要求命令在 start_repl 前就位）。
- 现状：业务命令（say/human）改走 §1 的 `ReplExtension` 通道；本 API 保留为底层 esp_console 注册入口。未启用 REPL 时 `ESP_ERR_NOT_SUPPORTED`。
- 变更记录：`20261020_qemu` 迁移登记。

### `ReplWrite(const char* s)` —— 业务/诊断命令回显出口  [覆盖 AC-3, AC-7, AC-9]  [稳定性：契约不变]
- 行为：把字符串直写 REPL 会话 UART1（`uart_write_bytes(BOARD_CONSOLE_UART_NUM,…)`）。
- 为什么需要（偏差③/D-6）：PICOLIBC 下 esp_console 任务 stdout 走默认 console（UART0 日志口），业务命令 printf 在 REPL 会话（telnet 5557）内不可见；故回显须经本函数。未启用 REPL 时空实现。
- 变更记录：`20261020_qemu` 迁移登记。

### REPL 应用扩展通道（**现状新增能力，AC-9**）  [覆盖 AC-9, AC-5]  [稳定性：契约（新）]
板级暴露的应用命令注册表，供各应用把自身 REPL 命令挂进板级 REPL（应用命令归位）：
- `struct ReplCommand { const char* command; const char* help; int (*func)(int, char**); }`——中立命令描述（不依赖 esp_console 头，main 实现扩展无需引入 esp_console；board_qemu 负责转 `esp_console_cmd_t` 注册）。
- `class ReplExtension`（纯虚）：`GetCommands(std::vector<ReplCommand>&)`（返回本扩展要注册的命令，含 help 占位/参数化命令）；`HandleRawLine(const char* line)`（处理整行原始 UTF-8 文本，绕过 esp_console 中文分词，返回 true 表示已消费）。
- 注册表 API：`RegisterReplExtension(ReplExtension*)` / `ReplExtensionCount()` / `GetReplExtension(size_t)`——**始终编译**（`#ifdef` 之外），未启用 REPL 时仅作记录、`StartConsoleRepl` 空实现不遍历，避免 main 链接失败。
- UTF-8 前缀解析公共辅助：`MatchReplPrefix(const char* line, const char* prefix)`——line 以 prefix 开头且其后紧跟行尾/ASCII 空白/全角空格 U+3000 时返回剥离空白后的原样文本（UTF-8 原样），不匹配返回 `nullptr`；供扩展 `HandleRawLine` 复用（say/human 共用 UTF-8 解析纪律）。
- 输出 sink：`SetReplOutputSink(ReplOutputFn)`（`StartConsoleRepl` 后注册为 `ReplWrite`）/ `ReplOutput(const char*)`——扩展回显经此间接走 UART1。
- 依赖方向：`main → board_qemu`（应用 include `qemu_console_repl.h` 并注册，选中 qemu 板时链接 board_qemu；非 qemu 板移除，见 §4 偏差⑩）。
- 变更记录：`20261020_qemu` 迁移登记（对齐补录：现码 ReplExtension 机制 + human 挂载，旧清单无承载）。

### `QemuCodecDevice` 音频输入输出接口（REC/PLAY FIFO）  [覆盖 AC-11]  [稳定性：契约（新）]
QEMU 虚拟板音频 codec（MMIO 0x6000F000 系统声音）设备能力，验证 QEMU 支持声音输入/输出且不阻塞、不连服务：
- `Init()`：读 `QEMU_AUDIO_REG_SIGNATURE`，命中 `0x51415544` 置 `present_=true`（接入系统声音），否则 `ESP_LOGW` 静音返回、不阻塞启动；随后 `ApplyVolume()` 用默认音量初始化缩放系数。
- `StartInput(cb,ctx)` / `StopInput()`：置/清 `QEMU_AUDIO_REG_CTRL` 的 rec_en 位（b1）。
- `Read(int16_t* dest, int samples)`：从 REC FIFO 读取实际可用样本（只读 `QEMU_AUDIO_REG_REC_AVAIL` 个字、不补零），不足填零但返回实际到达数；`present_=false` 时 memset 静音并返回 0。
- `StartOutput(cb,ctx)` / `StopOutput()`：置/清 `QEMU_AUDIO_REG_CTRL` 的 play_en 位（b0）。
- `Write(const int16_t* data, int samples)`：向 PLAY FIFO 写入（ring 满时只写可容纳部分、返回已写数）；写路径按 `out_volume_scale_` 缩放并截断到 int16 范围（`>32767→32767`、`< -32768→-32768`）。
- `SetMicMuted`/`SetAudioMuted`/`ApplyVolume`：音量(0-100)→`out_volume_scale_=volume/100.0`。
- 不依赖云端会话/WebSocket（区别于 xiaozhi-service 的会话音频运行闭环）；读写在 FIFO 空/满时快速返回（非阻塞）。
- 变更记录：`20261030_qemu_audio` 补规登记（落点 `components/board_qemu/qemu_codec.cc`；能力验证归口 qemu 组件 F-8/AC-11，会话闭环仍归 xiaozhi-service）。

### `QemuCodecDevice` AEC 参考通道与交织帧契约（**F-9 · 20261116_qemu-afe 新增**）  [覆盖 AC-12, AC-13, AC-14, AC-15]  [稳定性：契约（新）]
QEMU 虚拟音频设备（MMIO `0x6000F000`，QEMU 仓 `hw/xtensa/esp32s3_qemu_audio.c` + `include/hw/xtensa/esp32s3_qemu_audio.h`）为 AEC 提供播放参考通道，固件以交织帧消费（设计真源 `./design.md` §5）：
- **QEMU 侧寄存器契约**：`QEMU_AUDIO_REG_CTRL` 新增 **b3=`ref_en`**（b0=play_en、b1=rec_en、b2=reset 保持）；默认 0=rec 流单声道（现状行为）；置 1 后 rec ring 输出交织帧流，置/清位时 QEMU 清空 rec ring 与参考历史缓冲。ref_en=1 时每个 32-bit 字 = 1 帧：**低 16 位=mic 样本、高 16 位=ref 样本**（LE 内存序即 `int16 [mic, ref]`），`QEMU_AUDIO_REG_REC_AVAIL` 保持「32-bit 字数」（=帧数）。
- **固件 `Read(int16_t* dest, int samples)`（ref_en 生效时）**：`samples`=**总交织样本数**（须偶数，帧数=`samples/2`），逐帧输出 `[mic, ref]`——与 waveshare（ES7210 ch0/ch1）/ moE（软件回环）跨板契约统一；未生效（旧 QEMU/未启用）维持单声道现状语义（`samples`=mono 样本数）。
- **`input_reference()` / `input_channels()` 覆写**：参考能力生效时返回 `true` / `2`（交织）；否则 `false` / `1`。`afe_config->aec_init = codec_->input_reference()`（F-18 既有装配）在 qemu 板据此取值。
- **能力探测与退化（AC-14）**：板级 `Init()` 惰性一次性探测（`EnsureDetected`，`std::call_once` 并发安全：签名判定 + 置 CTRL b3 后读回校验）+ `StartInput` 幂等重置位——读回一致置 `ref_capable_=true` 走交织；不一致（旧 QEMU 二进制掩掉 b3）置 `ref_capable_=false` 走 mono，维持半双工，不崩溃不自激；getter 内保证「先探测后取值」（音频任务可早于板级 Init 装配 AFE）。`StopInput` 只清 rec_en、保留 ref_en（rec 流格式恒与读方交织口径一致）；能力=设备属性，不随会话启停变化。
- **无固件参考缓冲**：`Write()` 不存播放 PCM（参考由 QEMU 侧「写宿主」时刻旁路、时间戳配对交织，见 `./design.md` §5.1）；固件无 `kRefDelaySamples` 类软件回环参数（与 moE 板差异点）。
- 变更记录：`20261116_qemu-afe` 新增本段（方案乙：QEMU 供参考通道 + 固件 AEC；QEMU 仓改动列工程约束例外，见 spec.md「运行载体边界」）；`F-9-CHA-01` 修订探测点（StartInput → Init 惰性 EnsureDetected + StartInput 幂等，设计真源 `./design.md` §5.2/§7）并补充 StopInput 保留 ref_en 与能力常开语义。

### `QemuWakeDevice` 本地唤醒检测接口（**F-10 · 20261117_qemu-wake 新增**）  [覆盖 AC-16~23]  [稳定性：契约（新）]
QEMU 虚拟板本地语音唤醒检测 + 称呼命令词检测（板级 `components/board_qemu/qemu_wake.cc` + `include/qemu_devices.h`，设计真源 `./design.md` §5.7），替代原「降级桩 + REPL `wake` 语义命令等效输入」：
- `Init()`：构造 `EspWakeWord detector_`（板级无关共享组件 `components/wake_word`，封装 esp-sr WakeNet），`Initialize("/assets/wake_word")` 从 assets 分区统一模型根加载默认词模型（wn9l_nihaoxiaozhi_tts3 出厂预置；失败 warn 降级、`IsAvailable()=false`，不崩）。附 `codec_`（`QemuCodecDevice*`，板级 Init 注入）。〔20261118_wakenet-switch：原 `EspMultiNet multinet_` 双检测器形态移除〕
- 采集任务：`codec_->Read(stereo_buf_.data(), kCaptureChunk*ch)` → ref_en 交织时取每帧低 16 位（mic/ch0）降混单声道、mono 时直取 → `detector_.Feed(mono_buf_.data(), frames)`（单一检测器）；`n<=0` 时 `vTaskDelay(pdMS_TO_TICKS(2))` 让出。采样率与模型一致（16kHz）、不重采样。
- 命中上报：`detector_.OnWakeWordDetected([this](const std::string& word){ EmitWakeWord(word.c_str()); })` —— 只报硬件事实（承 wake REQ-2），下游收敛入口/会话启动零改动；词值来自检测器（随装载模型变化）。
- `SetWakeWordModel(const char* model_name)` override（20261118_wakenet-switch AC-24，承 wake F-7）：`detector_.SetModel(kModelPath, model_name)` 成功返 `ESP_OK` / 目标缺失返 `ESP_ERR_NOT_FOUND`（保持默认词装载）/ 非法名拒绝；缺省基类口径 `ESP_ERR_NOT_SUPPORTED`（无该能力板自动降级）。下载与编排归应用侧 `WakeModelUpdate`（OTA/WS 下发缝，真源 wake api §6）。
- 模型资产（**统一模型根，20261118_wakenet-switch 修订**）：`/assets/wake_word/` 仅含出厂默认词 `wn9l_nihaoxiaozhi_tts3/`（`mn6_cn/`、`fst/` 移除，释放 ≈3.6MB）；下载的新模型由应用侧写入同根后经 `esp_srmodel_deinit` → 重扫装载（esp-sr 目录模式全局单例）；工程级 `CONFIG_MODEL_IN_SDCARD=y`；esp-sr 算法库 esp32s3 无条件链接，无需其它模型选择变更（见 design §5.7）。
- 构建接线：`components/board_qemu/CMakeLists.txt` `REQUIRES` 含 `wake_word`（单检测器承载）；framework 设备抽象换代（删 `SetWakeCommand`、增 `SetWakeWordModel` 缺省 `ESP_ERR_NOT_SUPPORTED`）/ `main/` 应用唤醒链路收敛入口零改动；三板 `EspMultiNet`/mn6 PSRAM 门/kMultiNetModelPath 全删（AC-24 静态面）。
- 变更记录：`20261117_qemu-wake` 新增本段（用户「给 qemu 增加 wake 能力 / 直接调用 wake 模型」；归 qemu F-10/AC-16~20；联动 wake AC-2 口径同步）；`F-CHA-04` CHK-2 裁定扩围（用户「multinet 一并做」）：补 `EspMultiNet`/`SetWakeCommand` 契约与 mn6_cn 资产（AC-21~23），删「multinet 不在本期」旧口径。

## 2. 跨接口/全局流程

### 2.1 REPL 分发循环（`QemuReplTask`，现状）  [覆盖 AC-2, AC-3, AC-4, AC-7, AC-9]
```
QemuReplTask:
  fopen("/dev/uart/<UART1>") 得 in/out; setvbuf 非阻塞;
  picolibc: 仅设本任务 tls_stdin/tls_stdout = UART1（绝不触碰全局 stdout/stderr，否则全系统日志混入 REPL）
  while true:
    line = ReadLine(in, out, prompt)        // 自写读行，UTF-8 原样入行（非 linenoise，绕 sanitize，ISSUE-6/偏差⑤）
    if line==nullptr: vTaskDelay(10); continue   // 后端断开避免空转
    linenoiseHistoryAdd(line)
    consumed = false
    for ext in ReplRegistry(): if ext.HandleRawLine(line): consumed=true; break   // ① 先交应用扩展（say/human）
    if not consumed: esp_console_run(line)  // ② 回落标准命令（诊断/语义）；NOT_FOUND→"Unrecognized command"
    linenoiseFree(line)
```
- 语义命令（wake/screen/power/skip/ok/prov/abort）经 `CmdInput → handler(ctx, argv[0]) → QemuBoard::OnConsoleCommand → ConsoleCommandToEvent → framework::Board::EmitInput` 归一广播；未知返 `unknown input command`。
- 输出：`ReplPrintf`/`ReplWrite` 直写 UART1（非 printf）。
- 变更记录：`20261020_qemu` 迁移登记（分发顺序「先扩展后标准」为现状，偏差⑩/⑪）。

### 2.2 板级接线时序（`qemu_board.cc::QemuBoard::Init()`）  [覆盖 AC-2, AC-4, AC-5]
`display_.Init() → codec_.Init() → network_.Init() → wake_.Init() → board_qemu::StartConsoleRepl(this, &QemuBoard::DispatchConsoleCommand)`；置于 `framework::App::Init()` 的 `board_->Init()`（状态机自订阅/事件监听就位之后）⇒ 命令触发的事件有订阅者消费（REQ-6/偏差②）。板级不 `#include` 任何 `main/` 头。
- 变更记录：`20261020_qemu` 迁移登记（含 `wake_.Init()` 现状接线，唤醒设备归 wake 组件、非本 REPL 环境范围）。

## 3. 内部模块边界说明（非对外契约）

- `qemu_console_repl.cc` 匿名命名空间：诊断/语义 `Cmd*` 函数、`kCommands[]`、`ReadLine`/`BackspaceUtf8`/`ReplPrintf`、`QemuReplTask`；变更不触发跨子工程评审。
- `board_qemu` 命名空间（`#ifdef` 外）：注册表 + `MatchReplPrefix` + 输出 sink（始终编译）。
- picolibc 符号约定：`extern "C" __thread FILE* tls_stdin/tls_stdout`（须在任何 namespace 外声明配 `extern "C"`，否则 C++ mangle 后链接找不到 console 组件 C 符号）。
- 可测性：REPL 依赖 UART/esp_console/linenoise，不可 host 编译（无 host 单测目录，符合现状；AGENTS「能 host 就不 QEMU」在此为不适用例外，运行验证走 boot L2 REPL 冒烟）。

## 4. 偏差与对齐记录

- **偏差①（同源判定，2026-09-22）**：老工程 `xiaozhi-esp32-embedded/specs/qemu/`（REQ-1~8，全指 embedded）经核对属老工程、非误写，**保留不动**；本组件服务 embedded2，跨工程引用写全路径、不复制其知识库条目（避免双份漂移）。
- **偏差②（D-1/D-2/D-6，2026-09-22）**：① 老工程 REPL 的 `configure_uarts()/connect_uarts()`（UART0↔UART1 GPIO 交叉）**不迁**（QEMU chardev 直连寄存器，交叉冗余且 `uart_driver_install(UART0)` 冲突 abort 风险，ISSUE-5）；② 板级与 REPL 以「`void*` + 函数指针 trampoline」注入，不改框架 `Board` 接口。
- **偏差③（D-6，2026-09-26）**：`say` 命令回显须经 `ReplWrite` 直写 UART1（printf 走 UART0、REPL 会话不可见）；曾误把 `CmdSay` 写进 `application.cc`，一度回退为板级自持产 `kUserText`（后由偏差⑪再演进）。
- **偏差④（D-8，2026-09）**：不 `esp_console_start_repl`（内置 repl 任务与本循环抢同一 UART1、调用线程 stdio 指 UART0 → 无限刷 prompt 空转）；改 spawn 自有 `QemuReplTask`，任务内把本任务 stdio（picolibc 走 TLS）重设到 UART1，单实例读 UART1，后端断开 `vTaskDelay(10)`。
- **偏差⑤（D-7→D-9，2026-09-26）**：`say` 中文被吞——先误判 esp_console `split_argv` 的 `isspace`（D-7），实为 IDF `linenoise()` 返回前 `sanitize()` 用 `isprint()` 删 UTF-8 中文字节（D-9）。修正：自写 `ReadLine()` 逐字节原样入行（非 linenoise），保留最小行编辑（UTF-8 退格/Ctrl+C/吞 ESC）；空文本回显 `usage: say <文本>`（REQ-9「不得静默」）。运行绿 BLOCKED（round3 宿主 signal 11），历史留档。
- **偏差⑥（知识库累积，REQ-2）**：随参数基线演进补录 ISSUE-7（octal PSRAM ↔ `mspi_init` abort）/ISSUE-8（`-m 8M→16M` OOM）/ISSUE-9（单 serial → UART1 无 chardev）；条目只增不删（防丢失反例）。
- **偏差⑦（迁移工具，2026-10-20）**：自检脚本 `artifacts/verify_qemu_spec.py` 的内置路径 `ROOT/specs/qemu/` 与 C1 判据（`requirements.md/spec.md/design.md/tasks.md` 四文件 + README 登记 `specs/qemu/`）仍锚**旧四文件布局**；迁移至五件套后（design.md→plan/、四文件→spec/plan/tasks/review）其 C1/C3 会失配。迁移轮**不重跑、不改脚本**（任务约束：不动代码/不跑构建、脚本作 artifact 留档）；脚本重锚列未闭环 V1。历史 PASS（2026-09）留档。
- **偏差⑧（参数基线漂移，2026-10-20 迁移核实）**：旧 design §1.1「`.vscode/settings.json` 与 `run_qemu_5557.sh` 两处必须一致」现**已破**：`run_qemu_5557.sh` = `-m 16M`/octal PSRAM/`w25q80 0x1000000(16MB)`/双 `-serial`(5555+5557)；`.vscode` = `-m 16M`/octal PSRAM/`w25q80 0x2000000(32MB)`/单 `-serial`(5557)。flash 尺寸与 serial 数量不一致。按现码事实登记（不改），新增 `check_qemu_params.sh`（AC-10）作可判定核对；IDE 侧对齐列未闭环。
- **偏差⑨（语义命令枚举，2026-10-20）**：旧 REQ-5 命令枚举仅 `wake/screen/power/skip/ok/prov`，现码 `ConsoleCommandToEvent` 另含 **`abort`→`framework::Board::kUserAbort`（主动退出会话/回退钟表，REQ-22 修复）**；`Kconfig` help 文本现未枚举 abort。补录为 AC-8；命令注册表项与归一表一致性随实现核对（abort 经归一表可达）。
- **偏差⑩（依赖方向反转，REQ-6 语义按现状重述，2026-10-20）**：旧 REQ-6/AC-5 强调「板级不依赖 main 且 `main` 不依赖 `board_qemu`、`application.cc` 零 qemu 代码」。现码业务命令归位为应用侧 `ReplExtension`：`application.cc`/`xiaozhi_app.cc` `#include "qemu_console_repl.h"` 并 `RegisterReplExtension`，工程根 CMake 在 `BOARD=qemu` 时 `main` 链接 `board_qemu`（`MAIN_BOARD_DEP`）、定义 `XIAOZHI_BOARD_QEMU_REPL`。**不变量收敛为「板级不反向 `#include` main」**（仍成立），`main → board_qemu` 方向合规；非 qemu 板须移除 board_qemu 依赖（CMake 注释）。AC-5 判据据实重述。
- **偏差⑪（say 实现归属演进，REQ-9 语义按现状重述，2026-10-20）**：旧 REQ-9/D-6 把 `say` 定为板级自持（`QemuBoard::CmdSay/OnUserText` 产 `Board::kUserText` 语义事件、App 消费转发 `XiaozhiApp::SendUserText`）。现码：`say` 在 `main/xiaozhi/xiaozhi_repl.cc::XiaozhiRepl::HandleRawLine` 经 `MatchReplPrefix` 取原样文本后**直接调 `app::App::SendUserText`**（不再经 `kUserText` 事件中转）；`human` 同构（`DigitalHumanRepl`→`App::HandleHumanCommand`）。`framework::Board::kUserText/kHumanAction` 枚举与 `UserTextInfo` POD 仍在（历史遗留、现无投递方），记为可清理候选（不属本轮、不动码）。AC-7 判据「say 可用且支持中文」的**可观测结果不变**（中文整行原样上行、未就绪有失败提示），仅承载路径由「事件中转」改为「扩展直调」。
- **交叉一致性（迁移核实，非偏差）**：`CONFIG_OTA_URL="http://10.0.2.2:8003/xiaozhi/ota/"`（slirp 宿主口径，`check_qemu_params.sh` 判定）与 `specs/specs/ota/specify/` 组件一致；QEMU 音频 codec 设备的**输入输出能力验证**（REC/PLAY FIFO 读写、限幅/缩放、不阻塞）归本组件（F-8/AC-11）；**会话/音频运行闭环**（上行 pacing/削波/连接服务）仍归 `specs/specs/xiaozhi-service/specify/`（AC-27）；启动链路 L2 十二项断言（`test/boot/run_boot_test.sh`，REPL 冒烟 human on/sad/off）归 `specs/specs/xiaozhi-service/specify/`（AC-44，PARTIAL 留档），本组件仅登记「REPL 通道为 L2 运行载体」；QEMU 空 `StartConfigAp/StopConfigAp`（仅打印返 ESP_OK）+ `ScanWifiAps` 固定列表归 `specs/specs/wifi-provisioning/specify/`。均与现码一致，无冲突需上报。
- **对齐⑫（F-9 AEC 参考通道，20261116_qemu-afe）**：QEMU 音频设备能力面由「REC/PLAY FIFO 输入输出（F-8）」扩为「+ AEC 参考通道与 `[mic,ref]` 交织帧（F-9）」；QEMU 仓 `hw/xtensa/esp32s3_qemu_audio.{c,h}` 列工程约束「不改虚拟设备实现」**例外**（xiaozhi 自持定制虚拟音频设备，非上游第三方；其余虚拟设备与 QEMU 通用模拟能力仍不改）。连带同步：`specs/specs/xiaozhi-service/specify/spec.md` F-18/AC-103（全双工范围「仅真机 AEC 板」→「真机 AEC 板 + QEMU 具备参考通道时」）与 design §3.7、DEC-1 口径；`qemu_wake.cc` 唤醒输入须由单声道假设改交织降混（同 moE/waveshare 口径，见 `./design.md` §5.4）。方案乙（QEMU 供参考 + 固件 AEC）为用户拍板；形态 A（CTRL b3 `ref_en`）采推荐留痕待复核（`./checklists.md`）。
- 变更记录：`20261118_wakenet-switch` wake 段改写（MultiNet 双检测器口径废止 → 单检测器 + `SetWakeWordModel` 热装载；资产仅默认词；framework 接口换代）（batchId `20261118_wakenet-switch-01`；对端需求份 qemu F-CHA-07 / wake F-CHA-03 / xiaozhi-service F-CHA-03）。
