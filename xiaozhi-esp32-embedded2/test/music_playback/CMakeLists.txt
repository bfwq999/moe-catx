# test/music_playback — 音乐播放组件 host 纯逻辑单元测试（music-playback T-5，
# specs/specs/music-playback：embedded2-api C-1/C-2 + integration-test IP-3/IP-4/IP-5 可 host 化断言）。
#
# 覆盖对象（零 ESP 依赖纯逻辑）：
#   main/state/include/app_states.h + app_states.cc —— 音乐播放二级态常量与状态名（AC-11/AC-12 前提）；
#   main/music_playback/include/music_routes.h     —— 本组件音频路由值常量（AC-2 路由隔离前提）；
#   main/music_playback/include/music_signal.h     —— music_playback 信令解析纯逻辑（AC-2/AC-11/AC-12/AC-14）。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码；统一入口 test/run_all_host_tests.sh music_playback）：
#   cmake -S test/music_playback -B build/host_tests/music_playback
#   cmake --build build/host_tests/music_playback -j"$(nproc)"
#   ctest --test-dir build/host_tests/music_playback --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(music_playback_host_tests C CXX)

get_filename_component(MP_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${MP_TEST_DIR}/../.. ABSOLUTE)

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

# ① 音乐播放二级态常量与状态名（AC-11/AC-12 前提 + AC-11 日志锚点）：
#    app_states.cc 仅依赖 main_state.h（纯头），framework::ToString 以测试内桩满足链接。
add_executable(test_music_playback_state
    ${MP_TEST_DIR}/test_music_playback_state.cc
    ${PROJ_ROOT}/main/state/app_states.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_music_playback_state PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/state/include
    ${PROJ_ROOT}/components/framework/state/include
    ${PROJ_ROOT}/main/music_playback/include
)
target_compile_options(test_music_playback_state PRIVATE -Wall -Wextra)

# ② music_playback 信令解析（AC-2 字段契约 / AC-11 进入驱动 / AC-12 退出与 reason / AC-14 容错）：
#    music_signal.h 为零 ESP 依赖纯头，cJSON 以 managed_components 源码直编（test/sleep 同款惯例）。
set(CJSON_DIR ${PROJ_ROOT}/managed_components/espressif__cjson/cJSON)
add_executable(test_music_playback_signal
    ${MP_TEST_DIR}/test_music_playback_signal.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_music_playback_signal PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/music_playback/include
    ${CJSON_DIR}
)
target_compile_options(test_music_playback_signal PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME music_playback_state COMMAND test_music_playback_state)
add_test(NAME music_playback_signal COMMAND test_music_playback_signal)
