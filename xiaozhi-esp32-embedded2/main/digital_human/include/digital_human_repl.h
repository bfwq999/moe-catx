#pragma once
#include <vector>

#include "qemu_console_repl.h"  // board_qemu::ReplExtension / ReplCommand

namespace app {

class App;  // 前向声明

// 数字人 REPL 扩展（specs/digital-human REQ-5）：承载 `human` 命令。
// 把中文情绪/动作名或 on/off 映射到引擎命令字后，经 app::App::HandleHumanCommand 驱动数字人。
// 须在 REPL 启动（步④）前注册（于 App::SetupEventListeners 中）。
// 仅在 QEMU 板（CONFIG_BOARD_QEMU_CONSOLE_REPL）编译，依赖方向 main → board_qemu 合规。
class DigitalHumanRepl : public board_qemu::ReplExtension {
public:
    explicit DigitalHumanRepl(App* app) : app_(app) {}
    void GetCommands(std::vector<board_qemu::ReplCommand>& out) const override;
    bool HandleRawLine(const char* line) override;

private:
    static int CmdHuman(int argc, char** argv);  // esp_console 兼容签名（仅 help 展示）
    App* app_;
};

}  // namespace app
