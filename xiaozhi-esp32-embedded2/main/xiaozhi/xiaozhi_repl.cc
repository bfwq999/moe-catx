// 小智应用 REPL 扩展（REQ-9）：承载 `say` 命令。
// 文本由 REPL 循环经 board_qemu::MatchReplPrefix 整行提取（UTF-8 原样，绕过 esp_console 的
// isspace 中文分词），再经 app::App::SendUserText 由云端会话上行。回显经 board_qemu::ReplOutput
// 直写 REPL 会话 UART1。

#include "xiaozhi_repl.h"

#include <string>

#include "application.h"  // app::App::SendUserText（REPL say 命令出口）

namespace app {

void XiaozhiRepl::GetCommands(std::vector<board_qemu::ReplCommand>& out) const {
    out.push_back(board_qemu::ReplCommand{
        "say",
        "把文本当作用户说的话发给云端会话，例如 'say 你好世界'（支持中文，无需引号）",
        &XiaozhiRepl::CmdSay,
    });
}

int XiaozhiRepl::CmdSay(int argc, char** argv) {
    (void)argc;
    (void)argv;
    board_qemu::ReplOutput("usage: say <文本>\n");
    return 0;
}

bool XiaozhiRepl::HandleRawLine(const char* line) {
    // 解析 "say" 前缀 + UTF-8 原样文本（绕过 esp_console 中文分词）。
    const char* text = board_qemu::MatchReplPrefix(line, "say");
    if (text == nullptr) {
        return false;
    }
    if (text[0] == '\0') {
        board_qemu::ReplOutput("usage: say <文本>\n");
        return true;
    }
    const bool ok = (app_ != nullptr) ? app_->SendUserText(text) : false;
    if (ok) {
        std::string echo = ">> 已发送文本: ";
        echo += text;
        echo += "\n";
        board_qemu::ReplOutput(echo.c_str());
    } else {
        board_qemu::ReplOutput("say 失败：会话通道未就绪（云端未连接或协商中）\n");
    }
    return true;
}

}  // namespace app
