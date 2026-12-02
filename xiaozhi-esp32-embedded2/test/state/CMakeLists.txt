# test/state — 应用侧状态机纯逻辑 host 单元测试（2026-10-25 新增，
# specs/wifi-provisioning REQ-24 / AC-38，20261025_skip-provision-unsupported）。
#
# 覆盖对象（零 ESP 依赖纯头）：
#   main/state/include/app_provision_need.h —— 启动分支「能否/是否需要配网」两问判定。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/state -B /tmp/state_host_test
#   cmake --build /tmp/state_host_test -j"$(nproc)"
#   ctest --test-dir /tmp/state_host_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(state_host_tests C CXX)

get_filename_component(STATE_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${STATE_TEST_DIR}/../.. ABSOLUTE)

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

# 启动分支纯判定（AC-38）：四分支 + 跳过原因枚举。
add_executable(test_app_provision_need
    ${STATE_TEST_DIR}/test_app_provision_need.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_app_provision_need PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/state/include
)
target_compile_options(test_app_provision_need PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME app_provision_need COMMAND test_app_provision_need)
