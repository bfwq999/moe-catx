#ifndef BOARD_WAVESHARE_AMOLED_175C_CONFIG_H_
#define BOARD_WAVESHARE_AMOLED_175C_CONFIG_H_

// Waveshare ESP32-S3-Touch-AMOLED-1.75C 板级参数（REQ-19：单一固定硬件板型的不可变
// 常量直接写死，不经 Kconfig 参数化）。参数化无收益且可被 menuconfig 改出非法值；
// 参考实现 xiaozhi-esp32-embedded 的 config.h 即直接写死硬件数值。
//
// 来源：xiaozhi-esp32-embedded/main/boards/waveshare/esp32-s3-touch-amoled-1.75/config.h

#include "sdkconfig.h"

// 板级身份串（非可配置参数）
#define BOARD_TYPE_NAME "waveshare-esp32-s3-touch-amoled-1.75c"

// ── 显示：CO5300 QSPI AMOLED 466x466 ────────────────────────────────────────
#define BOARD_DISPLAY_WIDTH      466
#define BOARD_DISPLAY_HEIGHT     466
#define BOARD_DISPLAY_BPP        16
#define BOARD_DISPLAY_MIRROR_X   0
#define BOARD_DISPLAY_MIRROR_Y   0
#define BOARD_DISPLAY_SWAP_XY    0
#define BOARD_DISPLAY_OFFSET_X   0
#define BOARD_DISPLAY_OFFSET_Y   0

#define BOARD_PIN_LCD_CS    12
#define BOARD_PIN_LCD_PCLK  38
#define BOARD_PIN_LCD_DATA0 4
#define BOARD_PIN_LCD_DATA1 5
#define BOARD_PIN_LCD_DATA2 6
#define BOARD_PIN_LCD_DATA3 7
#define BOARD_PIN_LCD_RST   1

#define BOARD_BACKLIGHT_VIA_PANEL 1  // 背光经 CO5300 的 0x51 命令下发，无独立背光 GPIO

// ── 触摸：CST9217（I2C） ────────────────────────────────────────────────────
#define BOARD_PIN_TOUCH_RST  2
#define BOARD_PIN_TOUCH_INT  11
#define BOARD_TOUCH_SWAP_XY  0
#define BOARD_TOUCH_MIRROR_X 1
#define BOARD_TOUCH_MIRROR_Y 1

// ── 音频：ES8311（DAC/扬声器）+ ES7210（ADC/麦克风）+ I2S ────────────────────
#define BOARD_AUDIO_INPUT_SAMPLE_RATE  16000
#define BOARD_AUDIO_OUTPUT_SAMPLE_RATE 16000
#define BOARD_AUDIO_BITS_PER_SAMPLE    16

#define BOARD_AUDIO_INPUT_REFERENCE 1  // ES7210 采集参考通道（回声消除用）

#define BOARD_PIN_I2S_MCLK 16
#define BOARD_PIN_I2S_WS   45
#define BOARD_PIN_I2S_BCLK 9
#define BOARD_PIN_I2S_DIN  10
#define BOARD_PIN_I2S_DOUT 8
#define BOARD_PIN_AUDIO_PA 46
#define BOARD_I2C_ADDR_ES8311 0x18
#define BOARD_I2C_ADDR_ES7210 0x40

// ── I2C 总线 / PMIC / IO 扩展 ───────────────────────────────────────────────
#define BOARD_PIN_I2C_SDA       15
#define BOARD_PIN_I2C_SCL       14
#define BOARD_I2C_ADDR_AXP2101  0x34
#define BOARD_I2C_ADDR_TCA9554  0x20

// ── PMU 采集节拍（moecat-home · embedded2-api §1.1/§1.5：节流阈值不散落魔数）──
// SOC / 充电态为慢变量：10s 采样足够（事件投递另有 ≥1% / 翻转变化判定，见 waveshare_pmu.cc）。
#define BOARD_PMU_POLL_PERIOD_MS          10000
// SOC 变化上报阈值（%）：整数百分比寄存器下 ≥1 等价于「有变化」，与 main 侧
// device_report_policy.h 的 kSocReportThresholdPercent 契约同值。
#define BOARD_PMU_SOC_REPORT_THRESHOLD    1

// ── 按键 ────────────────────────────────────────────────────────────────────
#define BOARD_PIN_BOOT_BUTTON  0
#define BOARD_PIN_POWER_BUTTON 3

#endif  // BOARD_WAVESHARE_AMOLED_175C_CONFIG_H_
