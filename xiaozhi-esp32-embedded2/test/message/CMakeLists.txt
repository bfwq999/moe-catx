# test/message — 框架消息通道层 host 单元测试（2026-10-16 新增，specs/transport REQ-12 / AC-8~13）。
#
# 覆盖对象（均为零 ESP 依赖纯逻辑 / 或经 MSG_CHANNEL_HOST_BUILD 屏蔽日志）：
#   components/framework/message/message_envelope.cc  —— 固定信封编解码（AC-8 / AC-9）
#   components/framework/message/message_channel.cc   —— 按 type 多订阅者分发（AC-10）
#
# 通道用例用替身传输（实现 framework::xiaozhi::Transport）驱动收数回调，不连网、秒级。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/message -B /tmp/msg_wire
#   cmake --build /tmp/msg_wire -j"$(nproc)"
#   ctest --test-dir /tmp/msg_wire --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(message_host_tests C CXX)

get_filename_component(MSG_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${MSG_TEST_DIR}/../.. ABSOLUTE)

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

# ① 信封编解码（AC-8 / AC-9）
add_executable(test_message_envelope
    ${CMAKE_CURRENT_LIST_DIR}/test_message_envelope.cc
    ${PROJ_ROOT}/components/framework/message/message_envelope.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_message_envelope PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/message/include
)
target_compile_options(test_message_envelope PRIVATE -Wall -Wextra)

# ② 按 type 分发（AC-10）：替身传输驱动
add_executable(test_message_channel
    ${CMAKE_CURRENT_LIST_DIR}/test_message_channel.cc
    ${PROJ_ROOT}/components/framework/message/message_channel.cc
    ${PROJ_ROOT}/components/framework/message/message_envelope.cc
    ${PROJ_ROOT}/components/framework/message/audio_route.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_message_channel PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/message/include
    ${PROJ_ROOT}/components/framework/transport/include
)
# 屏蔽 esp_log（本层唯一 ESP 依赖），使通道可在宿主机编译运行。
target_compile_definitions(test_message_channel PRIVATE MSG_CHANNEL_HOST_BUILD)
target_compile_options(test_message_channel PRIVATE -Wall -Wextra)

# ③ 下行语音帧路由解析（AC-17③ / AC-19②③）：零 ESP 依赖纯逻辑
add_executable(test_audio_route
    ${CMAKE_CURRENT_LIST_DIR}/test_audio_route.cc
    ${PROJ_ROOT}/components/framework/message/audio_route.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_audio_route PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/message/include
)
target_compile_options(test_audio_route PRIVATE -Wall -Wextra)

# ④ 下行语音按 route 多播分发（AC-16 / AC-17 / AC-19）：替身传输驱动
add_executable(test_audio_route_dispatch
    ${CMAKE_CURRENT_LIST_DIR}/test_audio_route_dispatch.cc
    ${PROJ_ROOT}/components/framework/message/message_channel.cc
    ${PROJ_ROOT}/components/framework/message/message_envelope.cc
    ${PROJ_ROOT}/components/framework/message/audio_route.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_audio_route_dispatch PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/message/include
    ${PROJ_ROOT}/components/framework/transport/include
)
target_compile_definitions(test_audio_route_dispatch PRIVATE MSG_CHANNEL_HOST_BUILD)
target_compile_options(test_audio_route_dispatch PRIVATE -Wall -Wextra)

# ⑤ JSON 协商 + 帧解析（咔咔声修复链路）：JsonGetBool 识别布尔 audio_route ⇒ kV3，
#    剥 4 字节帧头得干净 opus；并复现旧 JsonGetInt 对布尔漏判为 0 的 bug。
add_executable(test_json_and_frame
    ${CMAKE_CURRENT_LIST_DIR}/test_json_and_frame.cc
    ${PROJ_ROOT}/components/framework/message/json_util.cc
    ${PROJ_ROOT}/components/framework/message/audio_route.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_json_and_frame PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework/message/include
)
target_compile_options(test_json_and_frame PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME message_envelope COMMAND test_message_envelope)
add_test(NAME message_channel COMMAND test_message_channel)
add_test(NAME audio_route COMMAND test_audio_route)
add_test(NAME audio_route_dispatch COMMAND test_audio_route_dispatch)
add_test(NAME json_and_frame COMMAND test_json_and_frame)
