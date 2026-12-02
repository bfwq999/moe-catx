// test_timezone_it_qemu.cc — IT-16 ③段（设备时区设置）QEMU 目标端 UT（合入改号：master 侧 20261113_watch-prototype-align 已占 IT-15）
// （clock-theme 20261114_device-timezone T58；integration-test.md IP-10 / IT-16 ③段）。
//
// 用例（由 test_dh_render_preview_qemu.cc 的 app_main 统一 RUN_TEST）：
//   · timezone_it_ac30_apply_positive480        —— AC-30：Apply(+480) ⇒ getenv("TZ")=="UTC-8"
//     + 固定 epoch 下 localtime_r 偏移恰 +8h + NVS 读回一致；
//   · timezone_it_ac30_apply_negative300        —— AC-30：Apply(-300) ⇒ TZ=="UTC+5"、偏移 -5h；
//   · timezone_it_ac33_out_of_range_ignored     —— AC-33：越界 ⇒ 返回 false、TZ 维持既有、NVS 不变；
//   · timezone_it_ac31_load_from_nvs_restart    —— AC-31：NVS 已写值后 LoadFromNvs 重读应用
//     （等价重启恢复路径）；无有效键 ⇒ 出厂默认 UTC-8；
//   · timezone_it_ac30_clock_face_rerender_diff —— IT-16③⑤钟面重渲：真实 ClockApp 渲染循环下
//     Apply 前后时间文本区像素差异 >0（真实 QemuDisplayDevice，屏显走真实渲染）。
//
// 为什么 host 测不到：setenv/tzset 的 ESP 端 newlib 行为、NVS 真实读写、渲染循环逐帧
// localtime_r 分解都依赖目标环境；host 只能测纯逻辑（test/clock/test_clock_timezone.cc）。
//
// 跑法：test/boot/run_timezone_it16.sh（与 run_alarm_it9.sh 同范式）。
#include "unity.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include <memory>

#include "clock_timezone.h"         // app::clock::ClockTimezoneApply / LoadFromNvs / kNvsTimezoneKey
#include "clock_app.h"              // app::clock::ClockApp
#include "application.h"            // app::App
#include "device/board.h"           // framework::Board
#include "qemu_devices.h"           // board_qemu::QemuDisplayDevice
#include "storage.h"                // framework::storage::Storage（NVS 真实读写）
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 与 test_clock_qemu.cc 同款测试板级（组件级装配，不经完整 app::App::Init 启动链）
class TzUtBoard : public framework::Board {
public:
    explicit TzUtBoard(board_qemu::QemuDisplayDevice* d) : disp_(d) {}
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    framework::DisplayDevice* GetDisplay() override { return disp_; }
private:
    board_qemu::QemuDisplayDevice* disp_ = nullptr;
};

extern "C" board_qemu::QemuDisplayDevice* dh_ut_shared_display(void);

namespace {

// 断言「固定 epoch 在当前 TZ 下分解的小时偏移」：对 UTC+8（TZ=UTC-8）epoch 分解为 8 点。
void assert_local_offset_hours(int expect_offset_hours) {
    // 固定 epoch：2026-01-01 00:00:00 UTC = 1767225600
    const time_t kEpoch = 1767225600;   // 2026-01-01T00:00:00Z
    struct tm tm_now;
    localtime_r(&kEpoch, &tm_now);
    time_t roundtrip = timegm(&tm_now);   // 把本地分解视作 UTC 再折回 = epoch + 本地偏移
    const long offset_sec = static_cast<long>(roundtrip - kEpoch);
    const long expect = static_cast<long>(expect_offset_hours) * 3600;
    TEST_ASSERT_EQUAL_INT_MESSAGE(expect, offset_sec, "localtime_r 偏移与期望时区不符");
}

void erase_timezone_nvs(void) {
    (void)framework::storage::Storage::nvs().Erase(app::clock::kNvsTimezoneKey);
}

int32_t read_timezone_nvs(void) {
    int32_t stored = -1;
    if (framework::storage::Storage::nvs().GetInt<int32_t>(app::clock::kNvsTimezoneKey, &stored) != ESP_OK) {
        return -1;
    }
    return stored;
}

}  // namespace

// ① AC-30：Apply(+480) ⇒ TZ=="UTC-8" + localtime_r 偏移 +8h + NVS 读回一致
extern "C" void timezone_it_ac30_apply_positive480(void) {
    erase_timezone_nvs();
    TEST_ASSERT_TRUE_MESSAGE(app::clock::ClockTimezoneApply(480), "Apply(+480) 应受理成功");
    const char* tz = getenv("TZ");
    TEST_ASSERT_NOT_NULL_MESSAGE(tz, "TZ 环境变量未设置");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("UTC-8", tz, "TZ 串不符（POSIX 取反语义）");
    tzset();
    assert_local_offset_hours(8);                       // UTC+8 ⇒ 偏移 +8h
    TEST_ASSERT_EQUAL_INT_MESSAGE(480, read_timezone_nvs(), "NVS 读回值与写入值不一致");
}

// ② AC-30：Apply(-300) ⇒ TZ=="UTC+5" + 偏移 -5h + NVS 读回 -300
extern "C" void timezone_it_ac30_apply_negative300(void) {
    TEST_ASSERT_TRUE_MESSAGE(app::clock::ClockTimezoneApply(-300), "Apply(-300) 应受理成功");
    const char* tz = getenv("TZ");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("UTC+5", tz, "西半球 TZ 串不符");
    tzset();
    assert_local_offset_hours(-5);
    TEST_ASSERT_EQUAL_INT_MESSAGE(-300, read_timezone_nvs(), "NVS 读回值与写入值不一致");
}

// ③ AC-33：越界 ⇒ 忽略并维持既有 TZ、NVS 不变、返回 false
extern "C" void timezone_it_ac33_out_of_range_ignored(void) {
    // 基线：当前 TZ=UTC+5、NVS=-300（由用例②建立；用例独立重跑时先恢复基线）
    TEST_ASSERT_TRUE(app::clock::ClockTimezoneApply(-300));
    erase_timezone_nvs();
    TEST_ASSERT_TRUE(app::clock::ClockTimezoneApply(-300));

    const bool applied = app::clock::ClockTimezoneApply(90000);
    TEST_ASSERT_FALSE_MESSAGE(applied, "越界 offset 应被拒绝");
    const char* tz = getenv("TZ");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("UTC+5", tz, "越界后 TZ 被意外改写（AC-33 违规）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(-300, read_timezone_nvs(), "越界后 NVS 被意外改写（AC-33 违规）");
}

// ④ AC-31：重启恢复路径——LoadFromNvs 读 NVS 应用 TZ；无有效键 ⇒ 默认 UTC-8
extern "C" void timezone_it_ac31_load_from_nvs_restart(void) {
    // 有键：NVS=-300 → LoadFromNvs 应用 UTC+5（等价重启后恢复）
    TEST_ASSERT_TRUE(app::clock::ClockTimezoneApply(-300));
    const int applied = app::clock::ClockTimezoneLoadFromNvs();
    TEST_ASSERT_EQUAL_INT_MESSAGE(-300, applied, "LoadFromNvs 未按 NVS 值应用");
    const char* tz = getenv("TZ");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("UTC+5", tz, "重启恢复路径 TZ 不符（AC-31）");

    // 无有效键：擦除后 LoadFromNvs 应用出厂默认 480 ⇒ UTC-8（CHK-3）
    erase_timezone_nvs();
    const int defaulted = app::clock::ClockTimezoneLoadFromNvs();
    TEST_ASSERT_EQUAL_INT_MESSAGE(app::clock::kTimezoneOffsetDefault, defaulted, "缺省口径非 480");
    TEST_ASSERT_EQUAL_STRING_MESSAGE("UTC-8", getenv("TZ"), "出厂默认 TZ 不符（UTC-8）");
}

// ⑤ IT-16③钟面重渲：真实渲染循环下 Apply 前后时间文本区像素差异 >0
extern "C" void timezone_it_ac30_clock_face_rerender_diff(void) {
    board_qemu::QemuDisplayDevice* disp = dh_ut_shared_display();
    TEST_ASSERT_NOT_NULL_MESSAGE(disp, "共享显示设备未就绪");
    TEST_ASSERT_TRUE_MESSAGE(disp->usable(), "显示设备未就绪");

    // 建立时区基线 UTC-8 并启动真实渲染（复用 test_clock_qemu.cc 装配口径）
    TEST_ASSERT_TRUE(app::clock::ClockTimezoneApply(480));
    TzUtBoard board(disp);
    std::unique_ptr<app::App> app(new app::App());
    app->SetBoardForTest(&board);
    app::clock::ClockApp clock;
    clock.SetApp(app.get());
    TEST_ASSERT_EQUAL(ESP_OK, clock.Start());
    vTaskDelay(pdMS_TO_TICKS(1500));   // 等若干帧：钟面已按 UTC-8 呈现

    const int W = disp->Width(), H = disp->Height();
    void* fb = disp->GetFramebuffer();
    TEST_ASSERT_NOT_NULL_MESSAGE(fb, "面板帧缓冲为空（未送显）");
    // 时间文本区采样窗（画布 360 居中；时间行位于画布上部——IT-16③⑤补充维度：
    // 动态层/呼吸辉光不落该窗，窗内差异即文字变化证据）
    const int ox = (W - 360) / 2, oy = (H - 360) / 2;
    const int wx = ox + 60, wy = oy + 40, ww = 240, wh = 60;   // 时间行采样窗（画布内上带）

    const int count = W * H;
    auto* snap = static_cast<uint32_t*>(malloc(sizeof(uint32_t) * count));
    TEST_ASSERT_NOT_NULL_MESSAGE(snap, "快照缓冲分配失败");
    memcpy(snap, fb, sizeof(uint32_t) * count);

    // 同 TZ 对照窗（噪声基线：等待同样时长，仅呼吸/分钟扰动）
    vTaskDelay(pdMS_TO_TICKS(1500));
    long control_diff = 0;
    {
        const uint32_t* px = static_cast<const uint32_t*>(fb);
        for (int y = wy; y < wy + wh; ++y) {
            for (int x = wx; x < wx + ww; ++x) {
                if (px[y * W + x] != snap[y * W + x]) ++control_diff;
            }
        }
    }

    // 切时区 UTC+5（差 13 小时：小时文字必然变化）→ 等渲染循环用新 TZ 出帧
    TEST_ASSERT_TRUE_MESSAGE(app::clock::ClockTimezoneApply(-300), "Apply(-300) 失败");
    vTaskDelay(pdMS_TO_TICKS(1500));
    long tz_diff = 0;
    {
        const uint32_t* px = static_cast<const uint32_t*>(fb);
        for (int y = wy; y < wy + wh; ++y) {
            for (int x = wx; x < wx + ww; ++x) {
                if (px[y * W + x] != snap[y * W + x]) ++tz_diff;
            }
        }
    }
    printf("  钟面重渲像素统计：时间窗同TZ对照差异 %ld px  切时区后差异 %ld px\n",
           control_diff, tz_diff);
    TEST_ASSERT_TRUE_MESSAGE(tz_diff > 0,
                             "切时区后时间文本区无像素变化（渲染循环未按新 TZ 分解，IT-16③⑤）");

    clock.Stop();
    app.release();
    free(snap);
    // 用例末尾恢复默认时区，避免影响后续用例的 TZ 假设
    erase_timezone_nvs();
    (void)app::clock::ClockTimezoneLoadFromNvs();
}
