# test/xiaozhi — xiaozhi 消息解析纯逻辑 host 单元测试（2026-10-14 新增，REQ-10 / AC-16）。
#
# 覆盖对象：main/xiaozhi/include/emotion_field.h（下行 JSON 的 emotion 字段提取，
# 零依赖 inline 头）。llm / emote 两通道共用，防协议空格变体/缺失回归。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/xiaozhi -B /tmp/xz_test
#   cmake --build /tmp/xz_test -j"$(nproc)"
#   ctest --test-dir /tmp/xz_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(xiaozhi_host_tests C CXX)

get_filename_component(XZ_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${XZ_TEST_DIR}/../.. ABSOLUTE)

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

add_executable(test_xiaozhi_emotion
    ${CMAKE_CURRENT_LIST_DIR}/test_emotion_field.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_emotion PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_emotion PRIVATE -Wall -Wextra)

# V16：xiaozhi 消息字段提取（REQ-16.1/16.4，AC-28）。
add_executable(test_xiaozhi_xiaozhi
    ${CMAKE_CURRENT_LIST_DIR}/test_xiaozhi_theme_field.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_xiaozhi PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_xiaozhi PRIVATE -Wall -Wextra)

# 下行待解码队列积压护栏（audio_backlog.h，零依赖 inline 头）。
add_executable(test_xiaozhi_audio_backlog
    ${CMAKE_CURRENT_LIST_DIR}/test_audio_backlog.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_audio_backlog PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_audio_backlog PRIVATE -Wall -Wextra)

# 20261108_multi-turn-chat：会话内连续多轮聆听轮次决策（turn_gate.h，零依赖 inline 头，AC-53~56）。
add_executable(test_xiaozhi_multi_turn
    ${CMAKE_CURRENT_LIST_DIR}/test_multi_turn.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_multi_turn PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_multi_turn PRIVATE -Wall -Wextra)

# 2026-11-10 首响盲区修复：采集残留排空预算（audio_input_flush.h，零依赖 inline 头）。
add_executable(test_xiaozhi_input_flush
    ${CMAKE_CURRENT_LIST_DIR}/test_input_flush.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_input_flush PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_input_flush PRIVATE -Wall -Wextra)

# 20261123_idle-emote-return：会话静默表情回退两档续订状态机（idle_two_stage_gate.h，AC-150~153）。
add_executable(test_xiaozhi_idle_two_stage
    ${CMAKE_CURRENT_LIST_DIR}/test_idle_two_stage.cc
    ${PROJ_ROOT}/main/digital_human/speech_vad.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_idle_two_stage PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
    ${PROJ_ROOT}/main/digital_human/include
)
target_link_libraries(test_xiaozhi_idle_two_stage PRIVATE m)
target_compile_options(test_xiaozhi_idle_two_stage PRIVATE -Wall -Wextra)

# 20261123_interrupt-audio-continuity：tts stop 上行排空门控（uplink_flush_gate.h，AC-161）。
add_executable(test_xiaozhi_uplink_flush_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_uplink_flush_gate.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_uplink_flush_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_uplink_flush_gate PRIVATE -Wall -Wextra)

# 20261124_self-echo-loop：tts stop 幂等去重（tts_stop_gate.h，AC-166 / DEC-4）。
add_executable(test_xiaozhi_tts_stop_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_tts_stop_gate.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_tts_stop_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_tts_stop_gate PRIVATE -Wall -Wextra)

# 2026-11-27 唤醒词词名 → 上报中文映射（wake_word_display.h，零依赖 inline 头）。
add_executable(test_xiaozhi_wake_word_display
    ${CMAKE_CURRENT_LIST_DIR}/test_wake_word_display.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_wake_word_display PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_wake_word_display PRIVATE -Wall -Wextra)

# 20261203_wakeword-match-source：唤醒上报文本解析（wake_word_display.h，AC-34 / IP-31⑥）。
add_executable(test_xiaozhi_wake_word_report
    ${CMAKE_CURRENT_LIST_DIR}/test_wake_word_report.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_wake_word_report PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_compile_options(test_xiaozhi_wake_word_report PRIVATE -Wall -Wextra)

# 20261130_offline-wake-prompt：离线提示门控（offline_prompt_gate.h + 裸帧资源元数据，AC-196~199）。
add_executable(test_xiaozhi_offline_prompt_gate
    ${CMAKE_CURRENT_LIST_DIR}/test_offline_prompt_gate.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_offline_prompt_gate PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
# AC-201：资源断言需按工程根定位 assets ogg 产物与固件源码
target_compile_definitions(test_xiaozhi_offline_prompt_gate PRIVATE
    XZ_PROJ_ROOT="${PROJ_ROOT}"
)
target_compile_options(test_xiaozhi_offline_prompt_gate PRIVATE -Wall -Wextra)

# 20261201_opus-dec-lifecycle：解码器生命周期并发安全（opus_dec_lifecycle.h，AC-202 / IP-30）。
# host 档经 __has_include 分支用 std::mutex/std::thread 与固件 FreeRTOS 静态信号量结构同构。
find_package(Threads REQUIRED)
add_executable(test_xiaozhi_opus_dec_lifecycle
    ${CMAKE_CURRENT_LIST_DIR}/test_opus_dec_lifecycle.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_opus_dec_lifecycle PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/xiaozhi/include
)
target_link_libraries(test_xiaozhi_opus_dec_lifecycle PRIVATE Threads::Threads)
target_compile_options(test_xiaozhi_opus_dec_lifecycle PRIVATE -Wall -Wextra)

# 20261203_disable-aec：AFE 装配开关常量（afe_assembly_config.h，AC-203/AC-204 / IP-31）。
# AfeAudioEngine::Init 本体依赖 esp-sr 无法 host 编译，装配判定收敛 header-only 常量直断言。
add_executable(test_xiaozhi_afe_assembly
    ${CMAKE_CURRENT_LIST_DIR}/test_afe_assembly.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_xiaozhi_afe_assembly PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/audio/include
)
target_compile_options(test_xiaozhi_afe_assembly PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME xiaozhi_afe_assembly COMMAND test_xiaozhi_afe_assembly)
add_test(NAME xiaozhi_opus_dec_lifecycle COMMAND test_xiaozhi_opus_dec_lifecycle)
add_test(NAME xiaozhi_offline_prompt_gate COMMAND test_xiaozhi_offline_prompt_gate)
add_test(NAME xiaozhi_emotion COMMAND test_xiaozhi_emotion)
add_test(NAME xiaozhi_xiaozhi COMMAND test_xiaozhi_xiaozhi)
add_test(NAME xiaozhi_audio_backlog COMMAND test_xiaozhi_audio_backlog)
add_test(NAME xiaozhi_multi_turn COMMAND test_xiaozhi_multi_turn)
add_test(NAME xiaozhi_input_flush COMMAND test_xiaozhi_input_flush)
add_test(NAME xiaozhi_idle_two_stage COMMAND test_xiaozhi_idle_two_stage)
add_test(NAME xiaozhi_uplink_flush_gate COMMAND test_xiaozhi_uplink_flush_gate)
add_test(NAME xiaozhi_tts_stop_gate COMMAND test_xiaozhi_tts_stop_gate)
add_test(NAME xiaozhi_wake_word_display COMMAND test_xiaozhi_wake_word_display)
add_test(NAME xiaozhi_wake_word_report COMMAND test_xiaozhi_wake_word_report)
