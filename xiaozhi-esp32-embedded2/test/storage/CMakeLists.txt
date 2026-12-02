# test/storage — framework storage file 后端 host 单元测试（2026-10-25）
#
# 覆盖对象：components/framework/storage/littlefs/file_backend.cc —— FileHandle
#   （RAII 独立句柄）+ FileBackend 门面 + ScopedFileLock / 全局文件互斥。纯 stdio
#   语义（fopen/fread/...），host 直接编译；littlefs 挂载与真机路径由 QEMU 目标端
#   UT 覆盖（main/test/test_sleep_dial_qemu.cc），本目录不重复。
#
# 回归背景（移动端睡眠播放重启复盘）：单例 FileBackend 仅一个 fp_，两流交错即
#   句柄互串/提前 fclose；现每次 Open 返回独立 FileHandle 且在方法内持全局互斥。
#
# 用法（无需激活 IDF 环境，Unity 与 esp_err.h 取 IDF 自带源码/头）：
#   cmake -S test/storage -B /tmp/storage_ut
#   cmake --build /tmp/storage_ut -j"$(nproc)"
#   ctest --test-dir /tmp/storage_ut --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(storage_host_tests C CXX)

get_filename_component(STORAGE_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${STORAGE_TEST_DIR}/../.. ABSOLUTE)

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

# file_backend.h 依赖 esp_err.h（IDF esp_common 组件头）。
set(ESP_COMMON_INC ${IDF_PATH}/components/esp_common/include)

add_executable(test_file_backend
    ${CMAKE_CURRENT_LIST_DIR}/test_file_backend.cc
    ${PROJ_ROOT}/components/framework/storage/littlefs/file_backend.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_file_backend PRIVATE
    ${UNITY_SRC}
    ${CMAKE_CURRENT_LIST_DIR}/host_inc        # sdkconfig.h 最小桩（esp_err.h 传递依赖）
    ${PROJ_ROOT}/components/framework/storage/littlefs/include
    ${PROJ_ROOT}/components/framework/storage/include
    ${ESP_COMMON_INC}
)
target_compile_features(test_file_backend PRIVATE cxx_std_17)
target_compile_options(test_file_backend PRIVATE -Wall -Wextra)
find_package(Threads REQUIRED)
target_link_libraries(test_file_backend PRIVATE Threads::Threads)

enable_testing()
add_test(NAME file_backend COMMAND test_file_backend)
