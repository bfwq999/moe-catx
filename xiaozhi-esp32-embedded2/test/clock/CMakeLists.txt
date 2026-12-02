# test/clock — 钟表 host 单元测试（20261027_rebuild-clock-theme，T-1/T-2/T-3/T-4/T-5/T-6）
#
# 覆盖对象：main/clock/ 下的纯逻辑层（零 IDF 依赖，host 可直接编译）：
#   · clock_container.h —— 容器头与条目表解析、CRC32（UT-1~UT-7）
#   · clock_layout.h    —— 布局按路径取值与取样表回退（UT-8~UT-10）
#   · clock_viewport.h  —— 星期映射与居中留边（UT-11~UT-13、UT-35、UT-36）
#   · clock_text.h      —— 时间/日期格式与未校时占位、渐变取色（UT-14~UT-18）
#   · clock_face.h      —— 整帧合成顺序、动态层相位推进、脏区（UT-19~UT-25）
#   · clock_theme_field.h —— 更新动作判定（UT-26~UT-28）
#
# 用法（无需激活 IDF 环境，Unity 取 IDF 自带源码）：
#   cmake -S test/clock -B /tmp/clock_wire
#   cmake --build /tmp/clock_wire -j"$(nproc)"
#   ctest --test-dir /tmp/clock_wire --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(clock_host_tests C CXX)

get_filename_component(CLOCK_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${CLOCK_TEST_DIR}/../.. ABSOLUTE)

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

set(CLOCK_INC ${PROJ_ROOT}/main/clock/include)

# 打包往返用例需要 python（跑生产者侧打包器）
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    set(CLOCK_PY "${Python3_EXECUTABLE}")
else()
    set(CLOCK_PY "python3")
endif()

# ① 容器解析（UT-1~UT-7）
add_executable(test_clock_container
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_container.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_container PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_container PRIVATE -Wall -Wextra)

# ② 布局解析（UT-8~UT-10）
add_executable(test_clock_layout
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_layout.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_layout PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_layout PRIVATE -Wall -Wextra)

# ③ 星期映射与视口（UT-11~UT-13、UT-35、UT-36）
add_executable(test_clock_viewport
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_viewport.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_viewport PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_viewport PRIVATE -Wall -Wextra)

# ④ 文本格式与渐变取色（UT-14~UT-18）
add_executable(test_clock_text
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_text.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_text PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_text PRIVATE -Wall -Wextra)
target_link_libraries(test_clock_text PRIVATE m)

# ⑤ 整帧合成与动态层（UT-19~UT-25）
add_executable(test_clock_face
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_face.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_face PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_face PRIVATE -Wall -Wextra)
target_link_libraries(test_clock_face PRIVATE m)

# ⑥ 更新动作判定（UT-26~UT-28）
add_executable(test_clock_theme_field
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_theme_field.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_theme_field PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_theme_field PRIVATE -Wall -Wextra)

# ⑥b 设备时区设置纯逻辑（20261114_device-timezone T56：AC-30/AC-33 TZ 构造段）
add_executable(test_clock_timezone
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_timezone.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_timezone PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_timezone PRIVATE -Wall -Wextra)

# ⑥c 表盘配置纯逻辑（20261126_clock-device-config：包 id 校验 / 制式参数 / FormatClock 12h）
add_executable(test_clock_config
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_config.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_config PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_config PRIVATE -Wall -Wextra)
target_link_libraries(test_clock_config PRIVATE m)

# ⑦ 应用生命周期（UT-32 / UT-33 / UT-34 / UT-42 / UT-45，判据内核 clock_lifecycle.h）
add_executable(test_clock_app
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_app.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_app PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_app PRIVATE -Wall -Wextra)

# ⑧ 主题获取流程（UT-29 / UT-30 / UT-31 / UT-43 / UT-44，判据内核 clock_lifecycle.h）
add_executable(test_clock_updater
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_updater.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_updater PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_updater PRIVATE -Wall -Wextra)

# ⑨ 打包往返的**消费者**侧（IT-7 / UT-40）；生产者由 gen_pack_fixture.py 承担
add_executable(test_clock_pack_roundtrip
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_pack_roundtrip.cc
)
target_include_directories(test_clock_pack_roundtrip PRIVATE ${CLOCK_INC})
target_compile_options(test_clock_pack_roundtrip PRIVATE -Wall -Wextra)

# ⑩ 钟面画布预留池（2026-11-27：boot 预留 + 运行期整轮借还，零依赖 inline 头）
add_executable(test_clock_canvas_pool
    ${CMAKE_CURRENT_LIST_DIR}/test_clock_canvas_pool.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_clock_canvas_pool PRIVATE ${UNITY_SRC} ${CLOCK_INC})
target_compile_options(test_clock_canvas_pool PRIVATE -Wall -Wextra)

enable_testing()
add_test(NAME clock_container COMMAND test_clock_container)
add_test(NAME clock_layout COMMAND test_clock_layout)
add_test(NAME clock_viewport COMMAND test_clock_viewport)
add_test(NAME clock_text COMMAND test_clock_text)
add_test(NAME clock_face COMMAND test_clock_face)
add_test(NAME clock_theme_field COMMAND test_clock_theme_field)
add_test(NAME clock_timezone COMMAND test_clock_timezone)
add_test(NAME clock_config COMMAND test_clock_config)
add_test(NAME clock_app COMMAND test_clock_app)
add_test(NAME clock_canvas_pool COMMAND test_clock_canvas_pool)
add_test(NAME clock_updater COMMAND test_clock_updater)
add_test(NAME clock_pack_roundtrip
    COMMAND ${CMAKE_COMMAND}
            -DPY=${CLOCK_PY}
            -DSCRIPT=${CMAKE_CURRENT_LIST_DIR}/gen_pack_fixture.py
            -DTOOL=$<TARGET_FILE:test_clock_pack_roundtrip>
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/pack_roundtrip.bin
            -P ${CMAKE_CURRENT_LIST_DIR}/run_pack_roundtrip.cmake
)
