// QEMU 虚拟板（esp32-s3-qemu）板级聚合（REQ-9 / REQ-12 / REQ-15 / REQ-23）。
//
// 本文件属**板级组件** components/board_qemu/（REQ-12：每板一独立组件）。
// 只落「板级聚合 + 逻辑键码 keymap」：**设备适配器的实现按设备拆分**到
// qemu_display.cc / qemu_codec.cc / qemu_network.cc（REQ-23：每个设备一个 .cc），
// 本文件不承载任何设备实现；各适配器 Init()/Poll() 内的 ESP-IDF 驱动调用为后续增量。
//
// 输入职责（REQ-31）：板级自持输入源（QEMU 为控制台 REPL），在**板级实现内部**完成
// 「控制台命令 → **语义事件**」的归一后直接广播（`framework::Board::EventId`），
// 不再有「逻辑键被按下」这一硬件事实中间层；板级**不感知设备状态** ——
// 「同一语义在不同状态下的方向」（如熄屏态唤起应亮屏）由主工程状态机判定。
//
// 对应 embedded：main/boards/qemu/esp32-s3-qemu/esp32-s3-qemu.cc（EthernetBoard 子类）。

#include <cstring>
#include <string>

#include <esp_log.h>

#include "device/board.h"
#include "device/device_manager.h"

#include "device/board_declare.h"
#include "config.h"
#include "qemu_console_repl.h"
#include "qemu_devices.h"

namespace {

constexpr char TAG_QEMU_BOARD[] = "QemuBoard";

// ── 板级 keymap（REQ-31②③）──────────────────────────────────────────────────
// QEMU 无物理键：控制台 REPL（UART1）的 wake / screen / power 三条命令
// 归一为**语义事件**。板级只回答「这条输入意味着什么」，不回答「此刻该切到哪个状态」
// （状态相关方向判定在主工程状态机，板级不依赖状态类型）。
int32_t ConsoleCommandToEvent(const char* cmd) {
    if (cmd == nullptr) return -1;
    if (std::strcmp(cmd, "wake") == 0) return framework::Board::kVoiceListening;
    if (std::strcmp(cmd, "screen") == 0) return framework::Board::kScreenToggle;
    if (std::strcmp(cmd, "power") == 0) return framework::Board::kPowerOff;
    // 配网 / 绑定界面的两个键（REQ-41③）：skip = 跳过（离线降级退出停留态）、ok = 确认。
    if (std::strcmp(cmd, "skip") == 0) return framework::Board::kSkip;
    if (std::strcmp(cmd, "ok") == 0) return framework::Board::kConfirm;
    // 手动重配网（REQ-45②）：控制台 prov 命令 → 板级归一为语义事件（真机板为双击电源键）。
    if (std::strcmp(cmd, "prov") == 0) return framework::Board::kEnterProvision;
    // 主动退出会话（REQ-22 修复）：abort → 归一为 kUserAbort，状态机据其从运行态回退钟表。
    if (std::strcmp(cmd, "abort") == 0) return framework::Board::kUserAbort;
    return -1;
}

// ── moecat-home 互动语义命令归一（T24，board-dev.md §3 板内归一纪律）────────────
// `home touch|picked|shaken` → 互动语义事件 id（kBoardEventBase 板级扩展位，数值契约见
// qemu_devices.h 的 kQemuInteract*，与 main/xiaozhi/device_report_policy.h 对齐）。
int32_t HomeCommandToEvent(const char* action) {
    if (action == nullptr) return -1;
    if (std::strcmp(action, "touch") == 0) return board_qemu::kQemuInteractTouch;
    if (std::strcmp(action, "picked") == 0) return board_qemu::kQemuInteractPicked;
    if (std::strcmp(action, "shaken") == 0) return board_qemu::kQemuInteractShaken;
    return -1;
}

}  // namespace

namespace framework {

// QEMU 虚拟板（D0 根设备）：聚合 D3 虚拟 PMU / D4 显示 / D5 音频 / D6 网络 适配器。
class QemuBoard : public Board {
public:
    const char* GetBoardType() const override { return BOARD_TYPE_NAME; }

    esp_err_t Init() override {
        display_.Init();
        codec_.Init();
        network_.Init();
        // D11 唤醒检测（F-10 真检测）：注入采集来源后 Init 加载统一模型根默认词模型
        //（缺资产独立降级 warn 不崩；就绪锚点随串口留证）。
        wake_.SetCodec(&codec_);
        wake_.Init();
        // 板级自持输入源：控制台 REPL（UART1，QEMU 第 2 个 -serial）。命令到达后经
        // DispatchConsoleCommand → OnConsoleCommand 归一为语义事件并广播（REQ-3 / REQ-5）。
        // 未启用 CONFIG_BOARD_QEMU_CONSOLE_REPL 时为空实现，返回值仅作日志留痕。
        const esp_err_t repl_err = board_qemu::StartConsoleRepl(this, &QemuBoard::DispatchConsoleCommand);
        if (repl_err != ESP_OK) {
            ESP_LOGW(TAG_QEMU_BOARD, "控制台 REPL 未启动 (err=0x%x)，忽略", repl_err);
        } else {
            // moecat-home T24（等价输入注入）：REPL 启动后追加 `pmu` / `home` 两条命令——
            // pmu soc/charging → 虚拟 PMU 设值（经真机同构变化判定投递 PMU 事件）；
            // home touch/picked/shaken → 互动语义事件（板内归一，main 上报 device_event）。
            RegisterMoecatCommands();
        }
        // 注：say / human 等「应用相关」REPL 命令不再在板级实现，由各应用经
        // board_qemu::ReplExtension 注册，StartConsoleRepl 统一挂载（应用命令归位）。
        // 板级仅保留诊断/语义命令（version / heap / tasks / restart / wake / screen / power / skip / ok / prov）。
        return ESP_OK;
        }

    void Poll() override {
        pmu_.Poll();      // 虚拟 PMU：注入式，Poll 为空实现（保聚合结构一致）
        display_.Poll();
        codec_.Poll();
        network_.Poll();
        wake_.Poll();
    }

    DisplayDevice* GetDisplay() override { return &display_; }
    CodecDevice* GetCodec() override { return &codec_; }
    PmuDevice* GetPmu() override { return &pmu_; }
    NetworkDevice* GetNetwork() override { return &network_; }
    WakeDevice* GetWake() override { return &wake_; }

    // 板级输入入口（REQ-31②③）：控制台命令 → 语义事件 → 板级内部直接投递。
    // 真实实现在板级自持的 REPL 任务（UART1，esp_console）中调用；
    // 状态相关的方向判定不在板级（见 main.cc 的 AppStateMachine::NextState）。
    esp_err_t OnConsoleCommand(const char* cmd) {
        const int32_t ev = ConsoleCommandToEvent(cmd);
        if (ev < 0) return ESP_FAIL;
        return EmitInput(static_cast<Board::EventId>(ev));
    }

    // REPL 分发 trampoline：以「void* + 函数指针」注入 REPL，避免 REPL 反向依赖具体板型
    // （specs/qemu 偏差 D-2，框架 Board 接口零改动）。
    static esp_err_t DispatchConsoleCommand(void* ctx, const char* cmd) {
        if (ctx == nullptr) return ESP_ERR_INVALID_ARG;
        return static_cast<QemuBoard*>(ctx)->OnConsoleCommand(cmd);
    }

    // 注：say / human 等「应用相关」REPL 命令已不在此板级实现，改由各应用在自身目录实现
    // board_qemu::ReplExtension 并经 RegisterReplExtension 注册，board 用 qemu 时由
    // StartConsoleRepl 统一挂载（应用命令归位，REQ：应用命令归位）。板级仅保留诊断/语义命令。

    // moecat-home T24：`home <touch|picked|shaken>` 命令体（esp_console func_w_context 注入）。
    int CmdHome(int argc, char** argv) {
        if (argc < 2) {
            board_qemu::ReplWrite("usage: home touch|picked|shaken\n");
            return 1;
        }
        const int32_t ev = HomeCommandToEvent(argv[1]);
        if (ev < 0) {
            board_qemu::ReplWrite("usage: home touch|picked|shaken\n");
            return 1;
        }
        const esp_err_t err = EmitInput(static_cast<Board::EventId>(ev));
        if (err != ESP_OK) {
            board_qemu::ReplWrite("home: 语义事件投递失败\n");
            return 1;
        }
        board_qemu::ReplWrite("home: 互动语义事件已投递\n");
        return 0;
    }

private:
    // 注册 moecat-home 注入命令（须在 StartConsoleRepl 之后；esp_console func_w_context
    // 以设备 / 板指针为 context，命令体归属各自对象，REPL 不反向依赖具体板型）。
    void RegisterMoecatCommands() {
        esp_console_cmd_t pmu_cmd{};
        pmu_cmd.command = "pmu";
        pmu_cmd.help = "虚拟 PMU 注入：pmu soc <0-100> | pmu charging <0|1> | pmu show";
        pmu_cmd.func_w_context = [](void* ctx, int argc, char** argv) -> int {
            return (ctx != nullptr) ? static_cast<board_qemu::QemuPmuDevice*>(ctx)->CmdPmu(argc, argv) : 1;
        };
        pmu_cmd.context = &pmu_;
        const esp_err_t pmu_err = board_qemu::RegisterConsoleCommand(&pmu_cmd);
        if (pmu_err != ESP_OK) {
            ESP_LOGW(TAG_QEMU_BOARD, "注册 pmu 命令失败 (err=0x%x)", pmu_err);
        }

        esp_console_cmd_t home_cmd{};
        home_cmd.command = "home";
        home_cmd.help = "互动注入：home touch|picked|shaken（归一为互动语义事件）";
        home_cmd.func_w_context = [](void* ctx, int argc, char** argv) -> int {
            return (ctx != nullptr) ? static_cast<QemuBoard*>(ctx)->CmdHome(argc, argv) : 1;
        };
        home_cmd.context = this;
        const esp_err_t home_err = board_qemu::RegisterConsoleCommand(&home_cmd);
        if (home_err != ESP_OK) {
            ESP_LOGW(TAG_QEMU_BOARD, "注册 home 命令失败 (err=0x%x)", home_err);
        }
    }

    board_qemu::QemuPmuDevice pmu_;
    board_qemu::QemuDisplayDevice display_;
    board_qemu::QemuCodecDevice codec_;
    board_qemu::QemuNetworkDevice network_;
    board_qemu::QemuWakeDevice wake_;
};

}  // namespace framework

// 导出唯一的 framework::CreateBoard() 强定义（链接期单例，REQ-9 / REQ-12）。
FRAMEWORK_DECLARE_BOARD(framework::QemuBoard);
