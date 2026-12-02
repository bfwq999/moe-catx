# test/sound_volume — 声音大小纯逻辑 host 单元测试（20261106_split-device-settings，T-1）。
#
# 覆盖对象（零 ESP / FreeRTOS 依赖纯逻辑）：
#   main/sound_volume/sound_volume.cc —— 取值校验 / 夹紧 / 启动恢复回落。
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/sound_volume -B /tmp/sound_volume_test
#   cmake --build /tmp/sound_volume_test -j"$(nproc)"
#   ctest --test-dir /tmp/sound_volume_test --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(sound_volume_host_tests C CXX)

get_filename_component(SV_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${SV_TEST_DIR}/../.. ABSOLUTE)

if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

add_executable(test_sound_volume
    ${CMAKE_CURRENT_LIST_DIR}/test_sound_volume.cc
    ${PROJ_ROOT}/main/sound_volume/sound_volume.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sound_volume PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sound_volume/include
)
target_compile_options(test_sound_volume PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME sound_volume COMMAND test_sound_volume)

# IP-1 集成测试（T-2）：VolumeSettingIT — 双入口写入、硬件生效与读取闭环。
add_executable(test_volume_setting_it
    ${CMAKE_CURRENT_LIST_DIR}/test_volume_setting_it.cc
    ${PROJ_ROOT}/main/sound_volume/sound_volume.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_volume_setting_it PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sound_volume/include
)
target_compile_options(test_volume_setting_it PRIVATE -Wall -Wextra)
add_test(NAME volume_setting_it COMMAND test_volume_setting_it)
