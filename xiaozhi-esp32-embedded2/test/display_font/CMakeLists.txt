# test/display_font — display_font 纯逻辑 host 单元测试（2026-10-14 补充测试点）。
#
# 覆盖对象：components/framework/display_font/include/display_font_heap.h（零依赖 inline）
# ——字体缓冲堆预检。背景：无 PSRAM 降级启动时 CJK 字体 vector resize 超片内堆 →
# operator new 失败经 -fno-exceptions stub abort（曾致启动重启循环），预检防回归。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/display_font -B /tmp/df_test
#   cmake --build /tmp/df_test -j"$(nproc)"
#   ctest --test-dir /tmp/df_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(display_font_host_tests C CXX)

get_filename_component(DF_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${DF_TEST_DIR}/../.. ABSOLUTE)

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

add_executable(test_display_font_heap
    ${CMAKE_CURRENT_LIST_DIR}/test_display_font_heap.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_display_font_heap PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/display_font/include
)
target_compile_options(test_display_font_heap PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME display_font_heap COMMAND test_display_font_heap)
