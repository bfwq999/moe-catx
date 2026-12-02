/* test_display_flush_rect.cc — 框架 DisplayDevice::FlushFrameRect 默认退化契约 host 单测
 * （design §19.4 渲染性能与送显优化，2026-10-21；配套 digital-human 组件 plan 层，属设计变更）。
 *
 * 守护本次新增框架原语的两条关键契约（plan/checklist.md DEC-13）：
 *   ① 默认 FlushFrameRect 退化为整屏 FlushFrame（未覆写子矩形能力的板行为不变）；
 *   ② 板级可覆写 FlushFrameRect 为真·子矩形、且不再走整屏退化（QEMU 板即如此，见 qemu_display.cc）。
 * 另桥接 dh_stage_rect：验证「数字人每帧传居中舞台矩形 (rx,ry,rx+360,ry+360)」的参数约定。
 *
 * 说明：框架 DisplayDevice 头依赖 esp_err/event_*，本测试以 stubs/ 下最小 ESP 桩隔离，
 * 只编译 display.h 的纯虚 + 默认内联实现，不链接任何 ESP / 框架实现、也不链接 rig/cJSON。
 * PresentFrame 的编排（need_clear_ 首帧清底、Clear/BlitStrip/FlushFrameRect 时序）绑 rig 与 ESP，
 * 不在此 host 层，归 QEMU 集成验证（plan/quickstart.md §4）。
 */
#include "unity.h"
#include "device/display.h"      // framework::DisplayDevice（经 stubs/ 隔离 ESP 依赖后 host 可编译）
#include "dh_stage_layout.h"     // 舞台居中矩形纯函数（详测见 test_dh_stage_layout.cc，此处桥接参数约定）

using framework::DisplayDevice;

// 最小 fake：只实现 Device 纯虚 + 覆写 Refresh 计数，其余全用基类默认实现。
class MinimalDisplay : public DisplayDevice {
public:
    int refresh_calls = 0;
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    void Refresh() override { ++refresh_calls; }
};

// 覆写 FlushFrame 的 fake：记录整帧送显次数、且不再下探 Refresh，
// 用于隔离观测「默认 FlushFrameRect → FlushFrame」这一跳。
class FlushRecordingDisplay : public DisplayDevice {
public:
    int flush_frame_calls = 0;
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    void FlushFrame() override { ++flush_frame_calls; }
};

// 覆写 FlushFrameRect 的 fake（模拟 QEMU 板真·子矩形）：记录矩形参数，且不走整屏退化。
class SubRectDisplay : public DisplayDevice {
public:
    int flush_frame_calls = 0;   // 观测是否误走整屏退化（覆写后应为 0）
    bool rect_called = false;
    int rx1 = 0, ry1 = 0, rx2 = 0, ry2 = 0;
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    void FlushFrame() override { ++flush_frame_calls; }
    void FlushFrameRect(int x1, int y1, int x2, int y2) override {
        rect_called = true;
        rx1 = x1; ry1 = y1; rx2 = x2; ry2 = y2;
    }
};

void setUp(void) {}
void tearDown(void) {}

/* ① 默认 FlushFrameRect 退化为整屏 FlushFrame → 再到 Refresh（未覆写板行为不变的完整链路）。 */
void default_flush_frame_rect_falls_back_to_refresh(void) {
    MinimalDisplay d;
    d.FlushFrameRect(53, 53, 413, 413);
    TEST_ASSERT_EQUAL_INT(1, d.refresh_calls);
}

/* ① 隔离观测：默认 FlushFrameRect 只触发一次 FlushFrame（退化整屏），不收窄、不多次。 */
void default_flush_frame_rect_calls_flush_frame_once(void) {
    FlushRecordingDisplay d;
    d.FlushFrameRect(0, 0, 466, 466);
    TEST_ASSERT_EQUAL_INT(1, d.flush_frame_calls);
}

/* ② 板级覆写 FlushFrameRect 为真·子矩形：记录参数、且不再走整屏 FlushFrame 退化。 */
void overridden_rect_skips_full_flush(void) {
    SubRectDisplay d;
    d.FlushFrameRect(53, 53, 413, 413);
    TEST_ASSERT_TRUE(d.rect_called);
    TEST_ASSERT_EQUAL_INT(0, d.flush_frame_calls);
    TEST_ASSERT_EQUAL_INT(53, d.rx1);
    TEST_ASSERT_EQUAL_INT(53, d.ry1);
    TEST_ASSERT_EQUAL_INT(413, d.rx2);
    TEST_ASSERT_EQUAL_INT(413, d.ry2);
}

/* 参数约定桥接：数字人每帧传居中舞台矩形 = dh_stage_rect 输出 + 360（QEMU 466 面板 ⇒ 53,53,413,413）。 */
void stage_subrect_matches_centered_layout(void) {
    int rx = -1, ry = -1;
    dh_stage_rect(466, 466, 360, 360, &rx, &ry);   // (53, 53)
    SubRectDisplay d;
    d.FlushFrameRect(rx, ry, rx + 360, ry + 360);  // 复现 PresentFrame 的调用形态
    TEST_ASSERT_EQUAL_INT(53, d.rx1);
    TEST_ASSERT_EQUAL_INT(53, d.ry1);
    TEST_ASSERT_EQUAL_INT(413, d.rx2);
    TEST_ASSERT_EQUAL_INT(413, d.ry2);
}

/* 基类默认 BlitStrip / Clear 可安全调用（默认空实现，不崩、无副作用）。 */
void default_blit_and_clear_are_safe(void) {
    MinimalDisplay d;
    uint16_t px[4] = {0, 0, 0, 0};
    d.BlitStrip(0, 0, 2, 2, px);
    d.Clear();
    TEST_ASSERT_EQUAL_INT(0, d.refresh_calls);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(default_flush_frame_rect_falls_back_to_refresh);
    RUN_TEST(default_flush_frame_rect_calls_flush_frame_once);
    RUN_TEST(overridden_rect_skips_full_flush);
    RUN_TEST(stage_subrect_matches_centered_layout);
    RUN_TEST(default_blit_and_clear_are_safe);
    return UNITY_END();
}
