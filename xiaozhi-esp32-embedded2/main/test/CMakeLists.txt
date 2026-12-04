# main/test — 数字人渲染 + 睡眠链路 + 钟表（clock-theme） QEMU 目标端 UT
# （specs/digital-human design §19.5 / T-IR6；clock-theme 为 20261028 收敛轮新增）。
#
# 与 board_qemu/test/display_flush 同栈：idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main 编译 →
# Espressif fork QEMU 启动固件 → Unity 断言经串口输出 → 退出码判定。不需要真机、不需要图形窗口。
#
# 覆盖 host 测不到的真实链路：
#   · 数字人「渲染 vs 预览参考帧 + 送显链路」（golden 分区比对，见 test_dh_render_preview_qemu.cc 头注释）；
#   · 睡眠表盘资源加载/降级/并发（littlefs 真实链路）；
#   · 钟表：内置默认主题（固件 rodata）装载 + 真实 ESP32 JPEG 解码（输出缓冲须 16 字节对齐，DEV-10）
#     + 动态层解析 + 解码后 PSRAM 堆完整 —— host 单测测不到、此前只能手跑 QEMU 验证的真实路径。
#
# 判据与阈值沿用 host 侧对应单测（同口径、同依据）。
#
# 跑法：
#   · 全量（数字人渲染 / 睡眠 / 钟表）：test/boot/run_dh_render_ut.sh
#   · 仅判时钟用例（同一全量固件）：test/boot/run_clock_ut.sh
idf_component_register(
    SRCS
        "test_dh_render_preview_qemu.cc"
        "test_clock_qemu.cc"               # 钟表（clock-theme）真实 QEMU 集成测试：测试函数本体
        "test_sleep_transition_qemu.cc"   # SleepMode 迁移崩溃负向对照 UT（测试函数）
        "test_sleep_dial_qemu.cc"         # 睡眠表盘链路回归 UT（测试函数）
        "test_maintenance_command_it.cc"  # 20261202 第二轮：维护命令帧契约 IT（ota / reset）
        "../ota/ota_report_policy.cc"     # 帧载荷纯函数（生产同源）
        "../reset/reset_report_policy.cc"
        # AiChatting→SleepMode 迁移回归（2026-10-24 Double Exception 崩溃）：熄屏态强制交还
        # + 迁移并发下渲染停止 / 堆完整性。见该文件的头注释（为何像素比对 UT 测不到）。
        # 睡眠表盘资源加载/降级/并发回归（2026-10-25 移动端睡眠播放 littlefs 重启）：
        # SleepApp::Start → SleepDial::Show → ReadAsset → FileBackend/littlefs 真实链路。
        # 引擎内核与主题加载：与生产同一份源码（不复制、不 mock）。
        "../digital_human/rig/rig_types.c"
        "../digital_human/rig/rig_pack.c"
        "../digital_human/rig/rig_rule.c"
        "../digital_human/rig/rig_render.c"
        "../digital_human/theme_loader.c"
        # 数字人封装（digital_human.cc）：把生产同款 dhuman_render_task 链入本 UT，配合
        # BUILD_TESTS 下 digital_human.h 的 StartForTest seam，使崩溃复盘 UT 能真正跑起渲染
        # 任务（此前因完整 app.Init() 在裸 QEMU 挂死而无法复现）。其 -Werror 放宽与其余 main
        # 源同口径（main/CMakeLists 已对 digital_human/ 统一放宽）。
        "../digital_human/digital_human.cc"
        # 睡眠模块（sleep T-7/T-9）：SleepDial 资源加载 + SleepApp 编排，与生产同源
        "../sleep/sleep_fx.c"
        "../sleep/sleep_command.cc"
        "../sleep/sleep_config.cc"
        "../sleep/sleep_dial.cc"
        "../sleep/sleep_themes.cc"
        "../sleep/sleep_app.cc"
        "../sleep/sleep_audio.cc"       # 独立睡眠音频管线（T-13/T-19，20261030 批次）
        # 钟表（clock-theme 20261027_rebuild-clock-theme / 20261028 收敛轮）：随 application.h 传递包含进入；
        # 与生产同一份源码（不复制、不 mock）。clock_default_theme.cc 提供内置默认主题字节数组（rodata）。
        "../clock/clock_app.cc"
        "../clock/clock_theme.cc"
        "../clock/clock_text.cc"
        "../clock/clock_updater.cc"
        "../clock/clock_default_theme.cc"   # 内置默认主题字节数组（rodata，提供 kDefaultThemeBytes）
        "../clock/clock_timezone.cc"        # 设备时区（20261114_device-timezone T58：IT-16③段真实 NVS/setenv 链路）
        "test_timezone_it_qemu.cc"          # IT-16③段测试体（AC-30/31/33 + 钟面重渲像素证据）
        # ── IT-9 AlarmFirmwareIT（moecat-remind F-7 / T21）：真实生产 alarm 域 + C 测试体 ──
        # 测试体落 test/alarm/test_alarm_firmware_it.c（.c，cJSON 断言）；生产 C++ 对象经
        # test_alarm_it_shim.cc 桥接入（不桩任何生产逻辑，sim 只替换服务端网络层）。
        "../../test/alarm/test_alarm_firmware_it.c"
        "test_alarm_it_shim.cc"
        "../alarm/alarm_app.cc"
        "../alarm/alarm_store.cc"
        # ── IT-10/IT-11（moecat-remind 第 5 轮）：自定义提醒 + 番茄钟真实生产域 ──
        # 测试体 test/alarm/test_{reminder,pomodoro}_firmware_it.c（.c，cJSON 断言）；桥在
        # test_alarm_it_shim.cc 内扩展（ReminderApp/PomodoroApp 真实实例化 + 唯一替身：
        # 会话网络层 SendUserText / 呈现转发 PushServerEmotion 的 app::App 最小派生桩，
        # application.h 已将两方法改 virtual；屏显走共享真实 QemuDisplayDevice）。
        "../../test/alarm/test_reminder_firmware_it.c"
        "../../test/alarm/test_pomodoro_firmware_it.c"
        "../alarm/reminder_app.cc"
        "../alarm/reminder_store.cc"
        "../alarm/pomodoro_app.cc"
        "../alarm/pomodoro_store.cc"
    INCLUDE_DIRS
        "."
        "../state/include"            # app_states.h（app::kSleepMode 等二级态枚举）
        "../digital_human"            # rig/ 子目录头以 rig/xxx.h 引用；theme_loader.h 在此
        "../digital_human/include"    # dh_stage_layout.h 等纯逻辑声明头
        "../sleep/include"            # sleep_app.h / sleep_dial.h / sleep_command.h 等
        "../app/include"              # app_manager.h / app_interface.h
        "../include"                  # application.h / app_events.h（sleep_app.cc 引用）
        "../ota/include"              # ota_service.h（application.h 传递包含）
        "../reset/include"            # reset_report_policy.h
        "../clock/include"            # clock_app.h（application.h 传递包含）
        "../alarm/include"            # alarm_app.h / alarm_store.h（IT-9 桥与测试体）
        "../emote/include"            # emote_view.h（application.h 传递包含）
        "../xiaozhi/include"          # xiaozhi_app.h（application.h 传递包含）
        "../music_playback/include"   # music_playback_app.h（application.h 传递包含，IT-10/11 在线桩）
    REQUIRES
        unity
        board_qemu                    # 真实 QEMU 显示/存储设备（main → board 方向合规）
        framework                     # storage 门面（littlefs 挂载 /assets）
        cjson                         # theme_loader / rig_pack 解析
        esp_rom                       # ROM miniz：解压嵌入的 golden 包
        heap                          # heap_caps_malloc / heap_caps_aligned_alloc(PSRAM)
        log
        esp_timer                     # SleepApp 节拍定时器（esp_timer_create/start）
        espressif__esp_new_jpeg       # SleepDial::DecodeScene / ClockTheme::DecodeBackground（esp_new_jpeg 解码）
        espressif__esp_audio_codec    # SleepAudioSink 的 Opus 解码 + T7 测试现场编码静音帧（REQ esp_audio_codec）
        main                          # test 编译 sleep_app.cc 等需 main 组件符号（IDF v6 要求显式 REQUIRES）
        # 注：digital_human 不是独立组件，而是 main/digital_human/ 子目录，由 main/CMakeLists.txt 编入
        # main 组件；其源码经相对路径 ../digital_human/... 直接加入本测试组件编译，无需（也不能）REQUIRES。
    EMBED_FILES
        "../../test/digital_human/data/preview_golden.bin"
)

# -DBUILD_TESTS=1 只是 CMake 变量、不是编译宏：digital_human.h 的测试 seam（StartForTest /
# PresentFrameCountForTest）以 #ifdef BUILD_TESTS 守卫，须在此显式定义为编译宏才能在测试 TU 生效
# （生产 main 组件不受影响，其内 digital_human.cc 不含 seam）。
target_compile_definitions(${COMPONENT_LIB} PRIVATE BUILD_TESTS=1)
