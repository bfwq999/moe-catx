# 板级组件：Waveshare ESP32-S3-Touch-AMOLED-1.75C（REQ-12 / REQ-19）。
#
# 与 components/board_qemu/ 同构：是否参与构建由工程根 CMakeLists.txt 的选板变量决定
# （COMPONENTS 过滤），进入构建即表示已选中，故这里**无条件**注册板级源、不做 CONFIG_* 判断。
# 具体理由（进构建即选中 / 避免 IDF 两趟执行 / 板特有参数随组件走 / WHOLE_ARCHIVE 覆盖弱兜底）
# 见 components/board_qemu/CMakeLists.txt。
idf_component_register(
    # 板级聚合 + 逻辑键码 keymap + FRAMEWORK_DECLARE_BOARD
    # + 每个设备适配器各一个 .cc（REQ-23：不把所有设备实现堆在同一个 .cc）
    SRCS
        "waveshare_amoled_175c_board.cc"
        "waveshare_display.cc"
        "waveshare_codec.cc"
        "waveshare_pmu.cc"
        "waveshare_touch.cc"
        "waveshare_network.cc"
        "waveshare_wake.cc"     # D11 唤醒检测适配器（接本地语音唤醒，REQ-3 / REQ-6）
    # 声明头与实现分离：本组件全部 .h 位于 include/（config.h / waveshare_devices.h），
    # .cc 留在组件根，引用一律**裸名**（如 #include "waveshare_devices.h"）。
    INCLUDE_DIRS "include"
    # esp_lcd        ：面板操作（esp_lcd_panel_ops：reset / init / draw_bitmap）+ panel_io SPI
    # esp_lcd_co5300 ：CO5300 QSPI AMOLED 面板驱动（见同目录 idf_component.yml 的依赖声明）
    # esp_mm         ：cache 同步（esp_cache.h，把 PSRAM 帧缓冲从 D-cache 写回物理内存）
    # esp_wifi       ：D6 网络的无线栈（esp_netif 已由框架 REQUIRES 传递给依赖方）；
    #                  配网入口（配置热点 AP）由WiFi设备在此依赖下实现（wifi-provisioning REQ-2）
    # esp_codec_dev ：ES8311 / ES7210 的 codec 控制面（真实音频驱动，REQ-6）
    # esp_driver_i2s / esp_driver_gpio：音频 I2S 与功放控制线（IDF 内置驱动）
    # wake_word    ：共享唤醒词检测器（esp-sr WakeNet，REQ-6）；esp-sr 依赖由该组件承载
    REQUIRES
        framework
        esp_lcd
        esp_lcd_co5300
        esp_lcd_touch           # CST9217 触摸驱动基座（esp_lcd_touch API，20261025_touch-wake）
        esp_lcd_touch_cst9217   # CST9217 电容触摸驱动（0x5A，与参考工程同源，20261025_touch-wake）
        esp_mm
        esp_wifi
        esp-ml307   # 78/esp-ml307：WebSocket/TCP 传输栈（EspNetwork），REQ-18 websocket2
        esp_codec_dev
        esp_driver_i2s
        esp_driver_gpio
        wake_word
    WHOLE_ARCHIVE
)
