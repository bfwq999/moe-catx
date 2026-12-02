// QEMU 虚拟板 D3 PMU 适配器实现（REQ-23：每个设备一个 .cc）。
//
// moecat-home · 20261102 T24：QEMU 无真实 AXP2101，SOC / 充电态由 REPL 命令注入，
// 经与真机板同构的变化判定投递框架 PMU 事件（首个有效样本必投、SOC ≥1% 或充电翻转才投），
// 供 AC-29 / AC-30 的 QEMU 端到端抓帧验证。注入命令：`pmu soc <n>` / `pmu charging <0|1>`。

#include "qemu_devices.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <esp_log.h>

#include "qemu_console_repl.h"  // board_qemu::ReplWrite（回显直写 REPL 会话 UART1）

namespace board_qemu {

namespace {

constexpr const char* kTag = "qemu.pmu";

}  // namespace

void QemuPmuDevice::SetSoc(uint8_t soc) {
    // SOC 越界钳制 [0,100]（AC-29：与真机板同口径）。
    int value = soc;
    if (value > 100) value = 100;

    const bool first_sample = !has_sample_;
    has_sample_ = true;

    // 变化判定（与真机板同构）：与上次已投递值差 ≥1% 才 EmitBatt；首个有效样本必投。
    const int delta = value - static_cast<int>(soc_);
    if (first_sample || delta >= 1 || delta <= -1) {
        soc_ = static_cast<uint8_t>(value);
        BatteryInfo info{};
        info.soc = soc_;
        info.mv = 0;  // 虚拟设备无电压采集，0 = 本次未采集
        info.charging = charging_;
        EmitBatt(info);
        ESP_LOGI(kTag, "注入 SOC=%u%%（charging=%d）→ EmitBatt",
                 static_cast<unsigned>(soc_), charging_ ? 1 : 0);
    } else {
        soc_ = static_cast<uint8_t>(value);  // 未达阈值：只更新取值，不投递
    }
}

void QemuPmuDevice::SetCharging(bool charging) {
    // 充电翻转判定（与真机板同构）：翻转才 EmitChargerIn / EmitChargerOut。
    if (charging == charging_) {
        ESP_LOGI(kTag, "注入 charging=%d 无翻转，不投递", charging ? 1 : 0);
        return;
    }
    charging_ = charging;
    if (charging) {
        EmitChargerIn();
    } else {
        EmitChargerOut();
    }
    ESP_LOGI(kTag, "注入 charging=%d → EmitCharger%s", charging ? 1 : 0,
             charging ? "In" : "Out");
}

int QemuPmuDevice::CmdPmu(int argc, char** argv) {
    if (argc < 2) {
        ReplWrite("usage: pmu soc <0-100> | pmu charging <0|1> | pmu show\n");
        return 1;
    }
    if (std::strcmp(argv[1], "soc") == 0) {
        if (argc < 3) {
            ReplWrite("usage: pmu soc <0-100>\n");
            return 1;
        }
        const int value = std::atoi(argv[2]);
        if (value < 0 || value > 100) {
            ReplWrite("pmu: soc 取值须在 0-100\n");
            return 1;
        }
        SetSoc(static_cast<uint8_t>(value));
        ReplWrite("pmu: SOC 已注入（变化判定后经 kBatt 事件投递）\n");
        return 0;
    }
    if (std::strcmp(argv[1], "charging") == 0) {
        if (argc < 3) {
            ReplWrite("usage: pmu charging <0|1>\n");
            return 1;
        }
        const int value = std::atoi(argv[2]);
        if (value != 0 && value != 1) {
            ReplWrite("pmu: charging 取值须为 0 或 1\n");
            return 1;
        }
        SetCharging(value == 1);
        ReplWrite("pmu: 充电态已注入（翻转时经 kChargerIn/Out 投递）\n");
        return 0;
    }
    if (std::strcmp(argv[1], "show") == 0) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "pmu: soc=%u%% charging=%d\n",
                      static_cast<unsigned>(GetSoc()), IsCharging() ? 1 : 0);
        ReplWrite(buf);
        return 0;
    }
    ReplWrite("usage: pmu soc <0-100> | pmu charging <0|1> | pmu show\n");
    return 1;
}

}  // namespace board_qemu
