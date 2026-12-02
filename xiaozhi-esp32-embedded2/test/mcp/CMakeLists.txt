# test/mcp — 框架 MCP 服务 host 单元测试（本 feature：固件侧 MCP Server）。
#
# 覆盖对象（零 ESP 依赖纯逻辑）：
#   components/framework/mcp/mcp_tool.cc     —— 工具模型 / 参数 / content 渲染
#   components/framework/mcp/mcp_server.cc  —— 注册 / 解析路由 / 响应 / 激活时机
#
# 校验契约见 specs/mcp/spec.md 的 AC-2 / AC-4 / AC-5 / AC-6 / AC-7 / AC-8 / AC-10。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码；cJSON 取系统库或工程 managed_components）：
#   cmake -S test/mcp -B /tmp/mcp_host
#   cmake --build /tmp/mcp_host -j"$(nproc)"
#   ctest --test-dir /tmp/mcp_host --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(mcp_host_tests C CXX)

get_filename_component(MCP_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${MCP_TEST_DIR}/../.. ABSOLUTE)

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

# ── cJSON：优先系统 find_package，否则编译工程 managed_components 源码 ──
find_package(cJSON QUIET)
if(cJSON_FOUND)
    set(CJSON_TARGET cJSON::cjson)
else()
    set(CJSON_SRC_DIR "${PROJ_ROOT}/managed_components/espressif__cjson")
    if(NOT EXISTS "${CJSON_SRC_DIR}/cJSON/cJSON.c" AND DEFINED ENV{IDF_PATH})
        set(CJSON_SRC_DIR "$ENV{IDF_PATH}/managed_components/espressif__cjson")
    endif()
    add_library(cjson_static STATIC "${CJSON_SRC_DIR}/cJSON/cJSON.c")
    target_include_directories(cjson_static PUBLIC "${CJSON_SRC_DIR}/cJSON")
    set(CJSON_TARGET cjson_static)
endif()

add_executable(test_mcp
    ${CMAKE_CURRENT_LIST_DIR}/test_mcp.cc
    ${PROJ_ROOT}/components/framework/mcp/mcp_tool.cc
    ${PROJ_ROOT}/components/framework/mcp/mcp_server.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_mcp PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/mcp/include
)
target_link_libraries(test_mcp PRIVATE ${CJSON_TARGET})
target_compile_options(test_mcp PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME mcp COMMAND test_mcp)
