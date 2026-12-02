# test/screen_brightness — 屏幕亮度纯逻辑 host 测试（20261106_split-device-settings，T-1/T-2）。
#
# 覆盖对象（零 ESP / FreeRTOS 依赖纯逻辑）：
#   main/screen_brightness/screen_brightness.cc —— 状态对象 / 取值校验 / 启动恢复回落。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/screen_brightness -B /tmp/screen_brightness_test
#   cmake --build /tmp/screen_brightness_test -j"$(nproc)"
#   ctest --test-dir /tmp/screen_brightness_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(screen_brightness_host_tests C CXX)

get_filename_component(SB_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${SB_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

# AC-1~AC-7 派生单元测试（测试名带 AC 号）
add_executable(test_screen_brightness
    ${CMAKE_CURRENT_LIST_DIR}/test_screen_brightness.cc
    ${PROJ_ROOT}/main/screen_brightness/screen_brightness.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_screen_brightness PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/screen_brightness/include
)
target_compile_options(test_screen_brightness PRIVATE -Wall -Wextra)

# IP-1 集成测试（T-2）：BrightnessSettingIT — 双入口写入与读取闭环。
add_executable(test_brightness_setting_it
    ${CMAKE_CURRENT_LIST_DIR}/test_brightness_setting_it.cc
    ${PROJ_ROOT}/main/screen_brightness/screen_brightness.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_brightness_setting_it PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/screen_brightness/include
)
target_compile_options(test_brightness_setting_it PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME screen_brightness COMMAND test_screen_brightness)
add_test(NAME brightness_setting_it COMMAND test_brightness_setting_it)
