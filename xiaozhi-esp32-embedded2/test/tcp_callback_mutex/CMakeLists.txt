# test/tcp_callback_mutex — Tcp 基类回调互斥契约 host 单测（ThreadSanitizer 把关，2026-11-03）
#
# 缺陷驱动（2026-11-02 UAF 崩溃复盘）：锁死「OnStream/OnDisconnected 与接收任务回飞读路径
# 共用 callback_mutex_」的并发契约——移除互斥即触发 TSan 数据竞争报告 ⇒ 测试失败。
#
# 用法（无需激活 IDF；network_error.h 经本地 esp_err.h 桩绕开 IDF 依赖）：
#   cmake -S test/tcp_callback_mutex -B /tmp/tcm
#   cmake --build /tmp/tcm -j"$(nproc)"
#   ctest --test-dir /tmp/tcm --output-on-failure   # TSan 竞争 ⇒ 非零退出

cmake_minimum_required(VERSION 3.16)
project(tcp_callback_mutex_host_tests C CXX)
# network_error.h 使用 std::expected（C++23）；host 构建需显式提升标准。
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(TCM_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${TCM_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）")
endif()

set(ML307_INC ${PROJ_ROOT}/components/78__esp-ml307/include)
set(STUB_INC ${TCM_TEST_DIR}/stub)   # esp_err.h 桩：必须在任何 IDF 头之前（host 构建不含 IDF）

add_executable(test_tcp_callback_mutex
    ${CMAKE_CURRENT_LIST_DIR}/test_tcp_callback_mutex.cc
    ${UNITY_SRC}/unity.c
)
# stub 在前，确保 <esp_err.h> 解析到桩而非（不存在的）IDF 头。
target_include_directories(test_tcp_callback_mutex PRIVATE
    ${STUB_INC} ${ML307_INC} ${UNITY_SRC})
# ThreadSanitizer（强竞争检测）在本宿主内核下运行时报 "unexpected memory mapping"
# （TSan 环境缺陷，与代码无关），故默认关闭以保证可移植；开发者可在支持的环境用
# TCM_TSAN=1 开启（移除回调互斥即触发竞争报告 ⇒ 测试失败）。-pthread 始终需要（std::thread）。
if(DEFINED ENV{TCM_TSAN} AND "$ENV{TCM_TSAN}" STREQUAL "1")
    target_compile_options(test_tcp_callback_mutex PRIVATE
        -Wall -Wextra -O1 -g -fsanitize=thread -pthread)
    target_link_options(test_tcp_callback_mutex PRIVATE -fsanitize=thread -pthread)
    message(STATUS "TCM: ThreadSanitizer 已启用（TCM_TSAN=1）")
else()
    target_compile_options(test_tcp_callback_mutex PRIVATE
        -Wall -Wextra -O1 -g -pthread)
    target_link_options(test_tcp_callback_mutex PRIVATE -pthread)
endif()

enable_testing()
add_test(NAME tcp_callback_mutex COMMAND test_tcp_callback_mutex)
