# test/codec — 下行音频输出投递 host 单元测试（specs/xiaozhi-service plan/unittest.md UT-F26）。
#
# 覆盖对象（零 ESP/FreeRTOS 依赖纯逻辑，仅需三个极简桩头）：
#   components/framework/device/audio_output.cc  —— DeliverPcm（下行 PCM 投递到 codec 输出通路）
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/codec -B /tmp/codec_test
#   cmake --build /tmp/codec_test -j"$(nproc)"
#   ctest --test-dir /tmp/codec_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(codec_host_tests C CXX)

get_filename_component(CODEC_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${CODEC_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

add_executable(test_deliver_pcm
    ${CMAKE_CURRENT_LIST_DIR}/test_deliver_pcm.cc
    ${PROJ_ROOT}/components/framework/device/audio_output.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_deliver_pcm PRIVATE
    ${UNITY_SRC}
    ${CMAKE_CURRENT_LIST_DIR}/host_stubs                  # 极简 ESP 桩头（esp_err / esp_event_base / esp_log）
    ${PROJ_ROOT}/components/framework                     # device/codec.h / device/audio_output.h（裸名引用）
    ${PROJ_ROOT}/components/framework/event/include       # 框架事件头（event_base.h / event_bus.h / event_types.h）
)
target_compile_options(test_deliver_pcm PRIVATE -Wall -Wextra)

# AC-11 限幅/缩放纯逻辑 host 单测（board_qemu::ClampPcm / VolumeToScale，零环境依赖）。
add_executable(test_codec_pcm
    ${CMAKE_CURRENT_LIST_DIR}/test_codec_pcm.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_codec_pcm PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/board_qemu/include      # codec_pcm.h（裸名引用）
)
target_compile_options(test_codec_pcm PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME deliver_pcm COMMAND test_deliver_pcm)
add_test(NAME codec_pcm COMMAND test_codec_pcm)

# F-18（full-duplex-voice）设备侧 host 门控断言（T-20，AC-103）。
add_executable(test_aec_uplink_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_aec_uplink_gate.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_aec_uplink_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/framework
    ${PROJ_ROOT}/components/framework/device   # device/audio_uplink_gate.h
)
target_compile_options(test_aec_uplink_gate PRIVATE -Wall -Wextra)

add_test(NAME aec_uplink_gate COMMAND test_aec_uplink_gate)

# F-18（full-duplex-voice）播放期 barge-in 打断判定 host 单测（T-20，AC-101）。
# 覆盖 app::ShouldTriggerBargeIn（生产代码与测试共用同一份判定，纯逻辑零 ESP 依赖）。
add_executable(test_barge_in_abort
    ${CMAKE_CURRENT_LIST_DIR}/test_barge_in_abort.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_barge_in_abort PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include   # barge_in_gate.h
)
target_compile_options(test_barge_in_abort PRIVATE -Wall -Wextra)

add_test(NAME barge_in_abort COMMAND test_barge_in_abort)

# 20261124_self-echo-loop：板级静默增益恢复窗守卫（mic_gain_gate.h，AC-26 / DEC-B2）。
add_executable(test_mic_gain_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_mic_gain_gate.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_mic_gain_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/components/board_moe/include   # mic_gain_gate.h（裸名引用）
)
target_compile_options(test_mic_gain_gate PRIVATE -Wall -Wextra)

add_test(NAME mic_gain_gate COMMAND test_mic_gain_gate)
