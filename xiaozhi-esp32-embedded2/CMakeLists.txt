cmake_minimum_required(VERSION 3.16)

# ─────────────────────────────────────────────────────────────────────────────
# 选板开关（REQ-19）：「启用哪块板」的唯一决定点。
#   BOARD 取值 = components/board_<BOARD> 的 <BOARD>
#   切换板级：改下面这一行；也可用 XIAOZHI_BOARD 环境变量临时覆盖（不落盘、不进 cache）。
# 每块板自带板特有参数的定义（Kconfig）与取值（sdkconfig.defaults）；构建时按下述规则
# 「只纳入选中板组件 + 只合并选中板默认值」，主工程 sdkconfig 不承载任何板特有参数。
# ─────────────────────────────────────────────────────────────────────────────
# qemu,waveshare_amoled_175c,moe（moe = MOE-CAT XD / DESKBOT V1.1，见 specs/board-moe）
set(BOARD "qemu")
if(DEFINED ENV{XIAOZHI_BOARD})
    set(BOARD "$ENV{XIAOZHI_BOARD}")
endif()

set(BOARD_COMPONENT_DIR "${CMAKE_CURRENT_LIST_DIR}/components/board_${BOARD}")
if(NOT EXISTS "${BOARD_COMPONENT_DIR}/CMakeLists.txt")
    file(GLOB AVAILABLE_BOARD_DIRS RELATIVE "${CMAKE_CURRENT_LIST_DIR}/components" "board_*")
    string(REPLACE ";" ", " AVAILABLE_BOARDS "${AVAILABLE_BOARD_DIRS}")
    message(FATAL_ERROR
        "Invalid BOARD='${BOARD}': '${BOARD_COMPONENT_DIR}' is not a board component.\n"
        "Available boards: ${AVAILABLE_BOARDS}\n"
        "Set BOARD in ${CMAKE_CURRENT_LIST_FILE}, or override with the XIAOZHI_BOARD environment variable.")
endif()
message(STATUS "BOARD = ${BOARD}  (components/board_${BOARD})")


# 只把选中板纳入构建：未列出的组件（含未选中板）不参与编译，其 Kconfig 也不会被加载
# —— 板间参数符号因此天然隔离，不需要靠命名约定去防冲突。
set(COMPONENTS "main;framework;board_${BOARD}")

# 只合并选中板的默认值：IDF 的 SDKCONFIG_DEFAULTS 是**多值列表且后者覆盖前者**，
# 故顺序即优先级（项目级默认 → 板级默认）。板级不可变常量已写死于各板 config.h，
# 仅当板组件自带 sdkconfig.defaults（如 QEMU 板的 IDF 内置构建开关 ETH_USE_OPENETH/FLASHSIZE）
# 时才合并；写死层板型无该文件则跳过，删文件不影响构建。
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
if(EXISTS "${BOARD_COMPONENT_DIR}/sdkconfig.defaults")
    list(APPEND SDKCONFIG_DEFAULTS "${BOARD_COMPONENT_DIR}/sdkconfig.defaults")
endif()

# sdkconfig 文件按板隔离（**所有板统一**，含 qemu）：IDF 的合并规则是「已有 sdkconfig 的值
# 优先于 sdkconfig.defaults」，若所有板共用一份工程根 sdkconfig，切板时板级默认值（分区表
# 路径 / Flash 容量 / PSRAM 模式）会被上一块板的值压住、静默沿用旧板配置 —— 实测切到 moe
# 后 CONFIG_PARTITION_TABLE_CUSTOM_FILENAME 仍是 board_qemu 的，即为此因。
# 故每块板各用 sdkconfig_<BOARD>，互不覆盖，切板无需手工删配置。
# 注意：qemu 板改为此约定后，其配置文件为 sdkconfig_qemu（首构自动从 defaults 生成）。
set(SDKCONFIG "${CMAKE_CURRENT_LIST_DIR}/sdkconfig_${BOARD}")
# 测试/联调隔离钩子（与上方 XIAOZHI_BOARD 环境覆盖同款惯例，20261109_device-http-auth）：
# XIAOZHI_SDKCONFIG 环境变量可整体替换 sdkconfig 文件（如 sdkconfig.it_auth＝
# sdkconfig_qemu 副本 + OTA 指向本地 stub），用于 QEMU 集成测试把设备指到测试
# 服务（端口纪律 5590–5599 段），不触碰各板常态配置；未设置时维持板级隔离口径。
if(DEFINED ENV{XIAOZHI_SDKCONFIG})
    set(SDKCONFIG "${CMAKE_CURRENT_LIST_DIR}/$ENV{XIAOZHI_SDKCONFIG}")
endif()
message(STATUS "SDKCONFIG = ${SDKCONFIG}（板级隔离配置）")

# font-render：本工程仅把 LVGL 8.x 当作字体引擎（取字 / 光栅化字形），不启用 LVGL 的
# 显示驱动、控件、动画、主题等。LVGL 的配置走其组件 Kconfig 的默认项；唯一需修正的是
# CONFIG_LV_ASSERT_HANDLER_INCLUDE 默认为空串（见 sdkconfig.defaults 的覆盖），否则
# lv_conf_internal.h 会将其以 `#include ""` 展开而报错。

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(embedded2)

# ─────────────────────────────────────────────────────────────────────────────
# assets(littlefs) 镜像（QEMU / 真机通用）：构建期把 main/assets/ 烤入 assets 分区
#
# 背景：idf.py qemu（以及 IDE「启动 QEMU」）每次都按 @build/flash_args 重新 merge
# 一份 qemu_flash.bin；而默认 flash_args 不含 assets 分区镜像，于是 assets 恒为
# 0xFF 未格式化 -> 每次冷启动必报 "Corrupted dir pair -> formatting"。
#
# 做法（asset-build spec）：
#   1) 从分区表推导 assets 分区字节大小 assets_size，几何据此生成（禁止写死常量）；
#   2) host 端生成器 main/assets/mkstorageimg 以 --size 给定几何、--src main/assets 把该目录
#      （对资源类型零知识、递归、扁平保留相对子路径）写入 littlefs 镜像 build/assets.bin；
#   3) 注册进 flash target —— flash_args 由 flash target 的 IMAGES 属性在 CMake generate
#      期生成，该条目随每次构建自动重建；QEMU(1MB)/1.75C(8MB) 几何均随分区表正确。
# ─────────────────────────────────────────────────────────────────────────────
partition_table_get_partition_info(assets_offset "--partition-name assets" "offset")
partition_table_get_partition_info(assets_size "--partition-name assets" "size")
if(assets_offset)
    set(ASSETS_IMG "${CMAKE_BINARY_DIR}/assets.bin")
    message(STATUS "assets partition @ ${assets_offset} (${assets_size} bytes) -> image ${ASSETS_IMG}")

    # host 端 littlefs 镜像生成器：源码在 tools/mkstorageimg/，构建期在 build 目录编译为
    # 独立 host 可执行文件（不进固件、不入库、不进资源源目录 main/assets/）。
    # 关键点：IDF 构建环境的 PATH 含 xtensa 工具链，其 as/ld 会被 host gcc 误用而报
    # "as: unrecognized option '--64'"，故用 find_program 取系统 gcc 绝对路径 + 显式 PATH 绕开。
    find_program(HOST_CC gcc PATHS /usr/bin /bin NO_DEFAULT_PATH)
    if(NOT HOST_CC)
        message(FATAL_ERROR "未找到 host gcc（/usr/bin/gcc 或 /bin/gcc），无法编译 assets 镜像生成器")
    endif()
    set(LFS_SRC "${CMAKE_CURRENT_LIST_DIR}/managed_components/joltwallet__littlefs/src")
    add_custom_command(OUTPUT "${CMAKE_BINARY_DIR}/mkstorageimg"
        COMMAND ${CMAKE_COMMAND} -E env "PATH=/usr/bin:/bin"
                "${HOST_CC}" -O2 -Wall
                -I${LFS_SRC}/littlefs -I${LFS_SRC}/littlefs/bd
                ${LFS_SRC}/littlefs/lfs.c
                ${LFS_SRC}/littlefs/lfs_util.c
                ${LFS_SRC}/littlefs/bd/lfs_filebd.c
                ${CMAKE_CURRENT_LIST_DIR}/tools/mkstorageimg/mkstorageimg.c
                -o ${CMAKE_BINARY_DIR}/mkstorageimg
        VERBATIM
    )
    # 资源目录内容作为生成依赖：仅资源变化才重生成 assets.bin，不重编工具。
    # CONFIGURE_DEPENDS 让新增/删除资源文件也能触发重新 glob（CMake 已知限制）。
    # 注：镜像生成沿用 add_custom_target + BYPRODUCTS（非 OUTPUT），避免与 IDF 对
    #     分区镜像的内部 OUTPUT 声明冲突（add_custom_command(OUTPUT assets.bin) 会报重复定义）。
    file(GLOB_RECURSE ASSETS_SRC CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/main/assets/*")
    add_custom_target(assets_img ALL
        COMMAND "${CMAKE_BINARY_DIR}/mkstorageimg"
                --size "${assets_size}" --src "${CMAKE_CURRENT_LIST_DIR}/main/assets" "${ASSETS_IMG}"
        DEPENDS "${CMAKE_BINARY_DIR}/mkstorageimg" ${ASSETS_SRC}
        BYPRODUCTS "${ASSETS_IMG}"
        VERBATIM
    )

    # 把镜像挂到 flash target 上 -> 自动出现在 flash_args（idf.py qemu 的 merge 源）
    esptool_py_flash_to_partition(flash assets "${ASSETS_IMG}")
    add_dependencies(flash assets_img)
else()
    message(WARNING "未找到 assets 分区，跳过 assets 镜像生成；"
                    "QEMU 冷启动仍会出现 Corrupted dir pair（无害的自动格式化）。")
endif()

# ─────────────────────────────────────────────────────────────────────────────
# 关闭 ESP-IDF 内置 esp_event 组件的调试噪声（编译期）
#
# 背景：esp_event 组件在每次事件分发时打印 ESP_LOGD("event", "running post ...")
# （esp-idf/components/esp_event/esp_event.c:118），与应用无关、纯属 IDF 内部噪声。
# 运行时 esp_log_level_set("event", ESP_LOG_WARN) 在「日志 v2 后端 + CACHE_AND_LINKED_LIST」
# 组合下对该组件标准 ESP_LOGD 实测不生效（标准宏走 ESP_LOG_CONFIGS_DEFAULT 全局 config，
# 不查 per-tag 运行时级别），故改用编译期手段。
#
# 做法：把 esp_event 编译期 LOG_LOCAL_LEVEL 降到 Warn(=2)，其 ESP_LOGD 直接不进二进制、
# 彻底消失；全局 Debug（CONFIG_LOG_DEFAULT_LEVEL）与其它组件日志级别不受影响。
# 数值 2 = ESP_LOG_WARN（ESP_LOG_NONE=0/ERROR=1/WARN=2/INFO=3/DEBUG=4/VERBOSE=5）。
# ─────────────────────────────────────────────────────────────────────────────
idf_component_get_property(esp_event_lib esp_event COMPONENT_LIB)
if(esp_event_lib)
    target_compile_definitions(${esp_event_lib} PRIVATE LOG_LOCAL_LEVEL=2)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# 关闭 ESP-IDF 内置 esp_driver_spi 组件的调试噪声（编译期）
#
# 背景：esp_driver_spi（IDF 6.x 中 spi_master 的实现）在每次总线加解锁时各打印一条
# DEBUG（esp-idf/components/esp_driver_spi/src/gpspi/spi_master.c:1320 与 1364）：
#   "spi_master: device0 locked the bus" / "spi_master: device0 release bus"
# 由面板 IO（esp_lcd 系列驱动）在每次收发命令/像素时触发，刷新频率越高刷得越快，
# 属与应用无关的高频噪声。
#
# 做法：与上方 esp_event 同款——把该组件编译期 LOG_LOCAL_LEVEL 降到 Warn(=2)，
# 其 ESP_LOGD 直接不进二进制、彻底消失；全局默认级别（CONFIG_LOG_DEFAULT_LEVEL=Debug）
# 与其它组件的日志级别不受影响。
#
# 目标名兼容：IDF 6.x 的组件库目标名为 `__idf_<组件名>`，IDF 5.x 为 `<组件名>`；
# 两种都探测一遍，组件未参与构建时（本板不用 SPI）静默跳过。
# ─────────────────────────────────────────────────────────────────────────────
foreach(spi_lib __idf_esp_driver_spi esp_driver_spi)
    if(TARGET ${spi_lib})
        target_compile_definitions(${spi_lib} PRIVATE LOG_LOCAL_LEVEL=2)
    endif()
endforeach()

# ─────────────────────────────────────────────────────────────────────────────
# idf.py build 自动合成 QEMU 持久化镜像 build/qemu_flash.bin（仅 qemu 板）
#
# 背景：IDE「启动 QEMU」/ run_qemu_5557.sh 依赖 build/qemu_flash.bin（含预格式化
#       assets 的持久化镜像）；此前需手动跑 gen_qemu_flash.sh。现挂到 build 末尾，
#       改固件后一行 idf.py build 即连带更新镜像，避免「启动 QEMU 报找不到镜像 /
#       跑旧固件」。
# 限制：仅当 BOARD == "qemu"（board_qemu；含 XIAOZHI_BOARD 临时覆盖口径，见上文选板
#       开关）才自动合成；其他板（waveshare / moe 等）不挂此 target、不产出 qemu_flash.bin。
# 机制：本 target 为 ALL —— idf.py build（= 构建 all）会连带执行（仅 qemu 板）。
#       依赖 flash_args 与各分区 bin（bootloader / partition_table / app / assets 均已在
#       build 期生成），保证在它们之后才 merge。命令复用 gen_qemu_flash.sh：
#         FROM_CMAKE=1  -> 处于构建中禁止再递归 idf.py build（缺失即报错退出）；
#         SKIP_ASSETS=1 -> 复用 build 内 assets_img target 已烤好的 assets.bin，避免重复工作。
#       merge 实际由脚本内 esptool 完成（pad 16MB，几何与分区表一致）。
# ─────────────────────────────────────────────────────────────────────────────
if(BOARD STREQUAL "qemu")
    set(QEMU_FLASH_BIN "${CMAKE_BINARY_DIR}/qemu_flash.bin")
    add_custom_command(
        OUTPUT "${QEMU_FLASH_BIN}"
        # 传 BUILD=当前构建目录：脚本此前默认用 $PROJ/build，在 -B 指定其它构建目录
        # （如 UT 构建 build_ut_clock、worktree 首次构建）时找不到 flash_args 而报
        # 「构建顺序异常」。cmake -E env 直接设环境变量、不经 shell，路径不会带上引号。
        COMMAND ${CMAKE_COMMAND} -E env
                BUILD=${CMAKE_BINARY_DIR}
                FROM_CMAKE=1
                SKIP_ASSETS=1
                bash "${CMAKE_CURRENT_LIST_DIR}/gen_qemu_flash.sh"
        DEPENDS
            "${CMAKE_BINARY_DIR}/flash_args"
            "${CMAKE_BINARY_DIR}/bootloader/bootloader.bin"
            "${CMAKE_BINARY_DIR}/partition_table/partition-table.bin"
            "${CMAKE_BINARY_DIR}/assets.bin"
            "${CMAKE_BINARY_DIR}/ota_data_initial.bin"
        COMMENT "合成 QEMU 持久化镜像 qemu_flash.bin（含预格式化 assets）"
        VERBATIM
    )
    add_custom_target(qemu_flash ALL DEPENDS "${QEMU_FLASH_BIN}")
    # 顺序保证：app 固件分量（embedded2.bin）不列文件边 —— IDF 对 app→bin 的产出无独立
    # ninja OUTPUT 规则（随 app 链接步骤生成），clean build 下按文件边声明会报
    # "'embedded2.bin' missing and no known rule to make it"（增量构建被旧文件掩盖）。
    # 改由 target 级依赖兜底：qemu_flash 依赖 app / assets_img（ESP-IDF 稳定 phony target），
    # 确保所有固件分量（app 链接 + embedded2.bin、assets.img 预烤）重新生成之后才 merge。
    add_dependencies(qemu_flash app assets_img)
endif()
