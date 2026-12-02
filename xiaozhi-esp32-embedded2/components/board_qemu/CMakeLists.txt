# 板级组件：QEMU 虚拟板（REQ-12 / REQ-19）。
#
# 本组件是否参与构建由**工程根 CMakeLists.txt 的选板变量**决定（COMPONENTS 过滤）：
# 进入构建即表示本板已被选中，故这里**无条件**注册板级源，不做任何 CONFIG_* 判断。
# 好处：① 未选中板组件根本不进构建（不编译、Kconfig 也不加载）；
#       ② 规避 IDF 两趟执行组件 CMakeLists 时「早期展开趟无 CONFIG_*」导致的依赖声明不一致。
#
# 板特有参数（CONFIG_BOARD_QEMU_*）的定义在本目录 Kconfig、取值在本目录 sdkconfig.defaults，
# 由工程根 CMakeLists.txt 合并进主 sdkconfig（REQ-19）。
#
# WHOLE_ARCHIVE：板级工厂目标文件无条件进入链接，确定性覆盖 framework/src/board.cc 的弱兜底
# （避免静态库先命中弱定义而把 CreateBoard() 静默变成 nullptr）。
idf_component_register(
    # 板级聚合 + 逻辑键码 keymap + FRAMEWORK_DECLARE_BOARD
    # + 每个设备适配器各一个 .cc（REQ-23：不把所有设备实现堆在同一个 .cc）
    SRCS
        "qemu_board.cc"
        "qemu_display.cc"
        "qemu_codec.cc"
        "qemu_network.cc"
        "qemu_wake.cc"      # D11 唤醒检测适配器（一期降级，REQ-3）
        "qemu_pmu.cc"       # D3 虚拟 PMU（moecat-home T24：REPL 注入 + 真机同构变化判定）
        # 板级自持输入源：交互式控制台 REPL（UART1，specs/qemu REQ-3~REQ-7）
        "qemu_console_repl.cc"
    # 声明头与实现分离：本组件全部 .h 位于 include/（config.h / qemu_devices.h），
    # .cc 留在组件根，引用一律**裸名**（如 #include "qemu_devices.h"）。
    INCLUDE_DIRS "include"
    # esp_lcd        ：面板操作（esp_lcd_panel_ops：reset / init / draw_bitmap / del）
    # esp_lcd_qemu_rgb：QEMU 虚拟 RGB 面板驱动（REQ-37；依赖声明见同目录 idf_component.yml）
    # esp_mm         ：cache 同步（esp_cache.h，把线性帧缓冲从 D-cache 写回物理内存）
    # esp_eth/esp_netif：QEMU OpenEth 虚拟 NIC 联网（REQ-D6：Init 内拉起 netif + DHCP，
    #                       IP_EVENT_ETH_GOT_IP 回调 EmitNetworkUp）
    # console       ：esp_console / linenoise（REPL 与 help、行编辑、历史，REQ-3）
    # esp_driver_uart：REPL 所在 UART1 驱动（REQ-3）
    # esp_hw_support ：esp_chip_info（version 命令，REQ-4）
    # esp_app_format ：esp_app_get_description（version 命令，REQ-4）
    REQUIRES
        framework
        wake_word           # 共享唤醒检测器组件（EspWakeWord 单检测器，esp-sr 依赖承载，F-10）
        esp_lcd
        esp_lcd_qemu_rgb
        esp_mm
        esp_eth
        esp_netif
        console
        esp_driver_uart
        esp_hw_support
        esp_app_format
    WHOLE_ARCHIVE
)

# linenoise 头位于 esp_console 组件内（components/console/linenoise），esp_console 未将其作为
# 公开 include 暴露；自写 REPL 循环需直接读行，故显式加入该目录（REQ-9：say 命令支持中文）。
idf_component_get_property(console_dir console COMPONENT_DIR)
target_include_directories(${COMPONENT_TARGET} PRIVATE ${console_dir}/linenoise)
