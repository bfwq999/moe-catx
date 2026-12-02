# 板级组件：MOE-CAT XD（DESKBOT V1.1 主板）（REQ-12 / REQ-19）。
#
# 与 components/board_qemu/ 同构：是否参与构建由工程根 CMakeLists.txt 的选板变量决定
# （COMPONENTS 过滤），进入构建即表示已选中，故这里**无条件**注册板级源、不做 CONFIG_* 判断。
idf_component_register(
    # 板级聚合 + FRAMEWORK_DECLARE_BOARD + 每个设备适配器各一个 .cc（REQ-23）
    SRCS
        "moe_board.cc"
        "moe_touch.cc"        # D1 触摸适配器（原生电容 TC1~TC3，点击屏幕归一广播，20261025_touch-wake）
        "moe_display.cc"
        "moe_codec.cc"
        "moe_network.cc"      # D6 网络适配器（Wi-Fi STA + 配网热点 + 扫描，REQ-12 / F-7）
        "moe_bluetooth.cc"    # D7 蓝牙配网（BluFi BLE，与 SoftAP 并列，20261103_moe-bluetooth / REQ-BT-3）
        "moe_wake.cc"         # D11 唤醒检测适配器（接本地语音唤醒，REQ-3 / REQ-6）
        "moe_rgb.cc"          # D10 灯具适配器（WS2812 led_strip RMT，20261106_split-device-settings 批 B3）
    # 声明头与实现分离：本组件全部 .h 位于 include/（config.h / moe_devices.h），
    # .cc 留在组件根，引用一律**裸名**（如 #include "moe_devices.h"）。
    INCLUDE_DIRS "include"
    # esp_lcd                ：面板 IO（esp_lcd_panel_io_spi：命令 / 参数 / 像素传输）
    # esp_mm                 ：cache 同步（esp_cache.h，把 PSRAM 帧缓冲从 D-cache 写回物理内存）
    # esp_driver_i2s / gpio  ：音频 I2S 与功放 / 路由控制线（IDF 内置驱动）
    # esp_codec_dev          ：ES8311 / ES7210 的 codec 控制面（真实音频驱动，REQ-6）
    # wake_word              ：共享唤醒词检测器（esp-sr WakeNet，REQ-6）；esp-sr 依赖由该组件承载
    # led_strip              ：WS2812 RMT 驱动（espressif/led_strip，D10 灯具颜色下发，批 B3）
    REQUIRES
        framework
        esp_lcd
        esp_mm
        esp_driver_i2s
        esp_driver_gpio
        esp_driver_ledc  # 20261108 屏幕亮度：LEDC PWM 驱动背光 GPIO（GC9B72 百分比背光，AC-5b）
        esp_driver_touch_sens  # D1 原生电容触摸传感器驱动（TC1~TC3，20261025_touch-wake）
        esp_wifi       # D6 网络的无线栈（配网热点 / STA / 扫描，REQ-12）
        esp-ml307      # 78/esp-ml307：WebSocket/TCP 传输栈（EspNetwork），websocket2
        esp_codec_dev
        wake_word
        led_strip      # D10 WS2812 RMT 驱动（espressif/led_strip，批 B3）
        bt              # 蓝牙控制器 + NimBLE host（BluFi 走 NimBLE 路径）+ esp_blufi（20261103_moe-bluetooth / REQ-BT-5）
        esp_timer       # 蓝牙配网连接/超时定时器
        mbedtls         # PSA Crypto（BluFi 安全握手 ffdhe3072 + AES-CTR，REQ-BT-3）
    WHOLE_ARCHIVE
)
