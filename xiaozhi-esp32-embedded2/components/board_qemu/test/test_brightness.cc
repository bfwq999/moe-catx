// test_brightness.cc — QEMU 屏幕亮度百分比背光 UT（screen-brightness · AC-5c，idf.py ut / QEMU 目标）。
//
// 在 QEMU 目标**真实运行** board_qemu::QemuDisplayDevice，断言亮度「真调仿真路径」（AC-5 升级条件：
// 板级提供百分比背光接口并经组件级 QEMU 集成断言验证）：
//   ① QEMU 亮度为「虚拟板像素增益仿真」而非真实硬件变化 ⇒ BrightnessIsReal() == false；
//   ② 默认（未设置）亮度增益为全亮 1.0；
//   ③ 百分比→增益映射：0→0.0、100→1.0、50→0.5、15→0.15，且越界夹紧（150→1.0、-10→0.0）；
//   ④ SetBrightness 须触发一次整屏送显（仿真路径真实被调用、非静默丢弃）。
//
// 不连服务、不碰 framework::App / 传输层：仅构造 QemuDisplayDevice 并操作其背光接口，天然满足
// 集成断言的「真实执行设备侧状态 + 真调硬件/仿真路径」纪律（工程断言原则：以行为结果为通过证据）。
//
// 跑法（fork QEMU，见 test/boot/run_display_ut.sh）：
//   idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=board_qemu -B build_ut build
//   cd build_ut && python -m esptool ... merge-bin ... @flash_args
//   /home/leiyf/esp/qemu/build/qemu-system-xtensa -M esp32s3 ... -serial file:<log>
//   判定串口 Unity "N Tests 0 Failures 0 Ignored"。
#include "unity.h"
#include "qemu_devices.h"

using board_qemu::QemuDisplayDevice;

namespace {
// 本 UT 自有显示实例（与 display_flush UT 的 g_disp 隔离，避免跨 TU 引用匿名命名空间全局）；
// 面板 Init 一次性完成，生命周期跨用例；ESP-IDF UT 每个用例后由框架复位整机。
QemuDisplayDevice* g_bright_disp = nullptr;

void ensure_bright_disp(void) {
    if (g_bright_disp == nullptr) {
        g_bright_disp = new QemuDisplayDevice();
        TEST_ASSERT_EQUAL_INT(ESP_OK, g_bright_disp->Init());
        // QEMU 虚拟面板就绪：尺寸取自 config.h（466×466），亮度仿真路径才可被断言。
        TEST_ASSERT_EQUAL_INT(466, g_bright_disp->Width());
        TEST_ASSERT_EQUAL_INT(466, g_bright_disp->Height());
        TEST_ASSERT_TRUE(g_bright_disp->usable());
    }
}
}  // namespace

// ① QEMU 亮度为像素增益仿真（无真实背光硬件），须诚实标注 BrightnessIsReal() == false。
extern "C" void AC_5c_qemu_brightness_is_simulation(void) {
    ensure_bright_disp();
    TEST_ASSERT_FALSE(g_bright_disp->BrightnessIsReal());
}

// ② 默认（未调用 SetBrightness）亮度增益为全亮 1.0。
extern "C" void AC_5c_qemu_brightness_default_full(void) {
    ensure_bright_disp();
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, g_bright_disp->brightness_factor());
}

// ③ 百分比→增益映射，且越界夹紧（percent 已由 screen_brightness 模块夹紧至 [0,100]，
//    此处验证 QEMU 设备侧对 [0,100] 内外的增益换算与边界行为）。
extern "C" void AC_5c_qemu_brightness_factor_mapping(void) {
    ensure_bright_disp();
    g_bright_disp->SetBrightness(0);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, g_bright_disp->brightness_factor());
    g_bright_disp->SetBrightness(100);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, g_bright_disp->brightness_factor());
    g_bright_disp->SetBrightness(50);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, g_bright_disp->brightness_factor());
    g_bright_disp->SetBrightness(15);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.15f, g_bright_disp->brightness_factor());
    // 超上限：夹紧为全亮（增益 1.0，不溢出）。
    g_bright_disp->SetBrightness(150);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, g_bright_disp->brightness_factor());
    // 超下限：夹紧为全暗（增益 0.0）。
    g_bright_disp->SetBrightness(-10);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, g_bright_disp->brightness_factor());
}

// ④ SetBrightness 须触发一次整屏送显（仿真路径真实被调用）：亮度变化不是静默丢弃，
//    立即 TriggerFlush 整屏（开区间端点 = 面板宽高），故 last_flush 记录为全屏矩形。
extern "C" void AC_5c_qemu_brightness_triggers_full_flush(void) {
    ensure_bright_disp();
    g_bright_disp->SetBrightness(40);
    TEST_ASSERT_EQUAL_INT(0, g_bright_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(0, g_bright_disp->last_flush_y1());
    TEST_ASSERT_EQUAL_INT(g_bright_disp->Width(), g_bright_disp->last_flush_x2());
    TEST_ASSERT_EQUAL_INT(g_bright_disp->Height(), g_bright_disp->last_flush_y2());
}

// 入口转发：由 display_flush UT 的 app_main 调用（组件级 UT 单一 app_main 约束，AGENTS L1-QEMU）。
extern "C" void board_qemu_run_brightness_tests(void) {
    RUN_TEST(AC_5c_qemu_brightness_is_simulation);
    RUN_TEST(AC_5c_qemu_brightness_default_full);
    RUN_TEST(AC_5c_qemu_brightness_factor_mapping);
    RUN_TEST(AC_5c_qemu_brightness_triggers_full_flush);
}
