// test_display_flush.cc — QEMU 显示设备送显优化 UT（design §19.4，idf.py ut / QEMU 目标）。
//
// 在 QEMU 目标真实运行 board_qemu::QemuDisplayDevice，断言：
//   ① FlushFrameRect 只记录/推送**舞台子矩形**（数字人每帧 360² 居中矩形 = 53,53,413,413）
//      —— 送显数据量较整面板 466² 降约 40% 的板级落点（plan/checklist DEC-13）；
//   ② FlushFrame 仍推**整屏**（0,0,466,466）—— 其它场景 / 未覆写子矩形语义不变；
//   ③ 送显源语义（花屏回归锁）：子矩形送显的源必须是**紧凑矩形**，整屏才零拷贝直推 fb。
//
// 不死等：FlushFrameRect→TriggerFlush 同步记录子矩形即返回；面板 draw_bitmap 的 busy-wait
// 在独立送显任务（core1），不阻塞本 UT 主任务。故无需真机、无需图形窗口即可判定。
#include "unity.h"
#include "qemu_devices.h"

using board_qemu::QemuDisplayDevice;

namespace {
// 全局单实例：面板 Init 一次性完成；送显任务生命周期跨用例，故不反复 new/del（del 会与
// 仍在 busy-wait 的送显任务竞争 this）。ESP-IDF UT 每个用例后由框架复位整机。
QemuDisplayDevice* g_disp = nullptr;

void ensure_disp(void) {
    if (g_disp == nullptr) {
        g_disp = new QemuDisplayDevice();
        TEST_ASSERT_EQUAL_INT(ESP_OK, g_disp->Init());
        // QEMU 虚拟面板就绪：尺寸取自 config.h（466×466）。
        TEST_ASSERT_EQUAL_INT(466, g_disp->Width());
        TEST_ASSERT_EQUAL_INT(466, g_disp->Height());
        TEST_ASSERT_TRUE(g_disp->usable());
    }
}
}  // namespace

extern "C" void setUp(void) { ensure_disp(); }
extern "C" void tearDown(void) {}

// ① FlushFrameRect 记录舞台子矩形（数字人每帧：dh_stage_rect(466,466,360,360)→53,53；+360→413）。
extern "C" void flush_frame_rect_records_stage_subrect(void) {
    g_disp->FlushFrameRect(53, 53, 413, 413);
    TEST_ASSERT_EQUAL_INT(53, g_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(53, g_disp->last_flush_y1());
    TEST_ASSERT_EQUAL_INT(413, g_disp->last_flush_x2());
    TEST_ASSERT_EQUAL_INT(413, g_disp->last_flush_y2());
}

// ① 子矩形宽高即舞台 360：送显数据量 = 360²，较整面板 466² 降约 40%（优化生效的量化落点）。
extern "C" void stage_subrect_is_360(void) {
    g_disp->FlushFrameRect(53, 53, 413, 413);
    TEST_ASSERT_EQUAL_INT(360, g_disp->last_flush_x2() - g_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(360, g_disp->last_flush_y2() - g_disp->last_flush_y1());
}

// ② FlushFrame 仍整屏（其它场景 / 未覆写子矩形语义不变）。
extern "C" void flush_frame_is_fullscreen(void) {
    g_disp->FlushFrame();
    TEST_ASSERT_EQUAL_INT(0, g_disp->last_flush_x1());
    TEST_ASSERT_EQUAL_INT(0, g_disp->last_flush_y1());
    TEST_ASSERT_EQUAL_INT(466, g_disp->last_flush_x2());
    TEST_ASSERT_EQUAL_INT(466, g_disp->last_flush_y2());
}

// ③ 送显源语义（**花屏回归锁**，2026-10-23）：子矩形送显的源必须指向**帧缓冲内对应子区域**
//    （线性 stride = 面板宽）。旧实现曾把该指针直接交给 QEMU 且 QEMU 按「矩形宽」读源 → 每行
//    错位 (面板宽-矩形宽) 并逐行累积 → 花屏。修复在两端：guest 侧源指向 fb_ 子区域偏移，QEMU
//    侧 rgb_update 现按面板 stride 读源、且源地址空间覆盖整个 guest 物理内存。本 UT 验证 guest
//    侧源偏移正确（QEMU 侧 stride 修复由 QEMU 二进制保证）。
extern "C" void flush_source_points_to_fb_subrect(void) {
    // 先在面板帧缓冲里写入可辨识的行标记：第 y 行、第 53 列像素 = 0x1000 + y。
    uint32_t* fb = static_cast<uint32_t*>(g_disp->GetFramebuffer());
    TEST_ASSERT_NOT_NULL(fb);
    if (fb == nullptr) return;
    for (int y = 0; y < 466; ++y) fb[y * 466 + 53] = 0x1000u + static_cast<uint32_t>(y);

    g_disp->FlushFrameRect(53, 53, 413, 413);
    const uint32_t* src = static_cast<const uint32_t*>(g_disp->last_flush_src());
    TEST_ASSERT_NOT_NULL(src);
    if (src == nullptr) return;
    // ① 子矩形源有偏移（不等于帧缓冲首址）
    TEST_ASSERT_TRUE_MESSAGE(src != fb, "子矩形送显源不应等于帧缓冲首址");
    // ② 精确等于 fb_ + (53*466+53)，即舞台子矩形在帧缓冲内的线性偏移
    TEST_ASSERT_EQUAL_PTR(fb + 53 * 466 + 53, src);
    // ③ 偏移处像素值正确：第 1 行首 = (53,53)，第 2 行首 = 偏移 + 面板宽（同源内存，验证偏移无误）
    TEST_ASSERT_EQUAL_UINT32(fb[53 * 466 + 53], src[0]);
    TEST_ASSERT_EQUAL_UINT32(fb[54 * 466 + 53], src[466]);
}

// ④ 整屏送显零拷贝：源即面板帧缓冲首址（整屏时 width == 面板宽，fb_ 天然紧凑）。
extern "C" void fullscreen_source_is_framebuffer(void) {
    g_disp->FlushFrame();
    const uint32_t* src = static_cast<const uint32_t*>(g_disp->last_flush_src());
    TEST_ASSERT_EQUAL_PTR(g_disp->GetFramebuffer(), src);
}

// 音频设备能力 UT 入口（AC-11，定义于 test_codec.cc；同组件单一 UT 可执行共享此入口）。
extern "C" void board_qemu_run_codec_tests(void);
// 屏幕亮度 UT 入口（AC-5c，定义于 test_brightness.cc）。
extern "C" void board_qemu_run_brightness_tests(void);
// 本地唤醒 UT 入口（AC-16/AC-21，定义于 test_wake.cc）。
extern "C" void run_wake_tests(void);

extern "C" void app_main(void) {
    UNITY_BEGIN();
    RUN_TEST(flush_frame_rect_records_stage_subrect);
    RUN_TEST(stage_subrect_is_360);
    RUN_TEST(flush_frame_is_fullscreen);
    RUN_TEST(flush_source_points_to_fb_subrect);
    RUN_TEST(fullscreen_source_is_framebuffer);
    board_qemu_run_codec_tests();  // AC-11：QEMU 音频设备能力 UT（F-8）
    board_qemu_run_brightness_tests();  // AC-5c：QEMU 屏幕亮度百分比背光 UT
    run_wake_tests();  // AC-16/AC-21：QEMU 本地唤醒真检测 UT（F-10）
    UNITY_END();
}
