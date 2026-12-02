# 数字人引擎纯逻辑 host 单元测试（specs/digital-human design §18.10 / AC-46~56）。
#
# 纯逻辑优先 host（AGENTS.md 单元测试规范）：V20 起引擎内核为纯 C 的 rig/（解析 / 求值 /
# 合成三层，无 RTOS 与显示依赖），全部可在 PC gcc + Unity + CTest 直跑，秒级反馈。
# 渲染 / 显示类集成验证另走 idf.py ut（QEMU，仅辅助断言）。
#
# 用法（无需激活 IDF 环境）：
#   cmake -S test/digital_human -B /tmp/dh_host_test
#   cmake --build /tmp/dh_host_test -j"$(nproc)"
#   ctest --test-dir /tmp/dh_host_test --output-on-failure
#
# 说明：Unity 取 IDF 自带源码（单一事实源，避免仓库内复制一份），经 IDF_PATH 环境变量
# 定位；未设置时回退到本机默认安装路径。

cmake_minimum_required(VERSION 3.16)
project(digital_human_host_tests C CXX)

# ── 路径推导：test/digital_human → 工程根 ──────────────────────────────
get_filename_component(DH_TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${DH_TEST_DIR}/../.. ABSOLUTE)
set(DH_DIR ${PROJ_ROOT}/main/digital_human)

# ── Unity（IDF 组件自带，vanilla API：RUN_TEST + 自定义 main）──────────
if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_SRC}/unity.c)
    message(FATAL_ERROR
        "未找到 IDF Unity 源码（${UNITY_SRC}/unity.c）；请先激活 IDF 环境或设置 IDF_PATH")
endif()

# ── 引擎内核源（V20：rig/ 三层全部为纯 C、板级无关）────────────────────
set(DH_RIG_SRCS
    ${DH_DIR}/rig/rig_types.c
    ${DH_DIR}/rig/rig_pack.c
    ${DH_DIR}/rig/rig_rule.c
    ${DH_DIR}/rig/rig_render.c)

# V21 下行嘴形驱动（延迟线 + talk:start/stop 激活），纯逻辑、零 ESP 依赖，host 可直链。
set(DH_MOUTH_DRIVER_SRC ${DH_DIR}/dh_mouth_driver.c)

# AC-111 REPL 表情命令按当前主题动态解析（纯逻辑、零 heap 分配、零 IDF 依赖），host 可直链。
set(DH_EXPR_RESOLVER_SRC ${DH_DIR}/dh_expr_resolver.c)

# AC-107/110 设备当前主题 WS 上行上报（纯逻辑载荷构造 + 发送出口 seam，零 IDF 依赖），host 可直链。
set(DH_THEME_STATE_REPORT_SRC ${DH_DIR}/dh_theme_state_report.c)

set(DH_INCLUDE_DIRS
    ${DH_DIR}                                      # rig/ 下头以 rig/xxx.h 引用
    ${DH_DIR}/include                              # 纯逻辑声明头（裸名引用）
    ${PROJ_ROOT}/main/state/include                # app_states.h（digital_human_gate.h 依赖）
    ${PROJ_ROOT}/components/framework/state/include  # main_state.h（framework::MainState 纯枚举）
    ${PROJ_ROOT}/managed_components/espressif__cjson/cJSON  # rig_pack.c 依赖 cJSON.h
    ${UNITY_SRC})

# cJSON 源（纯 C 库，host 可直接编译）——rig_pack 测试需要。
set(CJSON_SRC ${PROJ_ROOT}/managed_components/espressif__cjson/cJSON/cJSON.c)
if(NOT EXISTS ${CJSON_SRC})
    message(FATAL_ERROR "未找到 cJSON 源码（${CJSON_SRC}）；请先 idf.py build 拉取 managed_components")
endif()

# ── Unity 静态库（各测试目标共享）────────────────────────────────────
add_library(unity STATIC ${UNITY_SRC}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_SRC})
# rig 测试用双精度断言（参数边界/补间），Unity 的 double 实现要求宏在 unity.c 编译期同样生效。
target_compile_definitions(unity PUBLIC UNITY_INCLUDE_DOUBLE)

# ── 每测试文件一个可执行 + 一个 CTest 用例（独立判定，失败可定位）──────
set(DH_TEST_FILES
    test_rig_pack.cc               # V20 资源包解析与坏包拒绝（REQ-21~23，AC-46/47/48）
    test_rig_pack_streamed.cc      # 20261026 分段流式装载：== 整包逐字节等价 + 无整包连续块依赖（REQ-28 / AC-70 / AC-71）
    test_rig_pack_v3.cc            # 20261028 XZRG v3：旧 v2 拒绝 / 压缩损坏拒绝 / 展开等价参考（AC-47/70/71/73, TP-F33/B12）
    test_rig_rule.cc               # V20 运行时求值：表达式/派生/命令/手动覆盖（REQ-24，AC-49/50/51）
    test_rig_render.cc             # V20 合成器像素级断言（REQ-24，AC-52）
    test_rig_speech.cc             # V20 语音驱动口型（REQ-25，AC-55）
    test_digital_human_map.cc      # T-UT2 REPL 命令映射（含 cry→WRONGED 修正、未知名→HAPPY）
    test_digital_human_gate.cc     # T-UT5 相关 / AC-5 直入门控
    test_digital_human_memory.cc   # T-UT6 内存分配回退（mock 分配器）
    test_digital_human_speech.cc   # V10 语音活动检测 VAD 纯逻辑
    test_digital_human_listen.cc   # V21 上行驱动聆听、不驱动嘴（AC-66/67）
    test_server_emotion_retired.cc   # AC-110/DEC-2 退役守护（T38-11）：映射表已删 + main/ 零残留 + 未知名引擎拒绝
    test_theme_slot.cc             # V15 主题双槽纯逻辑（REQ-13/14/15，AC-26）
    test_dh_reload_plan.cc         # V16 热替换决策纯逻辑（REQ-17.2/17.4，AC-30）
    test_dh_takeover_owner.cc      # V19 接管归属决策纯逻辑（REQ-20，AC-40/42/43/44/45）
    test_dh_stage_layout.cc       # V20.5 画布在面板中的居中布局纯函数（REQ-25.2，AC-61/62）
    test_dh_display_gate.cc       # V21 显示通路可用性纯判定（REQ-26，AC-68；零依赖）
    test_display_flush_rect.cc    # 框架 FlushFrameRect 默认退化契约（design §19.4；stubs 隔离 ESP，不链接 rig）
    test_rig_render_incremental.cc  # §19.5 增量脏矩形渲染 == 整帧（T-IR2；脏区无漏检）
    test_rig_render_incremental_preview.cc  # §19.5 增量路径累积结果 == 预览 golden（T-IR2b）
    test_digital_human_downlink.cc    # V21 下行口型驱动：上升沿触发，验证嘴随音节开合（AC-51/评审 bug）
    test_digital_human_expressions.cc # 全表情系统性回归：逐表情接受/参数匹配/帧区分/REPL映射（防头痛医头）
    test_digital_human_render_consistency.cc # 像素级一致性：C 引擎渲染 vs 预览参考帧（整屏/眼区/嘴区+身份）
    export_expr_frames.cc           # C 引擎侧：导出每个表情稳定帧 BMP，供与预览侧像素对比
    test_digital_human_iris_layer.cc # 回归锁：遮罩图层绘制 frames 部件（虹膜）；眨眼半闭帧虹膜不丢失
    test_digital_human_mouth_pipeline.cc       # V21 下行嘴形驱动端到端集成（真实 MouthDriver + 真实 rig）
    test_digital_human_speak.cc       # 20261030 human speak 自播放嘴型：合成 RMS → voice 行为 → MouthShape 起伏（closure 「嘴型不动」盲区）
    test_rig_frame_integrity.cc     # 20261103 帧完整性回归锁：两阶段取像/失败整帧放弃/淘汰重展开一致（底图丢失缺陷驱动）
    test_dh_render_early_fail.cc    # 20261101 真机缺陷驱动：合成早退（入参非法 / acc 分配失败）必须返回负值并清零脏区
    test_dh_load_gate.cc            # 20261108 接管水位门禁双底线纯判定（AC-86；零依赖）
    test_dh_resident.cc             # 20261110 开机长驻清缓存 API：清空-重取逐字节等价 + 压缩流保留（AC-99）
    test_dh_lifecycle_gate.cc       # 20261109 渲染资源生命周期门禁（AC-95/96；零依赖）
    test_dh_release_gate.cc         # 20261201 交还超时兜底 + 完成事件幂等（AC-99；零依赖）
    test_dh_voice_gate.cc           # 20261112 下行 talk 边沿门控（AC-104；零依赖）
    test_rig_theme_cards.cc         # 20261116 主题表情卡解析/装载校验/别名原语（AC-105/111，T38-9）
    test_dh_expr_resolver.cc        # 20261116 REPL 表情命令按当前主题动态解析（AC-111，T38-10）
    test_theme_state_report.cc)     # 20261116 设备当前主题 WS 上行上报（AC-107/110，T38-12）

# V10 语音活动检测纯逻辑源（仅 test_digital_human_speech 需要）。
set(SPEECH_VAD_SRC ${DH_DIR}/speech_vad.c)

# rig 测试需链接引擎内核与 cJSON；纯逻辑测试零额外依赖。
set(DH_TEST_NEEDS_RIG test_rig_pack_v3 test_rig_pack test_rig_pack_streamed test_rig_rule test_rig_render test_rig_speech test_digital_human_listen test_digital_human_downlink test_digital_human_expressions test_digital_human_render_consistency test_rig_render_incremental test_rig_render_incremental_preview export_expr_frames test_digital_human_iris_layer test_digital_human_mouth_pipeline test_digital_human_speak test_rig_frame_integrity test_dh_render_early_fail test_dh_resident test_rig_theme_cards test_dh_expr_resolver test_server_emotion_retired)
set(DH_TEST_NEEDS_VAD test_digital_human_speech)
set(DH_TEST_NEEDS_LISTEN test_digital_human_listen)
set(DH_TEST_NEEDS_GATE test_dh_voice_gate)
set(DH_TEST_NEEDS_EXPR_RESOLVER test_dh_expr_resolver)
set(DH_TEST_NEEDS_THEME_STATE test_theme_state_report)

enable_testing()
foreach(f ${DH_TEST_FILES})
    get_filename_component(name ${f} NAME_WE)
    add_executable(${name} ${f})
    target_include_directories(${name} PRIVATE ${DH_INCLUDE_DIRS})
    target_link_libraries(${name} PRIVATE unity m z)
    if(${name} STREQUAL "test_display_flush_rect")
        # 框架 Device/DisplayDevice 头依赖 esp_err/event_*：以 stubs/ 提供最小 ESP 桩，
        # 只编译 display.h（纯虚 + 默认内联实现），不链接 ESP/框架实现、也不链接 rig/cJSON。
        target_include_directories(${name} PRIVATE
            ${DH_TEST_DIR}/stubs
            ${PROJ_ROOT}/components/framework
            ${PROJ_ROOT}/components/framework/event/include)
    endif()
    if(${name} IN_LIST DH_TEST_NEEDS_RIG)
        target_sources(${name} PRIVATE ${DH_RIG_SRCS} ${CJSON_SRC} ${DH_MOUTH_DRIVER_SRC})
        # 资源包 / 夹具 / 主题源用编译期绝对路径（ctest 的工作目录是 build 目录，
        # 相对路径会解析不到；也让测试可从任意目录运行）。
        target_compile_definitions(${name} PRIVATE
            DH_THEME_BIN="${PROJ_ROOT}/main/assets/xiaozhi/0/emote.bin"
            DH_ROBOT_THEME_BIN="${PROJ_ROOT}/../xiaozhi-esp32-scripts/make_human_assets/themes/robot/emote.bin"
            DH_FIXTURES_DIR="${PROJ_ROOT}/../xiaozhi-esp32-scripts/make_human_assets/tests/fixtures"
            DH_THEME_SRC="${PROJ_ROOT}/../xiaozhi-esp32-scripts/make_human_assets/themes/paopao/theme.json"
            DH_REF_DIR="${PROJ_ROOT}/test/digital_human/data")
    endif()
    if(${name} IN_LIST DH_TEST_NEEDS_LISTEN)
        target_sources(${name} PRIVATE ${DH_DIR}/dh_listen_params.c)
    endif()
    if(${name} IN_LIST DH_TEST_NEEDS_VAD)
        target_sources(${name} PRIVATE ${SPEECH_VAD_SRC})
        target_include_directories(${name} PRIVATE ${DH_DIR}/include)
    endif()
    if(${name} IN_LIST DH_TEST_NEEDS_GATE)
        target_sources(${name} PRIVATE ${DH_DIR}/dh_voice_gate.c)
    endif()
    if(${name} IN_LIST DH_TEST_NEEDS_EXPR_RESOLVER)
        target_sources(${name} PRIVATE ${DH_EXPR_RESOLVER_SRC})
    endif()
    if(${name} IN_LIST DH_TEST_NEEDS_THEME_STATE)
        target_sources(${name} PRIVATE ${DH_THEME_STATE_REPORT_SRC})
    endif()
    if(${name} STREQUAL "test_server_emotion_retired")
        # AC110_1/2 文件系统/源码扫描守护：需要工程根 main/ 绝对路径（ctest 工作目录是 build）。
        target_compile_definitions(${name} PRIVATE DH_MAIN_DIR="${PROJ_ROOT}/main")
    endif()
    if(${name} STREQUAL "test_theme_state_report")
        # AC107_14 生产接线静态守护：需要工程根 main/ 绝对路径（ctest 工作目录是 build）。
        target_compile_definitions(${name} PRIVATE DH_MAIN_DIR="${PROJ_ROOT}/main")
    endif()
    add_test(NAME ${name} COMMAND ${name})
endforeach()
