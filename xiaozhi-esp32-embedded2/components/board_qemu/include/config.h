#ifndef BOARD_QEMU_CONFIG_H_
#define BOARD_QEMU_CONFIG_H_

// QEMU 虚拟板板级参数（REQ-19：单一固定硬件板型的不可变常量直接写死，不经 Kconfig 参数化）。
//
// 这些常量对 QEMU 虚拟板固定不变（虚拟面板 / 虚拟音频 / 虚拟 NIC 的约定），参数化无收益且
// 可被 menuconfig 改出非法值；参考实现 xiaozhi-esp32-embedded 同样直接写死。
// 板级构建必需的 IDF 内置选项开关（ETH_USE_OPENETH / FLASHSIZE）仍在该板 sdkconfig.defaults 中。

#include "sdkconfig.h"

// 板级身份串（非可配置参数）
#define BOARD_TYPE_NAME "qemu"

// ── 显示：QEMU 虚拟 RGB 面板（esp_lcd_qemu_rgb） ──────────────────────────────
// 面板尺寸回归设计口径 466×466（还原 2026-10-28)：此前为「AI 排查花屏」临时改成 moe 同款
// 360×360 验证 EAF 466×466 的小屏裁剪路径，注释写明"验证后还原"但未还原 —— 长期跑在小屏会让
// EAF 资源始终走裁剪路径（非设计口径），也让 UT 的面板尺寸断言失真。
#define BOARD_DISPLAY_WIDTH      466
#define BOARD_DISPLAY_HEIGHT     466
#define BOARD_DISPLAY_BPP        16
#define BOARD_DISPLAY_SWAP_BYTES 0

// ── 音频：QEMU 虚拟音频设备（MMIO 0x6000F000） ───────────────────────────────
#define BOARD_AUDIO_INPUT_SAMPLE_RATE  16000
#define BOARD_AUDIO_OUTPUT_SAMPLE_RATE 16000

// ── 网络：QEMU OpenEth 虚拟 NIC（无真实 PHY） ────────────────────────────────
#define BOARD_NETWORK_OPENETH 1

// ── 控制台 REPL（UART1，QEMU 第 2 个 -serial：chardev 直连寄存器，不经 GPIO） ──
#define BOARD_CONSOLE_UART_NUM  1
#define BOARD_CONSOLE_UART_BAUD 115200
#define BOARD_CONSOLE_UART_TX   5
#define BOARD_CONSOLE_UART_RX   4

// ── 配网模式开关（REQ-10）────────────────────────────────────────────────────
// 由 Kconfig 配置项 CONFIG_BOARD_QEMU_PROVISIONING 控制（默认开启）。开启时 QEMU 板按
// 真实口径进配网态（无 WiFi 凭据即进、保留以太网供配置页、不主动连云端）；关闭时以太网直连、
// 永不进配网态。config.h 已 #include "sdkconfig.h"，故可直接读 CONFIG_* 映射为 BOARD_* 宏。
#ifdef CONFIG_BOARD_QEMU_PROVISIONING
#define BOARD_QEMU_PROVISIONING
#endif

#endif  // BOARD_QEMU_CONFIG_H_
