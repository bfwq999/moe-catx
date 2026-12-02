# test/interaction_memory — 交互记忆纯逻辑 host 单元测试（20261110_record-interaction-memory，
# IT-9 / AC-58~AC-63）。
#
# 覆盖对象：main/xiaozhi/include/interaction_memory.h 零依赖 inline 头——上报片段构造
# （AC-60/63）、成功返回写入口径（AC-61）、心情值变化才写（AC-59/62）、键长约束（AC-58）。
# 「读旧 → 上报 → 成功后才写」次序纪律由三函数组合口径锁死；存储读写（Load/Record）
# 走真实 NVS，属目标端读回断言职责（embedded2-api §1.23，QEMU/真机）。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   ./test/run_all_host_tests.sh interaction_memory

cmake_minimum_required(VERSION 3.16)
project(interaction_memory_host_tests C CXX)

get_filename_component(IM_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${IM_TEST_DIR}/../.. ABSOLUTE)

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

add_executable(test_interaction_memory
    ${IM_TEST_DIR}/test_interaction_memory.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_interaction_memory PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_interaction_memory PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME interaction_memory COMMAND test_interaction_memory)
