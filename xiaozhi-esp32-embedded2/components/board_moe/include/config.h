#ifndef BOARD_MOE_CONFIG_H_
#define BOARD_MOE_CONFIG_H_

// MOE-CAT XD（主板 PCB = DESKBOT V1.1）板级参数（REQ-19 / REQ-3：单一固定硬件板型的不可变
// 常量直接写死，不经 Kconfig 参数化 —— 参数化无收益且可被 menuconfig 改出非法值）。
//
// 来源（硬件事实，非推测）：
//   1) MOE_CAT_XD_HARDWARE_TEST_V1/board_pins.json —— DeskBot V1.1 原理图 U3 网表核对结果，
//      已实机跑通（source_sha256 = a512bb5ee6b476d85a351ba46c09ba40b4c95d0fcc7834cb2f0c751c6b7addb0）；
//      其中 GPIO 号为 **U3 IO 标签**，不是模组 pad 号。
//   2) MOE-CAT XD 产品规格书 V1.3（器件选型 / 屏幕规格 / 电源与接口）。
//
// 任何取值变更须回 specs/board-moe/design.md 第 1 节同步，不得凭原理图缩略图臆测。

#include "sdkconfig.h"

// 板级身份串（非可配置参数）
#define BOARD_TYPE_NAME "moe-cat-xd"

// ── 显示：2.1 英寸圆形 TFT，GC9B72，360×360，4-Wire SPI，RGB565 ──────────────
#define BOARD_DISPLAY_WIDTH      360
#define BOARD_DISPLAY_HEIGHT     360
#define BOARD_DISPLAY_BPP        16
// 圆形屏的可见区即全幅 360×360，无 XY 偏移；方向由 MADCTL(0x36)=0x00 决定
#define BOARD_DISPLAY_MIRROR_X   0
#define BOARD_DISPLAY_MIRROR_Y   0
#define BOARD_DISPLAY_SWAP_XY    0
#define BOARD_DISPLAY_OFFSET_X   0
#define BOARD_DISPLAY_OFFSET_Y   0

#define BOARD_PIN_LCD_SCLK      16
#define BOARD_PIN_LCD_MOSI      15  // 屏端 FPC 命名 SDA（SPI 数据）
#define BOARD_PIN_LCD_MISO      3   // 屏端 FPC 命名 SDO
#define BOARD_PIN_LCD_CS        17
#define BOARD_PIN_LCD_DC        18
#define BOARD_PIN_LCD_RST       7
#define BOARD_PIN_LCD_TE        8   // 撕裂同步：GC9B72 TE 输出，整帧送显前等帧起始（20261025 起启用，缺失自适应降级）
#define BOARD_PIN_LCD_BL        2   // 背光，经 AO3400A MOSFET，高电平点亮
#define BOARD_DISPLAY_SPI_HZ    40000000  // 20261108 由 20MHz 提速：整帧送显 104ms→52ms 提数字人 fps
                                          // （撕裂不敏感于速率见 specs/board-moe AC-24，提速治流畅非治撕裂）；
                                          // 本 PCB 信号完整性待真机确认，异常回退改回 20000000

// ── I2C 总线（ES8311 / ES7210 / QMI8658A 共用，板载 2.2k 上拉）─────────────
#define BOARD_PIN_I2C_SDA       40
#define BOARD_PIN_I2C_SCL       39
#define BOARD_I2C_FREQ_HZ       400000

// ── 音频：ES8311（DAC/扬声器）+ ES7210（ADC/麦克风）+ I2S + NS4150B 功放 ────
#define BOARD_AUDIO_INPUT_SAMPLE_RATE  16000
#define BOARD_AUDIO_OUTPUT_SAMPLE_RATE 16000
#define BOARD_AUDIO_BITS_PER_SAMPLE    16

#define BOARD_PIN_I2S_MCLK      38
#define BOARD_PIN_I2S_BCLK      47
#define BOARD_PIN_I2S_WS        21  // 原理图网标 I2S_WS / LRCK
#define BOARD_PIN_I2S_DOUT      42
#define BOARD_PIN_I2S_DIN       14
#define BOARD_PIN_AUDIO_PA      1   // AMP_ENABLE / PA_CTRL：高电平开功放
#define BOARD_PIN_AUDIO_SEL     44  // AUDIO_SELECT：**低电平** = 选通 ESP 音频路由
#define BOARD_AUDIO_SEL_ESP_LEVEL 0

#define BOARD_I2C_ADDR_ES8311   0x18
#define BOARD_I2C_ADDR_ES7210   0x40

// ── 六轴 IMU：QMI8658A（后续批次接入，常量先固化）──────────────────────────
// 原理图曾标 0x6A；实机 bring-up 实测为 0x6B 且 WHO_AM_I 须为 0x05（见设计 §1）。
#define BOARD_I2C_ADDR_QMI8658  0x6B
#define BOARD_IMU_WHO_AM_I      0x05

// ── 触摸：TC1 / TC2 / TC3（ESP32-S3 原生电容通道，后续批次接入）────────────
#define BOARD_PIN_TC1           9
#define BOARD_PIN_TC2           10
#define BOARD_PIN_TC3           11

// ── RGB：WS2812（RMT；20261106_split-device-settings 批 B3 接入，氛围灯硬件生效）──
// DIN=43（U3 IO 标签）；颜色顺序 GRB（规格书 V1.3 + 原工程 led_strip 范式取证）。
// 灯数（CHK-4 定稿）：本期默认 1 颗（与原工程 SingleLed 同款），整机 LED 实装数量待 BOM，
// 确认后只改本常量不改契约（驱动按 max_leds 可配）。
#define BOARD_PIN_RGB_DIN       43
#define BOARD_RGB_LED_COUNT     9

// ── 电源采样（后续批次接入）────────────────────────────────────────────────
#define BOARD_PIN_BAT_ADC       4   // BAT_ADC：电池电压采样
#define BOARD_PIN_VOL_ADC       5   // VOL_ADC
#define BOARD_PIN_USB_DM        19  // 原生 USB Serial/JTAG（不用 UART0：43/44 被 RGB/AUDIO_SEL 占用）
#define BOARD_PIN_USB_DP        20

// ── 按键（后续批次接入输入归一）────────────────────────────────────────────
#define BOARD_PIN_BOOT_BUTTON   0

#endif  // BOARD_MOE_CONFIG_H_
