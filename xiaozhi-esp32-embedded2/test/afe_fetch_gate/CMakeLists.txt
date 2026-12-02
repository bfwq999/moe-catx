# test/afe_fetch_gate — AFE fetch 空闲期门控纯函数 host 单测。
#
# 覆盖对象（零 ESP/FreeRTOS 依赖纯逻辑）：
#   main/audio/include/afe_fetch_gate.h —— app::AfeFetchIdle
# 生产侧 AfeAudioEngine::FetchTask 与本测试共用同一份判定，锁死"会话外空闲不调用
# fetch_with_delay"的行为，防止 esp-sr "Ringbuffer of AFE is empty" WARN 刷屏回归。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   统一入口：./test/run_all_host_tests.sh afe_fetch_gate
cmake_minimum_required(VERSION 3.16)
project(afe_fetch_gate_host_tests C CXX)

get_filename_component(AFE_GATE_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${AFE_GATE_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

add_executable(test_afe_fetch_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_afe_fetch_gate.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_afe_fetch_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/audio/include       # afe_fetch_gate.h（裸名引用）
)
target_compile_options(test_afe_fetch_gate PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME afe_fetch_gate COMMAND test_afe_fetch_gate)
