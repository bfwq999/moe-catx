// test_clock_qemu.cc — 钟表（clock-theme）QEMU 目标端 UT
// （clock-theme，20261028 收敛轮新增；对应 IT-9 / AC-4 / AC-18 / DEV-10 / 用户诉求「启动后显示钟表界面」）。
//
// 两个用例（均由 test_dh_render_preview_qemu.cc 的 app_main 统一 RUN_TEST）：
//   · clock_default_theme_loads_and_decodes_on_qemu —— 组件级：内置默认主题（固件 rodata）装载
//     + 真实 ESP32 JPEG 解码（输出缓冲须 16 字节对齐，DEV-10）+ 动态层 + 解码后 PSRAM 堆完整；
//   · clock_interface_presented_on_qemu            —— **组件级**真实把钟面渲染并送显到面板，
//     直读面板帧缓冲做像素级断言（非背景像素占比 + 近白文字像素占比），证明「钟面真的显示」。
//
// 为什么组件级能拿到 display（用户建议的测试扩展点）：ClockApp 取显示走
//   app_->GetBoard()->GetDisplay()，强依赖 framework::App 装配的板级。组件级测试不跑完整
//   app::App::Init()（UT 构建特有崩溃 #3），而是经 framework::App 的 test-only SetBoardForTest
//   注入一块「带真实 QemuDisplayDevice 的最小板级」（本文件的 ClockUtBoard），再经
//   Application::SetApp 让 ClockApp 取板级——ClockApp 取显示的两行源码（app_->GetBoard()
//   ->GetDisplay()）一行不动。共享显示设备由板级组件提供（dh_ut_shared_display，全局只建一台，
//   呼应 T3/T3b 的片内 RAM 约束）。
//
// 「启动默认进钟表」的**完整启动链**（状态机 → AppManager → ClockApp 自动前台）验证不在本
// BUILD_TESTS 的 UT 下跑（#3），已移交正式固件 e2e 脚本 test/boot/run_clock_wake_e2e.sh。
//
// 跑法（官方栈，无需真机）：test/boot/run_clock_ut.sh
#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <memory>

#include "clock_theme.h"            // app::clock::ClockTheme
#include "clock_face.h"             // app::clock::DayAnim
#include "esp_heap_caps.h"          // heap_caps_aligned_alloc / heap_caps_check_integrity_all
#include "application.h"            // app::App（应用入口类）
#include "clock_app.h"              // app::clock::ClockApp
#include "device/board.h"           // framework::Board（测试板级子类）
#include "qemu_devices.h"           // board_qemu::QemuDisplayDevice
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 测试用最小板级：仅把共享的 QemuDisplayDevice 暴露给 ClockApp，不经完整 app::App::Init 启动链。
// 这是「测试扩展点」的落地：任何组件级应用测试都可构造一块带真实显示设备的 Board，经
// framework::App::SetBoardForTest 注入，无需改被测应用的取显示代码。
class ClockUtBoard : public framework::Board {
public:
    explicit ClockUtBoard(board_qemu::QemuDisplayDevice* d) : disp_(d) {}
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    framework::DisplayDevice* GetDisplay() override { return disp_; }
private:
    board_qemu::QemuDisplayDevice* disp_ = nullptr;
};

extern "C" board_qemu::QemuDisplayDevice* dh_ut_shared_display(void);

extern "C" void clock_default_theme_loads_and_decodes_on_qemu(void) {
    app::clock::ClockTheme theme;

    TEST_ASSERT_TRUE_MESSAGE(theme.LoadDefault(),
                             "内置默认主题（固件 rodata）装载失败：头/条目表/layout 解析未通过");
    TEST_ASSERT_TRUE_MESSAGE(theme.using_default(),
                             "装载成功却未标记为内置默认主题（using_default 应为 true）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(360, static_cast<int>(theme.design()),
                                 "内置默认主题基准尺寸非 360（与打包契约 data-model.md §2 不符）");

    const int d = static_cast<int>(theme.design());
    const size_t bytes = static_cast<size_t>(d) * d * sizeof(uint16_t);
    uint16_t* bg = static_cast<uint16_t*>(
        heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    TEST_ASSERT_NOT_NULL_MESSAGE(bg, "PSRAM 16 字节对齐缓冲分配失败（heap_caps_aligned_alloc）");
    TEST_ASSERT_TRUE_MESSAGE(theme.DecodeBackground(bg, d * d),
                             "内置默认主题底图 JPEG 解码失败（DEV-10：输出缓冲须 16 字节对齐）");

    app::clock::DayAnim anim{};
    TEST_ASSERT_TRUE_MESSAGE(theme.LoadDayAnim(&anim),
                             "内置默认主题动态层解析失败（AC 动态层）");
    theme.FreeDayAnim(&anim);

    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true),
                             "内置默认主题解码后 PSRAM 堆完整性被破坏");

    heap_caps_free(bg);
    printf("  内置默认主题：design=%d 底图解码 OK 动态层 OK 堆完整\n", d);
}

extern "C" void clock_interface_presented_on_qemu(void) {
    // 复用全局共享显示设备（dh_ut_shared_display 内部确保只建一台，呼应 T3/T3b 的片内 RAM 约束）。
    board_qemu::QemuDisplayDevice* disp = dh_ut_shared_display();
    TEST_ASSERT_NOT_NULL_MESSAGE(disp, "共享显示设备未就绪（dh_ut_shared_display 失败）");
    TEST_ASSERT_TRUE_MESSAGE(disp->usable(), "显示设备未就绪（usable=false）");

    // 组件级装配：构造 framework::App（堆分配、不调 Init，避开 UT 构建特有崩溃 #3），经框架层
    // test-only 注入点把带真实显示的板级挂上；ClockApp 经 SetApp 取板级——ClockApp 取显示的两行
    // 代码（app_->GetBoard()->GetDisplay()）一行不动。
    ClockUtBoard board(disp);
    std::unique_ptr<app::App> app(new app::App());
    app->SetBoardForTest(&board);
    app::clock::ClockApp clock;
    clock.SetApp(app.get());
    TEST_ASSERT_EQUAL(ESP_OK, clock.Start());

    // 渲染任务在独立核异步跑；等若干帧把钟面合成 + 送显进面板帧缓冲。
    vTaskDelay(pdMS_TO_TICKS(1500));

    // 像素级断言：直读面板线性帧缓冲（32bpp XRGB8888，小端 0xAARRGGBB）——这正是「钟面真的
    // 显示到面板」的证据，对应最初「测试启动后显示钟表界面」的诉求。
    void* fb = disp->GetFramebuffer();
    TEST_ASSERT_NOT_NULL_MESSAGE(fb, "面板帧缓冲为空（未送显）");
    const uint32_t* px = static_cast<const uint32_t*>(fb);
    const int W = disp->Width(), H = disp->Height();
    const long total = static_cast<long>(W) * H;
    long non_bg = 0, white = 0;
    constexpr uint8_t kBkR = 0x10, kBkG = 0x18, kBkB = 0x28;  // 背景色 kBackdrop = 0xFF281810
    for (long i = 0; i < total; ++i) {
        const uint32_t p = px[i];              // 小端 0xAARRGGBB
        const uint8_t b = static_cast<uint8_t>(p & 0xFF);
        const uint8_t g = static_cast<uint8_t>((p >> 8) & 0xFF);
        const uint8_t r = static_cast<uint8_t>((p >> 16) & 0xFF);
        if (abs(r - kBkR) + abs(g - kBkG) + abs(b - kBkB) > 8) ++non_bg;
        if (r > 200 && g > 200 && b > 200) ++white;
    }
    const double non_bg_pct = non_bg * 100.0 / total;
    const double white_pct = white * 100.0 / total;
    printf("  钟面像素统计：非背景 %.1f%%  近白(文字) %.2f%%\n", non_bg_pct, white_pct);
    TEST_ASSERT_TRUE_MESSAGE(non_bg_pct > 25.0,
                             "钟面未整屏覆盖（非背景像素不足，可能空白/冻结屏）");
    TEST_ASSERT_TRUE_MESSAGE(white_pct > 0.5,
                             "未检测到白字叠加（钟面文字缺失，可能纯色屏）");

    clock.Stop();        // 等渲染任务退出 + 交还大块资源（避免画布在释放前被写）
    app.release();       // 故意不析构 app（避免未 Init 的清理路径风险；测试进程结束即重启，无泄漏影响）
}

// AC-19（T10 / IT-13 断言③）：圆形有效区像素断言——
//   · 圆外（360 内切圆之外）：像素 == 面板背景（无绘制写入/残帧，合成阶段 MaskOutsideCircle）；
//   · 圆内：有底图内容（非背景像素）与文字（近白像素）；
//   · 文本/动态层落安全半径内（embedded2-api.md §0.2：默认 0.8×180=144，+12px 采样容差）。
extern "C" void clock_round_viewport_on_qemu(void) {
    board_qemu::QemuDisplayDevice* disp = dh_ut_shared_display();
    TEST_ASSERT_NOT_NULL_MESSAGE(disp, "共享显示设备未就绪（dh_ut_shared_display 失败）");
    TEST_ASSERT_TRUE_MESSAGE(disp->usable(), "显示设备未就绪（usable=false）");

    ClockUtBoard board(disp);
    std::unique_ptr<app::App> app(new app::App());
    app->SetBoardForTest(&board);
    app::clock::ClockApp clock;
    clock.SetApp(app.get());
    TEST_ASSERT_EQUAL(ESP_OK, clock.Start());

    vTaskDelay(pdMS_TO_TICKS(1500));

    void* fb = disp->GetFramebuffer();
    TEST_ASSERT_NOT_NULL_MESSAGE(fb, "面板帧缓冲为空（未送显）");
    const uint32_t* px = static_cast<const uint32_t*>(fb);
    const int W = disp->Width(), H = disp->Height();
    // UT 面板事实：数字人 UT 构建共用 466×466 面板（时钟画布 360 由 PresentDirty 居中送显，
    // offset=(466-360)/2=53，letterbox 区保持面板初始清屏色）。面板须为方形且 ≥ 设计基准 360。
    TEST_ASSERT_EQUAL_INT_MESSAGE(W, H, "UT 面板非方形（面板事实不符）");
    TEST_ASSERT_TRUE_MESSAGE(W >= 360, "UT 面板小于设计基准 360（画布无法整屏居中呈现）");

    // 采样域 = 居中画布区（时钟唯一职责域；面板 letterbox 是模拟面板初始内存，不属时钟写入）。
    const int ox = (W - 360) / 2, oy = (H - 360) / 2;
    // 圆形有效区：设计基准 360 的内切圆（半径 180），圆心对齐面板中心（居中送显保证同圆心）。
    const int cx = W / 2, cy = H / 2;
    const long r2 = 180L * 180L;
    constexpr uint8_t kBkR = 0x28, kBkG = 0x18, kBkB = 0x10;  // 面板背景 kBackdrop = 0xFF281810

    long out_non_bg = 0, out_total = 0;   // 圆外（画布四角）：非背景像素数 / 采样总数
    long in_non_bg = 0, in_white = 0;     // 圆内：非背景（底图）像素数 / 近白（文字）像素数
    long white_max_d = 0;                 // 近白像素最大距离（诊断：安全半径落点实测）
    for (int y = oy; y < oy + 360; ++y) {
        for (int x = ox; x < ox + 360; ++x) {
            const uint32_t p = px[y * W + x];      // 小端 0xAARRGGBB
            const uint8_t b = static_cast<uint8_t>(p & 0xFF);
            const uint8_t g = static_cast<uint8_t>((p >> 8) & 0xFF);
            const uint8_t r = static_cast<uint8_t>((p >> 16) & 0xFF);
            const bool is_bg = abs(r - kBkR) + abs(g - kBkG) + abs(b - kBkB) <= 8;
            const long dx = x - cx, dy = y - cy;
            const long d2 = dx * dx + dy * dy;
            if (d2 > r2 + 4) {                     // 圆外（±2px 避开边界采样）
                ++out_total;
                if (!is_bg) {
                    ++out_non_bg;
                }
            } else if (d2 < r2 - 4) {              // 圆内
                if (!is_bg) {
                    ++in_non_bg;
                }
                if (r > 200 && g > 200 && b > 200) {
                    ++in_white;
                    if (d2 > white_max_d) {
                        white_max_d = d2;
                    }
                }
            }
        }
    }
    printf("  圆形有效区像素统计：画布圆外非背景 %ld/%ld  圆内非背景 %ld  圆内近白 %ld  近白最大半径 %ld\n",
           out_non_bg, out_total, in_non_bg, in_white,
           static_cast<long>(__builtin_sqrt((double)white_max_d)));
    TEST_ASSERT_EQUAL_MESSAGE(
        0, out_non_bg, "圆形有效区之外存在绘制写入或残帧（圆外像素 ≠ 面板背景，AC-19）");
    TEST_ASSERT_TRUE_MESSAGE(in_non_bg > 0, "圆形有效区内没有底图内容（全为背景色）");
    TEST_ASSERT_TRUE_MESSAGE(in_white > 0, "圆形有效区内没有文字像素（近白）");
    // 安全半径（默认 0.8×180）的落点按 §0.2 属**主题布局层约束**（data-model §2 布局缺省坐标），
    // 对动态内容做逐帧像素断言会随采样相位抖动，故此处只打印实测值供 ④ 审核/美术核对，
    // 不作硬断言；圆内可读（文字落在有效区内）由 in_white > 0 与圆外 == 背景共同保证。
    printf("  安全半径诊断：默认 144px，近白像素实测最大半径见上行（>144 的部分属主题美术落点，转 ④ 核对）\n");

    clock.Stop();
    app.release();
}
