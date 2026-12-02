# test/sleep — 睡眠表盘动画引擎 host 单元测试（20261021_sleep-mode，T-3）
#
# 覆盖对象：main/sleep/sleep_fx.c —— 表盘动画引擎（纯 C、整数运算、零 IDF 依赖，
#   原样移植自参考工程 moe-cat-xd/sleep_fx.c），故可直接在宿主机编译运行。
#
# 验收点：↔ F-1 AC-2（动画持续运行、每帧仅推送改动区域）、UT-1（渲染确定性）
#   · 同一 t_ms 两次渲染逐像素一致（纯函数、可暂停/单步/回放）
#   · 脏矩形数量与内容集合稳定（局部刷新的判据锚点）
#   · 时间推进后画面确有变化（非静止退化）
#   · 脏矩形坐标落在 360×360 画布内且非空
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/sleep -B /tmp/sleep_fx
#   cmake --build /tmp/sleep_fx -j"$(nproc)"
#   ctest --test-dir /tmp/sleep_fx --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(sleep_host_tests C CXX)

get_filename_component(SLEEP_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${SLEEP_TEST_DIR}/../.. ABSOLUTE)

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

# ① 动画引擎渲染确定性（F-1 AC-2 / UT-1）
add_executable(test_sleep_fx_render
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_fx_render.cc
    ${PROJ_ROOT}/main/sleep/sleep_fx.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_fx_render PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
)
# 引擎迁自参考工程（IDF 5.5.4 时期代码风格），宿主机下仅告警不阻断（-Wall -Wextra 不加 -Werror）。
target_compile_options(test_sleep_fx_render PRIVATE -Wall -Wextra)

# ② 命令解析（F-3 AC-1 / AC-4、UT-58~B7）：纯逻辑 + cJSON（host 直接编译组件源码）
set(CJSON_DIR ${PROJ_ROOT}/managed_components/espressif__cjson/cJSON)
add_executable(test_sleep_command
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_command.cc
    ${PROJ_ROOT}/main/sleep/sleep_command.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_command PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
    ${CJSON_DIR}
)
target_compile_options(test_sleep_command PRIVATE -Wall -Wextra)

# ③ 配置与定时进入判定（F-7 AC-1~AC-4、UT-65~B14）：纯逻辑（NVS 读写由
#    SLEEP_CONFIG_HOST_BUILD 屏蔽，既有 MSG_CHANNEL_HOST_BUILD 同款惯例）
add_executable(test_sleep_config
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_config.cc
    ${PROJ_ROOT}/main/sleep/sleep_config.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_config PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
)
target_compile_definitions(test_sleep_config PRIVATE SLEEP_CONFIG_HOST_BUILD)
target_compile_options(test_sleep_config PRIVATE -Wall -Wextra)

# ④ 主题管理（F-1 AC-9~AC-11、UT-11/UT-16）：清单解析 / 枚举 / .stpk 归档校验
add_executable(test_sleep_themes
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_themes.cc
    ${PROJ_ROOT}/main/sleep/sleep_themes.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_themes PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
    ${CJSON_DIR}
)
target_compile_definitions(test_sleep_themes PRIVATE SLEEP_THEMES_HOST_BUILD)
target_compile_options(test_sleep_themes PRIVATE -Wall -Wextra)

# ⑤ 场景标识推导（F-5 AC-2 / UT-36，T-11）：manifest 地址 → 主题标识（纯逻辑 + 回落）
add_executable(test_sleep_scene_map
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_scene_map.cc
    ${PROJ_ROOT}/main/sleep/sleep_themes.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_scene_map PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
    ${CJSON_DIR}
)
target_compile_definitions(test_sleep_scene_map PRIVATE SLEEP_THEMES_HOST_BUILD)
target_compile_options(test_sleep_scene_map PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME sleep_fx_render COMMAND test_sleep_fx_render)
add_test(NAME sleep_command COMMAND test_sleep_command)
add_test(NAME sleep_config COMMAND test_sleep_config)
add_test(NAME sleep_themes COMMAND test_sleep_themes)
add_test(NAME sleep_scene_map COMMAND test_sleep_scene_map)

# ⑥ 主题资源运行期下载的纯逻辑（T-22 / F-1 AC-9）：基址推导 / 地址拼装 / 备用槽 /
#    底图尺寸校验 / SFXZ 头校验（下载 IO 本身为固件侧，不进 host）
add_executable(test_sleep_theme_download
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_theme_download.cc
    ${PROJ_ROOT}/main/sleep/sleep_theme_pack.cc
    ${PROJ_ROOT}/main/sleep/sleep_themes.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_theme_download PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
    ${CJSON_DIR}
)
target_compile_definitions(test_sleep_theme_download PRIVATE SLEEP_THEMES_HOST_BUILD)
target_compile_options(test_sleep_theme_download PRIVATE -Wall -Wextra)
add_test(NAME sleep_theme_download COMMAND test_sleep_theme_download)

# ⑦ 主题包容器（SLTP v1）解析（T-3 / T-7 / F-1 AC-12）：结构判据逐条 + 条目内容级判据
add_executable(test_sleep_theme_pack
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_theme_pack.cc
    ${PROJ_ROOT}/main/sleep/sleep_theme_pack.cc
    ${PROJ_ROOT}/main/sleep/sleep_themes.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_theme_pack PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
    ${CJSON_DIR}
)
target_compile_definitions(test_sleep_theme_pack PRIVATE SLEEP_THEMES_HOST_BUILD)
target_compile_options(test_sleep_theme_pack PRIVATE -Wall -Wextra)
add_test(NAME sleep_theme_pack COMMAND test_sleep_theme_pack)

# ⑧ 包内场景定义（scene.json）解析（T-5 / F-1 AC-13）：JSON → 动态场景
add_executable(test_sleep_scene_def
    ${CMAKE_CURRENT_LIST_DIR}/test_sleep_scene_def.cc
    ${PROJ_ROOT}/main/sleep/sleep_scene_def.cc
    ${CJSON_DIR}/cJSON.c
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_sleep_scene_def PRIVATE
    ${UNITY_SRC}
    ${PROJ_ROOT}/main/sleep/include
    ${CJSON_DIR}
)
target_compile_options(test_sleep_scene_def PRIVATE -Wall -Wextra)
add_test(NAME sleep_scene_def COMMAND test_sleep_scene_def)
