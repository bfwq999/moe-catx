#ifndef BOARD_QEMU_CONSOLE_REPL_H_
#define BOARD_QEMU_CONSOLE_REPL_H_

#include <vector>

#include <esp_console.h>
#include <esp_err.h>

// QEMU 虚拟板的交互式控制台 REPL（REQ-3~REQ-7，specs/qemu）。
//
// 归属：板级自持输入源（REQ-31 / REQ-6）—— 实现位于板级组件 components/board_qemu/，
//       **不依赖 main/**（依赖方向 main → board_<x> → framework 不可反转）。
// 通道：UART1。QEMU esp32s3 的第 2 个 -serial 即 guest UART1（chardev 直连寄存器，
//       不经 GPIO 矩阵），用户侧固定 tcp::5557；详见 specs/qemu/design.md §1.3。
// 对照：老工程 main/boards/qemu/esp32-s3-qemu/esp32-s3-qemu.cc 的 StartConsoleRepl()。
//       老实现额外做的 UART0↔UART1 GPIO 交叉（configure_uarts/connect_uarts）在 QEMU 下
//       冗余（QEMU-ISSUE-5），本工程不迁。
//
// 应用 REPL 命令归位（REQ：应用命令归位）：与具体应用相关的命令（say → 小智应用、
// human → 数字人应用 ……）不再硬编码在板级，而是由各应用经 ReplExtension 注册到本注册表，
// board 用 qemu 时由 StartConsoleRepl 统一挂载；REPL 循环把整行原始 UTF-8 输入交给各扩展的
// HandleRawLine 处理（绕过 esp_console 中文分词）。注册入口在板级，依赖方向 main → board_qemu
// 合规（见 main/CMakeLists.txt 注释：非 qemu 板须将 board_qemu 从 main 依赖移除）。

namespace board_qemu {

// 控制台命令归一回调：板级把命令翻成语义事件后返回 ESP_OK；未知命令返回 ESP_FAIL。
// 以「void* + 函数指针」注入，避免 REPL 反向依赖具体板型（偏差 D-2）。
using ConsoleCommandHandler = esp_err_t (*)(void* ctx, const char* cmd);

// 启动 REPL（esp_console 自持后台任务，立即返回，不阻塞调用方）。
// 重复调用返回 ESP_ERR_INVALID_STATE；未启用 CONFIG_BOARD_QEMU_CONSOLE_REPL 时返回
// ESP_ERR_NOT_SUPPORTED（调用方无需 #ifdef）。
esp_err_t StartConsoleRepl(void* ctx, ConsoleCommandHandler handler);

// 扩展点（REQ-6）：注册额外的控制台命令（须在 StartConsoleRepl 之后调用）。
// 供后续业务命令（board / net / say / listen…）经板级入口追加，避免把板级逻辑搬进 main。
esp_err_t RegisterConsoleCommand(const esp_console_cmd_t* cmd);

// 业务命令回显出口（REQ-9）：直写 REPL 会话 UART1，保证 REPL 会话（telnet 5557）内可见；
// 供板内命令 func（如版本/堆）与已注册应用扩展回显。实现见 qemu_console_repl.cc。
void ReplWrite(const char* s);

// ── 应用 REPL 命令扩展（REQ：应用命令归位）──────────────────────────────────────
// 各应用（main 内）实现 ReplExtension，经 RegisterReplExtension 注册到本注册表；board 用 qemu
// 时 StartConsoleRepl 遍历注册其命令（含 help 占位），REPL 循环把整行原始 UTF-8 输入交给各扩展
// 的 HandleRawLine 处理（绕过 esp_console 中文分词）。依赖方向 main → board_qemu（REQ-6 合规）。

// 中立命令描述：func 为 esp_console 兼容签名，但本结构不依赖 esp_console 头，
// 故应用（main）实现扩展时无需引入 esp_console；board_qemu 负责转 esp_console_cmd_t 注册。
struct ReplCommand {
    const char* command;   // 命令名
    const char* help;      // 帮助文本（help 列表展示）
    int (*func)(int argc, char** argv);  // 命令处理函数（esp_console 兼容签名；仅 help/参数化用）
};

// 应用 REPL 扩展接口：say → 小智应用、human → 数字人应用…… 各自实现并注册。
class ReplExtension {
public:
    virtual ~ReplExtension() = default;
    // 返回本扩展要注册的命令（help 展示 / 参数化命令）；StartConsoleRepl 遍历注册。
    virtual void GetCommands(std::vector<ReplCommand>& out) const = 0;
    // 处理整行原始 UTF-8 文本（绕过 esp_console 中文分词）。返回 true 表示已消费该行。
    virtual bool HandleRawLine(const char* line) = 0;
};

// 全局注册表（main → board_qemu，依赖方向合法）：应用在 Init 时注册自身扩展（无论 REPL 是否
// 启用均安全，仅作记录；未启用 CONFIG_BOARD_QEMU_CONSOLE_REPL 时 StartConsoleRepl 为空实现、不遍历）。
void RegisterReplExtension(ReplExtension* ext);
size_t ReplExtensionCount();
ReplExtension* GetReplExtension(size_t i);

// 解析「前缀命令 + 原样文本」：line 须以 prefix 开头（prefix 不含空白），其后紧跟 ASCII/全角
// 空白则剥离，返回指向 line 内部的原样文本（UTF-8 原样）；不匹配返回 nullptr。
// 供扩展 HandleRawLine 复用（say / human 共用 UTF-8 解析纪律，design D-9）。
const char* MatchReplPrefix(const char* line, const char* prefix);

// REPL 输出出口（StartConsoleRepl 启动后注册为 ReplWrite，供扩展回显；未注册则静默）。
using ReplOutputFn = void (*)(const char*);
void SetReplOutputSink(ReplOutputFn fn);
void ReplOutput(const char* s);

}  // namespace board_qemu

#endif  // BOARD_QEMU_CONSOLE_REPL_H_
