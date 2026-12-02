# test/alarm — 闹钟判据内核 host 单元测试（moecat-remind T19/T20：AC-35~AC-39 / DM-7）
#
# 覆盖对象：main/alarm/include/ 下的零依赖判据内核（零 IDF 依赖，host 可直接编译，
# 沿 clock_lifecycle.h 先例——设备侧实现与 host 测试共用同一份判据代码）：
#   · alarm_core.h —— 条目本体 / 校验 / 增删改 / JSON 往返 / 墙钟校正 / repeat 本地推算
#     （T19：AC-35 / AC-36 / AC-39 / DM-7）
#   · alarm_ring.h —— 到点抢占受理 / 响铃会话（触摸关闭 / 贪睡恰 1 次）/ 内置铃声合成
#     （T20：AC-37 / AC-38 / AC-39）
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码；统一入口 test/run_all_host_tests.sh alarm）：
#   cmake -S test/alarm -B /tmp/alarm_wire
#   cmake --build /tmp/alarm_wire -j"$(nproc)"
#   ctest --test-dir /tmp/alarm_wire --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(alarm_host_tests C CXX)

get_filename_component(ALARM_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${ALARM_TEST_DIR}/../.. ABSOLUTE)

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

set(ALARM_INC ${PROJ_ROOT}/main/alarm/include)

# ① 判据内核·副本与排程（T19：AC-35 / AC-36 / AC-39 / DM-7）
add_executable(test_alarm_core
    ${CMAKE_CURRENT_LIST_DIR}/test_alarm_core.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_alarm_core PRIVATE ${UNITY_SRC} ${ALARM_INC})
target_compile_options(test_alarm_core PRIVATE -Wall -Wextra)
target_link_libraries(test_alarm_core PRIVATE m)

# ② 判据内核·响铃会话与铃声（T20：AC-37 / AC-38 / AC-39）
add_executable(test_alarm_ring
    ${CMAKE_CURRENT_LIST_DIR}/test_alarm_ring.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_alarm_ring PRIVATE ${UNITY_SRC} ${ALARM_INC})
target_compile_options(test_alarm_ring PRIVATE -Wall -Wextra)
target_link_libraries(test_alarm_ring PRIVATE m)

# ③ 判据内核·自定义提醒（第 5 轮 T3：AC-41 / AC-42 / AC-43 / DM-7.1）
add_executable(test_reminder_core
    ${CMAKE_CURRENT_LIST_DIR}/test_reminder_core.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_reminder_core PRIVATE ${UNITY_SRC} ${ALARM_INC})
target_compile_options(test_reminder_core PRIVATE -Wall -Wextra)
target_link_libraries(test_reminder_core PRIVATE m)

# ④ 判据内核·番茄钟（第 5 轮 T4：AC-44 / AC-45 / AC-46 / DM-7.2）
add_executable(test_pomodoro_core
    ${CMAKE_CURRENT_LIST_DIR}/test_pomodoro_core.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_pomodoro_core PRIVATE ${UNITY_SRC} ${ALARM_INC})
target_compile_options(test_pomodoro_core PRIVATE -Wall -Wextra)
target_link_libraries(test_pomodoro_core PRIVATE m)

# ⑤ 判据内核·在线循环叫床（第 7 轮 T1：AC-47）
add_executable(test_alarm_loop
    ${CMAKE_CURRENT_LIST_DIR}/test_alarm_loop.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_alarm_loop PRIVATE ${UNITY_SRC} ${ALARM_INC})
target_compile_options(test_alarm_loop PRIVATE -Wall -Wextra)
target_link_libraries(test_alarm_loop PRIVATE m)

enable_testing()
add_test(NAME alarm_core COMMAND test_alarm_core)
add_test(NAME alarm_ring COMMAND test_alarm_ring)
add_test(NAME reminder_core COMMAND test_reminder_core)
add_test(NAME pomodoro_core COMMAND test_pomodoro_core)
add_test(NAME alarm_loop COMMAND test_alarm_loop)
