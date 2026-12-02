# test/network — 框架弱网判定口径 host 单元测试（2026-11-01 新增）。
#
# 覆盖对象（零 ESP 依赖纯逻辑，头文件内联实现）：
#   components/framework/device/network_quality.h —— RSSI 弱信号分档 + 请求超时分档
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/network -B /tmp/net_q
#   cmake --build /tmp/net_q -j"$(nproc)"
#   ctest --test-dir /tmp/net_q --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(network_host_tests C CXX)

get_filename_component(NET_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${NET_TEST_DIR}/../.. ABSOLUTE)

# ── Unity（IDF 组件自带，vanilla API：RUN_TEST + 自定义 main）──
if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

add_executable(test_network_quality
    ${CMAKE_CURRENT_LIST_DIR}/test_network_quality.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_network_quality PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework
)
target_compile_options(test_network_quality PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME network_quality COMMAND test_network_quality)
