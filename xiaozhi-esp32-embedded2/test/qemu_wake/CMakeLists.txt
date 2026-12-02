# test/qemu_wake — QEMU 本地唤醒纯逻辑 host 单元测试（specs/specs/qemu F-10 / AC-17）。
#
# 覆盖对象（零 ESP/FreeRTOS 依赖纯逻辑）：
#   components/board_qemu/include/wake_downmix.h —— DecodeMicCh0（交织 [mic, ref] 取 ch0 降混）
#
# 用法（无需激活 IDF 环境，由 test/run_all_host_tests.sh 统一跑）：
#   cmake -S test/qemu_wake -B /tmp/qemu_wake_test
#   cmake --build /tmp/qemu_wake_test -j"$(nproc)"
#   ctest --test-dir /tmp/qemu_wake_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(qemu_wake_host_tests C CXX)

get_filename_component(WAKE_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${WAKE_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

# AC-17 交织降混纯逻辑 host 单测（board_qemu::DecodeMicCh0，零环境依赖）。
add_executable(test_wake_downmix
    ${CMAKE_CURRENT_LIST_DIR}/test_wake_downmix.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_wake_downmix PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/board_qemu/include      # wake_downmix.h（裸名引用）
)
target_compile_options(test_wake_downmix PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME wake_downmix COMMAND test_wake_downmix)
