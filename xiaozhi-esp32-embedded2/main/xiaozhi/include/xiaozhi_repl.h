#ifndef APP_XIAOZHI_XIAOZHI_REPL_H_
#define APP_XIAOZHI_XIAOZHI_REPL_H_

#include <string>
#include <vector>

#include "qemu_console_repl.h"  // board_qemu::ReplExtension（REPL 扩展入口，main → board_qemu）

namespace app {

class App;  // 前向声明（取 SendUserText 等派生取用点，避免循环依赖）

// 小智应用 REPL 扩展（REQ-9）：承载 `say` 命令——把文本当作用户说的话经云端会话上行。
// 注册入口在 board_qemu 的 REPL（UART1）：本类在 XiaozhiApp::Init 时经
// board_qemu::RegisterReplExtension 注册，board 用 qemu 时由 StartConsoleRepl 统一挂载
//（应用命令归位，REQ：应用命令归位）。
class XiaozhiRepl : public board_qemu::ReplExtension {
public:
    explicit XiaozhiRepl(App* app) : app_(app) {}

    // 注册 `say` 命令（help 占位；实际 UTF-8 文本由 HandleRawLine 整行解析，绕过 esp_console 分词）。
    void GetCommands(std::vector<board_qemu::ReplCommand>& out) const override;

    // 处理整行原始 UTF-8 文本：识别 "say" 前缀（含中文全角空白），提取文本上行。返回 true 表示已消费。
    bool HandleRawLine(const char* line) override;

private:
    static int CmdSay(int argc, char** argv);  // help 占位（实际走 HandleRawLine）
    App* app_ = nullptr;                        // 仅借用，不持有（实际指向 app::App）
};

}  // namespace app

#endif  // APP_XIAOZHI_XIAOZHI_REPL_H_
