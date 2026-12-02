# test/task — 统一任务创建门面 放置决策纯函数 host 单测（AC-76 / IP-7）。
#
# 覆盖对象：components/framework/task/task_decision.cc（无 FreeRTOS 依赖的纯函数）。
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/task -B /tmp/xz_test_task
#   cmake --build /tmp/xz_test_task -j"$(nproc)"
#   ctest --test-dir /tmp/xz_test_task --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(task_host_tests C CXX)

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

set(FW_TASK_DIR ${PROJ_ROOT}/components/framework/task)

add_executable(test_task_launcher
    ${CMAKE_CURRENT_LIST_DIR}/test_task_launcher.cc
    ${FW_TASK_DIR}/task_decision.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_task_launcher PRIVATE
    ${UNITY_SRC}
    ${FW_TASK_DIR}/include
)
target_compile_options(test_task_launcher PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME task_launcher COMMAND test_task_launcher)

# ── 注册表一致性 / 删除前必注销 不变量 host 单测（防悬垂 TCB 回归，AC-77 相关）──
# 用 FreeRTOS/ESP 桩在 host 侧编译 task_launcher.cc（无需激活 IDF 运行环境）。
set(STUB_DIR ${CMAKE_CURRENT_LIST_DIR}/host_stubs)
add_executable(test_task_registry
    ${CMAKE_CURRENT_LIST_DIR}/test_task_registry.cc
    ${FW_TASK_DIR}/task_launcher.cc
    ${FW_TASK_DIR}/task_decision.cc
    ${STUB_DIR}/stubs.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_task_registry PRIVATE
    ${UNITY_SRC}
    ${STUB_DIR}            # FreeRTOS / ESP 桩（须先于真实 include，避免命中其它头）
    ${FW_TASK_DIR}/include
)
target_compile_options(test_task_registry PRIVATE -Wall -Wextra)
add_test(NAME task_registry COMMAND test_task_registry)
