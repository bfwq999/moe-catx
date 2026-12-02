# test/device_state — 设备事实上报纯逻辑 host 单元测试（moecat-home · 20261102 T23）。
#
# 覆盖对象：main/xiaozhi/include/device_report_policy.h + device_report_policy.cc
# （零 IDF 依赖纯逻辑：SOC 钳制 / 变化阈值 / 60s 兜底 / 120ms 去重 / 载荷精确形状 /
#  INV-6 mood 红线源码扫描）。用例名带 AC 号（AC-29 / AC-30 / AC-31）。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码；统一入口 test/run_all_host_tests.sh）：
#   bash test/run_all_host_tests.sh device_state

cmake_minimum_required(VERSION 3.16)
project(device_state_host_tests C CXX)

get_filename_component(XZ_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${XZ_TEST_DIR}/../.. ABSOLUTE)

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

add_executable(test_device_state
    ${CMAKE_CURRENT_LIST_DIR}/test_device_state.cc
    ${PROJ_ROOT}/main/xiaozhi/device_report_policy.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_device_state PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
# INV-6 mood 红线源码扫描（test 内 fopen 源文件断言）：传入待扫描源码的绝对路径。
target_compile_definitions(test_device_state PRIVATE
    MOECAT_POLICY_SRC="${PROJ_ROOT}/main/xiaozhi/device_report_policy.cc"
    MOECAT_POLICY_HDR="${PROJ_ROOT}/main/xiaozhi/include/device_report_policy.h"
    MOECAT_PROTOCOL_SRC="${PROJ_ROOT}/main/xiaozhi/xiaozhi_protocol.cc"
    MOECAT_PROTOCOL_HDR="${PROJ_ROOT}/main/xiaozhi/include/xiaozhi_protocol.h"
)
target_compile_options(test_device_state PRIVATE -Wall -Wextra)

add_executable(test_theme_progress
    ${CMAKE_CURRENT_LIST_DIR}/test_theme_progress.cc
    ${PROJ_ROOT}/main/xiaozhi/device_report_policy.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_theme_progress PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_theme_progress PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME device_state_policy COMMAND test_device_state)
add_test(NAME theme_progress_policy COMMAND test_theme_progress)
