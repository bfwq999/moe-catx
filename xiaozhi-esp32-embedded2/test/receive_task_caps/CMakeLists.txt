# test/receive_task_caps — 接收任务栈落域决策 host 单元测试
# 覆盖对象：components/78__esp-ml307/include/receive_task_caps.h（零依赖纯函数）。
# 缺陷驱动（2026-11-02）：锁死「同步读 flash 的接收任务栈必须片内」——曾把 tcp_receive
# 栈搬去 SPIRAM，下行 emote 回调在该任务上同步加载 littlefs 主题 → 关 cache 断言复位。
#
# 用法（无需激活 IDF，Unity 取 IDF 自带源码）：
#   cmake -S test/receive_task_caps -B /tmp/rtc
#   cmake --build /tmp/rtc -j"$(nproc)"
#   ctest --test-dir /tmp/rtc --output-on-failure
cmake_minimum_required(VERSION 3.16)
project(receive_task_caps_host_tests C CXX)

get_filename_component(RTC_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${RTC_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）")
endif()

set(RTC_INC ${PROJ_ROOT}/components/78__esp-ml307/include)

add_executable(test_receive_task_caps
    ${CMAKE_CURRENT_LIST_DIR}/test_receive_task_caps.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_receive_task_caps PRIVATE ${UNITY_SRC} ${RTC_INC})
target_compile_options(test_receive_task_caps PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME receive_task_caps COMMAND test_receive_task_caps)
