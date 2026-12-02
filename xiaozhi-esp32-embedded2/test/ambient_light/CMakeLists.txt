# test/ambient_light — 氛围灯纯逻辑 host 测试（20261106_split-device-settings，T-1/T-2）。
#
# 覆盖对象（零 ESP / FreeRTOS 依赖纯逻辑）：
#   main/ambient_light/ambient_light.cc —— 三元组状态对象 / 整组校验 / 整组启动恢复 / 整组写入模板。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/ambient_light -B /tmp/ambient_light_test
#   cmake --build /tmp/ambient_light_test -j"$(nproc)"
#   ctest --test-dir /tmp/ambient_light_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(ambient_light_host_tests C CXX)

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

# AC-1~AC-7 派生单元测试（测试名带 AC 号，含整组补偿回滚）
add_executable(test_ambient_light
    ${CMAKE_CURRENT_LIST_DIR}/test_ambient_light.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_ambient_light PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ambient_light/include
)
target_compile_options(test_ambient_light PRIVATE -Wall -Wextra)

# AC-5 亮灯触发仲裁单测（T10；20261115 T20 按 F-CHA-09 改写）：AmbientLightController —
# 用户写入/表情色触发亮灯、会话切出灭灯、启动恢复不 push、无灯板降级 / 失败语义。
add_executable(test_ambient_light_light
    ${CMAKE_CURRENT_LIST_DIR}/test_ambient_light_light.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light_light.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_ambient_light_light PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ambient_light/include
    ${PROJ_ROOT}/main/state/include   # app_states.h（app::kAiChatting 等二级态）
    ${PROJ_ROOT}/components/framework/state/include   # main_state.h（纯头）
)
target_compile_options(test_ambient_light_light PRIVATE -Wall -Wextra)

# IP-1 集成测试（T-2/批 B3 T13）：AmbientLightSettingIT — 双入口写入、整组持久化与读取闭环
# + 断言⑧（批 B3）：经真实 MCP JSON-RPC tools/call 分发链获取（McpServer 核心零 ESP 依赖）。
# ── cJSON：优先系统 find_package，否则编译工程/IDF managed_components 源码（同 test/mcp 口径）。
# cJSON 为 IDF managed 组件，host 纯逻辑验证环境若无 cJSON（非 IDF 环境、未拉 managed_components）
# 则跳过该 IT 目标，不影响其余纯逻辑测试构建（环境缺失 → 该 IT SKIPPED）。
find_package(cJSON QUIET)
if(cJSON_FOUND)
    set(CJSON_TARGET cJSON::cjson)
    set(HAVE_CJSON TRUE)
else()
    set(CJSON_SRC_DIR "${PROJ_ROOT}/managed_components/espressif__cjson")
    if(NOT EXISTS "${CJSON_SRC_DIR}/cJSON/cJSON.c" AND DEFINED ENV{IDF_PATH})
        set(CJSON_SRC_DIR "$ENV{IDF_PATH}/managed_components/espressif__cjson")
    endif()
    if(EXISTS "${CJSON_SRC_DIR}/cJSON/cJSON.c")
        add_library(cjson_static STATIC "${CJSON_SRC_DIR}/cJSON/cJSON.c")
        target_include_directories(cjson_static PUBLIC "${CJSON_SRC_DIR}/cJSON")
        set(CJSON_TARGET cjson_static)
        set(HAVE_CJSON TRUE)
    else()
        set(HAVE_CJSON FALSE)
        message(STATUS "cJSON 不可用（非 IDF 环境且无 managed_components）：跳过 test_ambient_light_setting_it")
    endif()
endif()
if(HAVE_CJSON)
add_executable(test_ambient_light_setting_it
    ${CMAKE_CURRENT_LIST_DIR}/test_ambient_light_setting_it.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light_light.cc
    ${PROJ_ROOT}/components/framework/mcp/mcp_tool.cc
    ${PROJ_ROOT}/components/framework/mcp/mcp_server.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_ambient_light_setting_it PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ambient_light/include
    ${PROJ_ROOT}/main/state/include
    ${PROJ_ROOT}/components/framework/state/include
    ${PROJ_ROOT}/components/framework/mcp/include
)
target_link_libraries(test_ambient_light_setting_it PRIVATE ${CJSON_TARGET})
target_compile_options(test_ambient_light_setting_it PRIVATE -Wall -Wextra)
endif()

# IP-2 集成测试（批 B3 T13；20261115 T21 按 F-CHA-09 改写）：AmbientLightLightIT —
# 写入/表情色/状态切换/启动恢复 → 亮灯触发仲裁 → WS2812 下发（T20 轮补 add_test 接线：批 B3 交付疏漏，IT-2 一直未进统一入口统计）。
add_executable(test_ambient_light_light_it
    ${CMAKE_CURRENT_LIST_DIR}/test_ambient_light_light_it.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light_light.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_ambient_light_light_it PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ambient_light/include
    ${PROJ_ROOT}/main/state/include
    ${PROJ_ROOT}/components/framework/state/include
)
target_compile_options(test_ambient_light_light_it PRIVATE -Wall -Wextra)

# F-17（emoji-ambient-link）纯逻辑测试（T-13/T-14/T-15）：映射表 + 表情色通道（AC-95/96/97）。
add_executable(test_emoji_ambient_link
    ${CMAKE_CURRENT_LIST_DIR}/test_emoji_ambient_link.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light.cc
    ${PROJ_ROOT}/main/ambient_light/ambient_light_light.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_emoji_ambient_link PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/ambient_light/include
    ${PROJ_ROOT}/main/state/include                   # app_states.h（app::kAiChatting 等二级态）
    ${PROJ_ROOT}/components/framework/state/include    # main_state.h（纯头，framework::MainState）
)
target_compile_options(test_emoji_ambient_link PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME ambient_light COMMAND test_ambient_light)
add_test(NAME ambient_light_light COMMAND test_ambient_light_light)
if(HAVE_CJSON)
add_test(NAME ambient_light_setting_it COMMAND test_ambient_light_setting_it)
endif()
add_test(NAME ambient_light_light_it COMMAND test_ambient_light_light_it)
add_test(NAME emoji_ambient_link COMMAND test_emoji_ambient_link)
