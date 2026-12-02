# test/ai_language — 聊天输出语言纯逻辑 host 单元测试（20261121_ai-settings-relocate，T54）。
#
# 覆盖对象（零 ESP / FreeRTOS 依赖纯逻辑）：
#   main/ai_language/ai_language.cc —— 取值校验 / 启动恢复回落。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/ai_language -B /tmp/ai_language_test
#   cmake --build /tmp/ai_language_test -j"$(nproc)"
#   ctest --test-dir /tmp/ai_language_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(ai_language_host_tests C CXX)

get_filename_component(AL_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${AL_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

add_executable(test_ai_language
    ${CMAKE_CURRENT_LIST_DIR}/test_ai_language.cc
    ${PROJ_ROOT}/main/ai_language/ai_language.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_ai_language PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ai_language/include
)
target_compile_options(test_ai_language PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME ai_language COMMAND test_ai_language)
