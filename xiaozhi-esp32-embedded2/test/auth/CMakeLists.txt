# test/auth — 设备凭证与 HTTP 自动鉴权 host 单测（20261109_device-http-auth，T-5）
#
# 覆盖对象：components/framework/auth/ 下的零 IDF 依赖路径：
#   · auth_http.h/.cc        —— AuthHttp 装饰器注入四态（AC-92）
#   · device_token.h/.cc     —— 凭证单点持久化语义（AC-91）+ WS 同源回落（AC-93）
#
# 说明：auth 经 78__esp-ml307 的 http.h 传递包含 esp_err.h（IDF 头）；host 侧用
# ${IDF_PATH} 的 esp_common include + stub/sdkconfig.h 空桩编译（network_error.h
# 仅用到 esp_err_t/ESP_OK 等基础定义）。持久化真实落盘不在此覆盖——归 IT-10（QEMU 真实 NVS）。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/auth -B /tmp/auth_wire
#   cmake --build /tmp/auth_wire -j"$(nproc)"
#   ctest --test-dir /tmp/auth_wire --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(auth_host_tests C CXX)

get_filename_component(AUTH_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${AUTH_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

set(AUTH_INC ${PROJ_ROOT}/components/framework/auth/include)
set(ML307_INC ${PROJ_ROOT}/components/78__esp-ml307/include)
set(ESP_COMMON_INC ${IDF_PATH}/components/esp_common/include)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ① AuthHttp 注入四态（AC-92）
add_executable(test_auth_http
    ${AUTH_TEST_DIR}/test_auth_http.cc
    ${PROJ_ROOT}/components/framework/auth/auth_http.cc
    ${PROJ_ROOT}/components/framework/auth/device_token.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_auth_http PRIVATE
    ${UNITY_SRC} ${AUTH_INC} ${ML307_INC} ${ESP_COMMON_INC} ${AUTH_TEST_DIR}/stub)
target_compile_options(test_auth_http PRIVATE -Wall -Wextra)

# ② DeviceToken 持久化语义 + WS 同源回落（AC-91 / AC-93）
add_executable(test_device_token
    ${AUTH_TEST_DIR}/test_device_token.cc
    ${PROJ_ROOT}/components/framework/auth/device_token.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_device_token PRIVATE
    ${UNITY_SRC} ${AUTH_INC} ${ML307_INC} ${ESP_COMMON_INC} ${AUTH_TEST_DIR}/stub)
target_compile_options(test_device_token PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME auth_http COMMAND test_auth_http)
add_test(NAME device_token COMMAND test_device_token)
