# test/wake_model_gate — 唤醒词模型名门控与 manifest 解析 host 单测（IP-7 / IT-7 host 档）。
#
# 覆盖对象（零 ESP/FreeRTOS 依赖纯逻辑，20261118_wakenet-switch AC-32）：
#   main/ota/include/wake_model_gate.h —— app::WakeModelNameValid / app::ParseWakeModelManifest
#   （生产 worker 与 WS 受理与本测试共用同一份判定；下载-装载运行级归 qemu UT + ⑤ 真机，
#    本档为 host 判定层 + AC-33 静态 grep 组合承载）
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   统一入口：./test/run_all_host_tests.sh wake_model_gate
#   手动：cmake -S test/wake_model_gate -B /tmp/wake_gate_test && cmake --build ... && ctest ...
cmake_minimum_required(VERSION 3.16)
project(wake_model_gate_host_tests C CXX)

get_filename_component(WAKE_GATE_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${WAKE_GATE_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

add_executable(test_wake_model_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_wake_model_gate.cc
    ${PROJ_ROOT}/main/ota/wake_sha256.cc   # 零依赖 SHA-256（NIST 向量锁正确性，见下）
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_wake_model_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ota/include         # wake_model_gate.h / wake_sha256.h（裸名引用）
)
target_compile_options(test_wake_model_gate PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME wake_model_gate COMMAND test_wake_model_gate)
