// digital_human_repl.cc — 数字人 REPL 扩展（specs/digital-human REQ-5）：承载 `human` 命令。
//
// 文本由 REPL 循环经 board_qemu::MatchReplPrefix 整行提取（UTF-8 原样，绕过 esp_console 的
// isspace 中文分词），再经 app::App::HandleHumanCommand 转交 framework 的 EnterDigitalHuman /
// DigitalHuman::PlayByName（情绪/动作名映射到引擎命令字，on/off 透传由 App 接管/交还画面）。
//
// 输入支持：REPL 终端不便输中文，情绪名以英文为主（ASCII 大小写不敏感）；中文情绪名仍全量
// 保留（含 REQ-5 规范 11 情绪名），供 AI / 云端路径与可输中文的入口使用。

#include "digital_human_repl.h"

#include <cstring>
#include <string>

#include "application.h"          // app::App::HandleHumanCommand
#include "dh_expr_resolver.h"     // AC-111：表情名按当前主题动态解析（纯逻辑，host 可单测）
#include "human_command_map.h"    // kHumanMap / human_map_resolve（纯映射表，host 可单测 T-UT2）
#include "qemu_console_repl.h"    // board_qemu::ReplOutput / MatchReplPrefix
#include "theme_loader.h"         // theme_current()：当前主题容器（AC-111 解析集真源）

namespace app {

// 命令字面（on/off/speak*）→ 归一逻辑仍在纯模块 human_command_map.h（无 RTOS / 显示依赖，
// host 单元测试直接覆盖，见 test/digital_human/test_digital_human_map.cc / T-UT2）。
// AC-111（20261116_standard-emotion-set）：表情名解析改走 dh_expr_resolve——按当前主题
// （theme_current()）裁决，可解析集 = 当前主题形象名 ∪ 卡名别名 ∪ 既有别名映射；未命中
// 回执「当前主题无此表情」并保持当前表情（不再兜底 HAPPY）。本文件只保留 REPL 壳层：
// MatchReplPrefix 提取文本 → 命令字面归一 / 主题动态解析 → App 转发。

// usage 提示（REPL 不便输中文，示例以英文为主，中文情绪名仍支持）。
void PrintHumanUsage() {
    board_qemu::ReplOutput(
        "usage: human <emotion|on|off|clock|update <url>|reload>\n"
        "  clock: 进入钟表应用（开发期直入钟表态前台，如 'human clock'）\n"
        "  emotions (case-insensitive):\n"
        "    happy smile joy cheer confident | wink blink naughty\n"
        "    heart love hearteyes | star stareyes surprise | shy blush\n"
        "    wronged cry sad tearful | angry mad | daze blank doubt\n"
        "    sleepy drowsy tired | sleep sleeping | listen listening\n"
        "    lowbattery battery\n"
        "  expressions resolve against the CURRENT theme (its expression names, card\n"
        "    aliases and the synonyms above); unknown -> kept as-is, no fallback.\n"
        "  speak: 在当前表情上叠加说话口型（仅嘴部开合，非音量同步）；speak/talk 切换，\n"
        "         speakon/speakoff 显式开/关；中文「说话」等同 speak、「闭嘴/停说」等同 off。\n"
        "         例：'human happy' 设开心表情，再 'human speak' 即 开心表情 + 说话动作。\n"
        "  update <url>: 下载新主题包到备份槽，校验翻槽后热替换生效（REQ-15/V16）\n"
        "  reload: 从当前活动槽热替换主题（不下载，REQ-17）\n"
        "  Chinese emotion names are also supported if the terminal can input UTF-8.\n");
}

int DigitalHumanRepl::CmdHuman(int argc, char** argv) {
    (void)argc;
    (void)argv;
    PrintHumanUsage();
    return 0;
}

void DigitalHumanRepl::GetCommands(std::vector<board_qemu::ReplCommand>& out) const {
    out.push_back(board_qemu::ReplCommand{
        "human",
        "驱动数字人：human <emotion|on|off|clock|speak>，英文情绪名大小写不敏感，如 'human happy' / "
        "'human cry' / 'human on'；'human clock' 开发期直入钟表应用；'human speak' 在当前表情上叠加说话口型（可再敲一次关闭）"
        "（中文情绪名仍支持，如 'human 开心' / 'human 说话'）",
        &DigitalHumanRepl::CmdHuman,
    });
}

bool DigitalHumanRepl::HandleRawLine(const char* line) {
    const char* text = board_qemu::MatchReplPrefix(line, "human");
    if (text == nullptr) {
        return false;
    }
    if (text[0] == '\0') {
        PrintHumanUsage();
        return true;
    }

    // V15（REQ-15.5）：`human update <url>` 触发主题包动态更新（下载→校验→翻槽，
    // 成功后热替换生效，V16 REQ-15.3）。在情绪名解析之前拦截，避免 "update" 被当作
    // 未知名落到默认表情。
    if (strncmp(text, "update ", 7) == 0) {
        const char* url = text + 7;
        while (*url == ' ') ++url;  // 容忍多余空格
        if (app_ == nullptr || app_->digital_human() == nullptr) {
            board_qemu::ReplOutput(">> 主题更新：数字人未就绪\n");
            return true;
        }
        if (*url == '\0') {
            board_qemu::ReplOutput(">> 主题更新：用法 human update <url>\n");
            return true;
        }
        const bool accepted = app_->digital_human()->theme_updater().Update(url, /*reload=*/true);
        board_qemu::ReplOutput(accepted
                                   ? ">> 主题更新：已受理（下载→校验→翻槽→热替换；结果见 theme 日志）\n"
                                   : ">> 主题更新：受理失败（URL 为空或更新已在进行）\n");
        return true;
    }

    // V16（REQ-17.5）：`human reload` 对**当前活动槽**直接热替换（不下载）——
    // 用于无服务端环境验证热替换链路，及盘上换包后立即生效。
    if (human_map_ascii_iequal(text, "reload")) {
        if (app_ == nullptr || app_->digital_human() == nullptr) {
            board_qemu::ReplOutput(">> 主题热替换：数字人未就绪\n");
            return true;
        }
        app_->digital_human()->ReloadTheme();
        board_qemu::ReplOutput(">> 主题热替换：已执行（见 theme/dhuman 日志）\n");
        return true;
    }

    // `human clock`：开发期直入钟表应用（进入钟表态前台，与 wake 等路径一致）；
    // 在情绪名解析之前拦截，避免 "clock" 被当作未知名落到默认表情 HAPPY。
    if (human_map_ascii_iequal(text, "clock")) {
        if (app_ != nullptr) {
            app_->EnterClockApp();
        }
        board_qemu::ReplOutput(">> 进入钟表应用（kClock）\n");
        return true;
    }

    // on/off 透传（App 负责接管/交还画面）；中文「待机/关闭」归一为 on/off（大小写不敏感）。
    // 命令字面跨轮次稳定（AC-54），解析顺序不变：on/off → speak* → 表情名。
    const char* cmd = human_map_resolve(text);
    if (human_map_ascii_iequal(cmd, "on") || human_map_ascii_iequal(cmd, "off")) {
        if (app_ != nullptr) {
            app_->HandleHumanCommand(cmd);
        }
        board_qemu::ReplOutput(std::strcmp(cmd, "on") == 0
                                   ? ">> 数字人：开启（接管画面）\n"
                                   : ">> 数字人：关闭（交还画面）\n");
        return true;
    }

    // speak* 说话指令透传（design §12.11）：speak/talk/说话等归一为 speak/speakon/speakoff，
    // 交由 PlayByName 叠加/关闭说话口型（先于表情名解析，顺序不变）。
    if (human_map_ascii_iequal(cmd, "speak") || human_map_ascii_iequal(cmd, "speakon") ||
        human_map_ascii_iequal(cmd, "speakoff")) {
        if (app_ != nullptr) {
            app_->HandleHumanCommand(cmd);
        }
        std::string echo = ">> 数字人命令: ";
        echo += text;
        echo += " -> ";
        echo += cmd;
        echo += "\n";
        board_qemu::ReplOutput(echo.c_str());
        return true;
    }

    // AC-111（20261116_standard-emotion-set）：表情名按当前主题动态解析——可解析集 =
    // 当前主题形象名 ∪ 卡名别名 ∪ 既有别名映射（human_map_resolve 的别名→规范名结果
    // 不在此直接下发，是否可播由 resolver 按当前主题裁决；主题未装载 theme_current()==
    // nullptr 时一律 MISS）。命中 → 既有 PlayByName 路径与回执格式（实际命中的形象名）；
    // 未命中 → 回执「当前主题无此表情」且不触发任何表情切换（保持当前表情，不兜底 HAPPY）。
    char expr[DH_EXPR_NAME_MAX] = {0};
    if (dh_expr_resolve(theme_current(), text, expr, sizeof(expr)) == DH_EXPR_HIT) {
        if (app_ != nullptr) {
            app_->HandleHumanCommand(expr);
        }
        std::string echo = ">> 数字人命令: ";
        echo += text;
        echo += " -> ";
        echo += expr;
        echo += "\n";
        board_qemu::ReplOutput(echo.c_str());
    } else {
        board_qemu::ReplOutput(DH_EXPR_MISS_REPLY);
    }
    return true;
}

}  // namespace app
