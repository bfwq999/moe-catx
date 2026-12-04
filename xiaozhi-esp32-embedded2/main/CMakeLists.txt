# 主组件（应用，REQ-13 / REQ-22 / REQ-31 / REQ-32 / REQ-33 / REQ-36）：
#   - include/       ：主工程**顶层声明头**（application.h 入口类 / app_events.h 应用服务事件域），
#                      裸名引用；实现就近聚合在 main/ 根（REQ-36：与 state/include + state/*.cc 同构）
#   - application.h/.cc ：**应用入口**（`app::App : framework::App`，REQ-32 / REQ-34）：经三个扩展点把派生
#                      上下文 / 派生状态机交回框架，并在应用侧监听扩展点内订阅订阅者；
#                      文件名**不得**为 app.h（框架入口基类头即 app.h，REQ-33③）
#   - state/         ：应用侧状态扩展（业务态常量 + 业务上下文派生 + 主轴状态机 + 网络轴/云端会话状态机）；
#                      声明统一落 state/include/（裸名引用），实现 .cc 与声明就近聚合在 state/ 内
#                      （与 components/framework/state/include + state/*.cc 同约定，REQ-16 / REQ-26 / REQ-33①）；
#                      设备级主轴状态机机制与通用状态在 components/framework/state/
#   - app_events.h/.cc ：应用事件域（**只保留 base 作扩展点**；输入语义事件已归设备域
#                      framework::Board::EventId，REQ-31④；应用服务语义 OTA / 绑定 / 云端会话 / 音乐 /
#                      睡觉 … 在此扩展；配网服务语义已随服务上提框架 —— framework::kProvisionEventBase，
#                      wifi-provisioning REQ-11 / REQ-47）
#   - xiaozhi/       ：应用侧功能模块（小智云端会话服务，xiaozhi-service）：会话协议抽象
#                      `protocol.{h,cc}` + 基于框架传输层的实现 `xiaozhi_protocol.{h,cc}`；
#                      只做会话协议语义（hello 协商 / 音频帧编解码 / 业务消息收发 / C 轴上报），
#                      连接生命周期复用 framework::WebSocketService（websocket2）
#   - ota/           ：应用侧功能模块（**每个功能模块独立建目录**，当前为 OTA / 云端配置
#                      `ota_service.{h,cc}`；配网服务已上提为框架能力，落 components/framework/provision/，
#                      REQ-11 / REQ-47；后续云端会话 / 音乐 … 各自建 main/<module>/ 目录）
#   - main.cc        ：入口函数 `app_main`（**零类定义**，REQ-33④）：创建入口实例 + Init() + 取用打印；
#                      装配（实例创建 / 订阅 / 板级初始化）由 framework::App::Init() 编排，
#                      总线为全局唯一单例、无需创建与注入；按键不由装配方触发
#                      —— 板级自持输入源并在板内归一后广播语义事件（REQ-31⑤）
#
# INCLUDE_DIRS："include" 与 "state/include"（两层声明头各以裸名互引，如 #include "application.h" /
#   "app_events.h" / "app_states.h"；**不暴露 main/ 根** —— 顶层声明头已全部入 include/，REQ-36；
#   框架头经 REQUIRES framework 继承的 app/include、state/include、event/include、"." 可达，
#   如 #include "app.h" / "state_machine.h"）。
# main → board_<x> 方向合规（REQ-6）：REPL 业务命令（say）经 board_qemu 扩展入口注册，
# 故 main 须链接 board_qemu。当前仅 qemu 板带 REPL（board_waveshare 等真机板无 REPL 业务命令），
# 切换非 qemu 板时须将 board_qemu 从本依赖移除。

# PAOPAO 数字人主题资源包（V15，REQ-12）：不再随固件 EMBED_FILES 内嵌（消除 app/ota
# 分区中的资源占用；当前实测包体积 5,307,464B ≈ 5.06MiB，早期注释里的 2.24MB 已漂移）。
# 唯一权威来源 = assets 分区 littlefs 的
# /assets/xiaozhi/<0|1>/emote.bin（A/B 双槽，活动槽由 NVS xiaozhi_slot 指定，
# 出厂预置槽 0），运行期由 theme_loader.c 的 theme_load_file 加载；下载-校验-翻槽的
# 动态更新见 theme_updater.cc（design §15）。pack 工具 tools/digital_human/pack_theme.py 不变。
# 装载口径（20261026 / AC-70）：**分段流式**，像素按素材条目分散持有，不要求整包落在单一
# 连续 PSRAM 块——8MiB PSRAM 上曾因最大连续块 4.75MiB < 包 5.06MiB 而加载失败。

# ── REPL 源与板级依赖按选中板条件化（specs/board-moe REQ-10）────────────────────────
# REPL 扩展入口（board_qemu::ReplExtension / RegisterReplExtension）来自 board_qemu，
# 而非 qemu 板不带 REPL。若无条件把 board_qemu 纳入构建，切换板型时会与选中板同时进链接，
# 触发 framework::CreateBoard() 多重定义（两者都以 WHOLE_ARCHIVE 提供强定义）。
# 故仅在 BOARD=qemu 时纳入 REPL 源、链接 board_qemu 并定义 XIAOZHI_BOARD_QEMU_REPL。
# ── 当前选中板型的判定（specs/board-moe REQ-10）──────────────────────────────
# IDF 会先在**独立 cmake 进程**里解析一遍组件依赖：该进程无 CMakeCache、无普通变量
# BOARD，工程根 CMakeLists 在其中也未执行（实测 CMAKE_CACHEFILE_DIR 为空）。故本文件
# 必须能自行判定选板 —— 该进程里可见的只有「环境变量」与「磁盘文件」，按序探测：
#   1) 环境变量 XIAOZHI_BOARD（命令行切板，工程根同样据此覆盖）；
#   2) 工程根 CMakeLists.txt 的 `set(BOARD "…")` 字面量（改文件切板；跳过引用 ENV 的那行）。
# 二者都与工程根的单一决定点同源，不存在第二份真相。
set(MAIN_BOARD "")
if(DEFINED ENV{XIAOZHI_BOARD} AND NOT "$ENV{XIAOZHI_BOARD}" STREQUAL "")
    set(MAIN_BOARD "$ENV{XIAOZHI_BOARD}")
else()
    file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/../CMakeLists.txt" _board_set_lines
         REGEX "^[ \t]*set\\(BOARD[ \t]+\"")
    foreach(_line IN LISTS _board_set_lines)
        if(NOT _line MATCHES "ENV\\{")
            string(REGEX MATCH "set\\(BOARD[ \t]+\"([^\"]*)\"" _m "${_line}")
            if(_m)
                set(MAIN_BOARD "${CMAKE_MATCH_1}")
            endif()
        endif()
    endforeach()
endif()
if(MAIN_BOARD STREQUAL "")
    set(MAIN_BOARD "qemu")
endif()

set(MAIN_REPL_SRCS "")
set(MAIN_BOARD_DEP "")
# AFE 声学前端（F-18 / T-21 + F-9 qemu 扩板）：仅具备 AEC 参考通道的板编入。
# 参考通道三种来源（AFE 侧 input_format 均为 "MR" 且 aec_init=true）：
#   · waveshare_amoled_175c：硬件参考通道（ES7210 第 2 ADC 通道，config.h BOARD_AUDIO_INPUT_REFERENCE）；
#   · moe：软件参考回环（无参考 ADC 通道，Write 存播放 PCM、Read 取延迟样本作参考）；
#   · qemu：QEMU 侧参考旁路（虚拟音频设备 CTRL b3 ref_en，[mic,ref] 交织帧，
#     F-9 · 20261116_qemu-afe；旧 QEMU 二进制探测退化 mono，运行时按能力装配）。
# 其余板不链接 esp-sr、不编译 AFE 源文件 → 构建与运行零影响（AC-103）。
set(MAIN_AFE_SRCS "")
set(MAIN_AFE_DEP "")
if(MAIN_BOARD STREQUAL "qemu")
    list(APPEND MAIN_REPL_SRCS "xiaozhi/xiaozhi_repl.cc" "digital_human/digital_human_repl.cc")
    set(MAIN_BOARD_DEP board_qemu)
endif()
if(MAIN_BOARD MATCHES "^(waveshare_amoled_175c|moe|qemu)$")
    list(APPEND MAIN_AFE_SRCS "audio/afe_audio_engine.cc" "audio/afe_engine_boot.cc")
    set(MAIN_AFE_DEP espressif__esp-sr)
endif()

idf_component_register(
    SRCS
        "main.cc"
        "application.cc"
        "app/app_manager.cc"
        "app_events.cc"
        "common/shared_download.cc"   # 共享下载 worker（四低频下载合并，省 ~52KB 片内；懒加载+20KB 统一栈）
        "state/app_states.cc"
        "state/app_state_machine.cc"
        "state/app_net_state.cc"
        "state/binding.cc"
        "ota/ota_service.cc"
        "ota/ota_report_policy.cc"   # 20261202 第二轮：维护帧载荷纯函数（host 可测）
        "ota/firmware_upgrade.cc"    # 20261202 第二轮：esp_https_ota 升级本体
        "reset/reset_service.cc"     # 20261202 第二轮：恢复出厂命令处理
        "reset/reset_report_policy.cc"
        "ota/wake_model_update.cc"  # 唤醒词模型热更新编排（20261118_wakenet-switch，wake F-7/AC-32）
        "ota/wake_sha256.cc"         # 零依赖 SHA-256（模型文件校验；NIST 向量 host UT 锁死）
        # ── 钟表（clock-theme，20261027_rebuild-clock-theme）─────────────────────
        "clock/clock_app.cc"
        "clock/clock_theme.cc"
        "clock/clock_text.cc"
        "clock/clock_timezone.cc"   # 设备时区（20261114_device-timezone T57：setenv/tzset + NVS）
        "clock/clock_config.cc"     # 表盘配置真源（20261126_clock-device-config：NVS package_id/use_24h）
        "clock/clock_updater.cc"
        # clock_default_theme.cc：内置默认主题字节数组（rodata，AC-4 / AC-18 兜底），
        # 由 xiaozhi-esp32-scripts/make_clock_assets/make_default_theme.py 生成，勿手改
        "clock/clock_default_theme.cc"
        # ── 睡眠（sleep，20261021_sleep-mode）────────────────────────────────────
        # sleep_fx.c 为表盘动画引擎：原样移植自参考工程 moe-cat-xd/sleep_fx.c（2186 行），
        # 纯 C、整数运算、零 IDF 依赖，故 host 可直接编译单测（渲染确定性锁）。
        # 其余模块（sleep_app / sleep_dial / sleep_themes / sleep_config / sleep_sched /
        # sleep_audio / sleep_console）随后续任务落地后在此登记。
        "sleep/sleep_fx.c"
        "sleep/sleep_command.cc"
        "sleep/sleep_config.cc"
        "sleep/sleep_themes.cc"
        "sleep/sleep_dial.cc"
        "sleep/sleep_app.cc"
        "sleep/sleep_audio.cc"   # 独立睡眠音频管线（T-13/T-19，20261030 批次）
        "sleep/sleep_theme_download.cc"  # 主题资源运行期下载 + 双槽翻槽（T-22，20261101 批次）
        "sleep/sleep_theme_pack.cc"      # 主题包容器（SLTP v1）解析与校验（T-3，20261103 批次）
        "sleep/sleep_scene_def.cc"       # 包内场景定义（scene.json）解析 → 动态场景（T-5，20261103 批次）
        "emote/emote_view.cc"
        # ── 数字人（V20：通用部件树引擎 rig；V20.5 落屏走框架 DisplayDevice 原语）──
        # rig/ 为渲染内核（纯 C、板级无关，host 可单测）；其余为主题运维与封装。
        # 旧参数化引擎（expression_* / emotion_* / eye_* / mouth_* / blink_* / special_* 等）
        # 已随 V20 整体删除（specs/digital-human design §18.9）；自建显示后端
        # （dh_display.c / dh_display_qemu.cc / gc9b72_t210b10.c）已随 V20.5 删除
        # （REQ-25：数字人输出统一走框架 DisplayDevice 既有原语，design §19）。
        "digital_human/diagnostics.c"
        "digital_human/dh_expr_resolver.c"  # REPL 表情名按当前主题动态解析（AC-111，host 可测纯逻辑）
        "digital_human/dh_theme_state_report.c"  # 当前主题 WS 上行上报（AC-107/110，host 可测纯逻辑）
        "digital_human/rig/rig_types.c"
        "digital_human/rig/rig_pack.c"
        "digital_human/rig/rig_rule.c"
        "digital_human/rig/rig_render.c"
        "digital_human/speech_vad.c"
        "digital_human/dh_listen_params.c"
        "digital_human/dh_mouth_driver.c"   # 口型驱动（延迟线内建）；此前漏登记导致链接不过
        "digital_human/dh_voice_gate.c"     # 下行 talk 边沿门控（20261112_dh-lipsync-active，host 可测纯逻辑）
        "digital_human/touch_events.c"
        "digital_human/theme_loader.c"
        "digital_human/digital_human.cc"
        "digital_human/theme_updater.cc"
        "xiaozhi/xiaozhi_protocol.cc"
        "xiaozhi/xiaozhi_app.cc"
        "xiaozhi/offline_prompt_asset.cc"  # 离线提示音 assets ogg 资产访问（20261201_offline-prompt-asset-ogg，AC-201）
        # ── 音乐播放（music-playback，20261111_music-wakeup）────────────────────
        # 聊天态音乐播放应用与独立音频汇（T-7）：信令订阅（music_playback）+ 二级态
        # 进入/退出事件投递 + route-3 帧入队 + 输出门控（预缓冲后开输出 / 过渡期丢弃）。
        # 与睡眠音乐管线（sleep/sleep_audio.cc，route-2）结构同构、代码独立、路由互不命中。
        "music_playback/music_playback_app.cc"
        "music_playback/music_audio_sink.cc"
        "xiaozhi/interaction_memory.cc"   # 交互记忆存储读写（20261110_record-interaction-memory，纯逻辑在 include/interaction_memory.h）
        "xiaozhi/device_report_policy.cc"   # 设备事实上报节流/去重纯逻辑（moecat-home T22，host 可测）
        "sound_volume/sound_volume.cc"   # 声音大小纯逻辑（20261106_split-device-settings，零 ESP 依赖，host 可测）
        "ai_language/ai_language.cc"     # 聊天输出语言纯逻辑（20261121_ai-settings-relocate，零 ESP 依赖，host 可测）
        "screen_brightness/screen_brightness.cc"   # 屏幕亮度状态与纯逻辑（20261106_split-device-settings）
        "screen_brightness/screen_brightness_feature.cc"   # 屏幕亮度主应用功能（20261108 纠正分层：自管 MCP 工具 + 硬件生效）
        "ambient_light/ambient_light.cc"           # 氛围灯状态与整组写入模板（20261106_split-device-settings）
        "ambient_light/ambient_light_light.cc"     # 氛围灯共存仲裁（批 B3：WS2812 下发单点，零 ESP 依赖 host 可测）
        # ── 闹钟执行（moecat-remind F-7，20261102_moecat-remind 第 4 轮扩范围）──────────
        # 四 MCP 工具（self.alarm.add/update/delete/sync，user_only）+ littlefs 本地副本 +
        # NVS 元数据 + 墙钟校正与 repeat 本地推算 + kAlarmRinging 响铃（判据在 alarm/include/
        # 零依赖内核 alarm_core.h / alarm_ring.h，host 测试 test/alarm/ 共用同一份）。
        "alarm/alarm_app.cc"
        "alarm/alarm_store.cc"
        # 第 5 轮扩（F-7 三种提醒执行）：自定义提醒 self.reminder.* 四工具 + /reminder/ 副本
        # + 间隔网格排程 + 到点播报（在线 SendUserText / 离线铃声+表情+屏显文字）+
        #（判据为 header-only 零依赖内核：alarm/include/reminder_core.h / pomodoro_core.h，
        #   与 host 测试 test/alarm/ 共用同一份代码——阶段状态机判据内联于 pomodoro_core.h）
        "alarm/reminder_app.cc"
        "alarm/reminder_store.cc"
        "alarm/pomodoro_app.cc"
        "alarm/pomodoro_store.cc"
        ${MAIN_REPL_SRCS}
        ${MAIN_AFE_SRCS}
    INCLUDE_DIRS "include" "state/include" "app/include" "common/include" "ota/include" "reset/include" "clock/include" "emote/include" "xiaozhi/include" "digital_human/include" "sleep/include" "music_playback/include" "sound_volume/include" "screen_brightness/include" "ambient_light/include" "alarm/include" "audio/include" "ai_language/include"
    # WebSocket/TCP 传输栈已上提到 framework（framework REQUIRES esp-ml307，REQ-9 websocket2）；
    # OTA 响应（websocket.url/token）解析改用 IDF 组件管理器的 espressif/cjson 组件（组件名 cjson，偏差②）。
    # esp_http_server 随配网服务上提 framework（REQ-47），本组件不再直接依赖。
    # board_qemu（MAIN_BOARD_DEP，仅 BOARD=qemu）：main → board_<x> 方向合规（REQ-6）——
    #   各应用经 board_qemu::ReplExtension 注册 REPL 命令（say / human …）。非 qemu 板无 REPL
    #   业务命令，故不链接（specs/board-moe REQ-10），否则 CreateBoard() 多重定义。
    REQUIRES framework ${MAIN_BOARD_DEP} cjson esp_https_ota bootloader_support espressif__esp_new_jpeg esp_rom
              esp_driver_gpio esp_driver_spi esp_hw_support heap esp_psram esp_system spi_flash
              wake_word  # 单槽覆盖设计：WakeModelUpdate 引 kWakeActiveSlotName 常量（2026-11-22）
              ${MAIN_AFE_DEP}
    # OTA 服务取真实固件版本（esp_app_get_description，specs/ota REQ-2）需 esp_app_format 头。
    # esp_timer：各应用节拍定时器（小智空闲超时 / 睡眠倒计时 / 表情交还）。
    # esp_netif：网络链路 IP 查询与 SNTP 校时（校时随后续钟表重建接入）。
    # 音频 OPUS 编解码（D19/REQ-28）：esp_audio_codec 提供 esp_opus_enc/dec。
    # 数字人（V20.5，REQ-25）：落屏走框架 DisplayDevice 既有原语（板级实现随板），
    #   esp_hw_support/heap/esp_psram/esp_system/spi_flash 供引擎内存与底层访问。
    PRIV_REQUIRES esp_app_format esp_timer esp_netif esp_audio_codec
    # 数字人二进制资源（表情精灵 / 嘴型 / 中性帧）：V15 起不再内嵌（REQ-12）——主题包
    # 改由 assets 分区 /assets/xiaozhi/<slot>/emote.bin 唯一承载（双槽 + NVS 活动槽），
    # 经 theme_loader.c 的 theme_load_file 零拷贝加载（design §15）。
)
# V20：旧引擎（expression_master / mouth_runtime / special_expression）遗留的 --wrap 符号已随
# 旧引擎一并删除，此处不再有链接包装（design §18.9）。

# XIAOZHI_BOARD_QEMU_REPL：选中 qemu 板且带 REPL（specs/board-moe REQ-10）——替换原先直接用
# CONFIG_BOARD_QEMU_CONSOLE_REPL 守卫：后者是 board_qemu 的 Kconfig 符号，切板后其 Kconfig
# 不再加载、旧值却残留在 sdkconfig 里，无法据其判断「当前是否真在用 qemu 板」。
if(MAIN_BOARD STREQUAL "qemu")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XIAOZHI_BOARD_QEMU_REPL)
endif()

# XIAOZHI_AEC_CAPABLE：上行抑制门控的 AEC 能力开关（F-18 + 在途 LLM 打断新需求 + F-9 qemu 扩板）。
# waveshare 板（硬件参考通道）/ moe 板（软件参考回环）/ qemu 板（QEMU 侧参考旁路，
# F-9 · 20261116_qemu-afe）均具备 AEC 参考信号，可做回声消除，播放期仍持续上行
# （全双工 barge-in）。qemu 板能力为运行时协商（旧 QEMU 二进制无 ref_en ⇒ codec 探测
# 退化 mono 半双工，采集通道数与 barge-in 资格按 input_reference()/input_channels()
# 运行时取值，见 xiaozhi_app.cc AudioInputTask）。
# 【临时关断】qemu 板暂不启用 AFE/AEC（2026-11-22 用户裁定：临时验证用，暂时保持关闭）。
# 背景：esp-sr/esp-dsp 的 SIMD/FFT 指令在 ASan/O0 的 TCG 下逐条仿真，是 QEMU 卡顿主要根因；
# 20261122 实测摘出后 TTS 链路恢复流畅（句间 60~150ms，原为秒级卡顿）。代价：qemu 板退化
# mono 半双工（播放期暂停上行，barge-in 不可用），真机 moe 板不受影响。
# 后续若恢复 qemu 板全双工 barge-in：把 qemu 加回下列列表，并走 SPEC 回流登记 F-9 变更。
if(MAIN_BOARD MATCHES "^(waveshare_amoled_175c|moe)$")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE XIAOZHI_AEC_CAPABLE)
endif()

# 迁移自 PAOPAO（基于 IDF 5.5.4）的 C 文件在 IDF 6 下会触发若干 -Werror（如
# missing-field-initializers）。仅对数字人目录的源文件放宽 -Werror，保留其余 main
# 代码的编译严格性。同时用 -O2（对齐 PAOPAO 原 special_expression 的优化级别）压缩
# 代码体积，避免嵌入大量表情资源后超出 ota 分区。
file(GLOB _dh_c ${CMAKE_CURRENT_LIST_DIR}/digital_human/*.c
                 ${CMAKE_CURRENT_LIST_DIR}/digital_human/rig/*.c)
set_source_files_properties(${_dh_c} PROPERTIES COMPILE_OPTIONS "-Wno-error;-O2")

# 睡眠动画引擎 sleep_fx.c 同样迁自参考工程（IDF 5.5.4 时期），在 IDF 6 下会触发
# 若干 -Werror（如 missing-field-initializers）：与数字人 .c 同处理，仅对该目录放宽
# -Werror，保留 main 其余代码的编译严格性（引擎须保持纯 C 整数运算、零 IDF 依赖，
# 以便 host 单测直接编译）。
file(GLOB _sleep_c ${CMAKE_CURRENT_LIST_DIR}/sleep/*.c)
set_source_files_properties(${_sleep_c} PROPERTIES COMPILE_OPTIONS "-Wno-error")
