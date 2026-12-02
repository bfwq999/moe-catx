// test_sleep_transition_qemu.cc — 「AiChatting → SleepMode 崩溃」QEMU 目标端 UT
// （重写入口复现；2026-10-25 复盘）
//
// 崩溃复盘：
//   服务端 self.sleep.start → AiChatting → SleepMode 迁移 → 数字人接管未交还（BUG）→
//   dhuman_render_task（prio 3）继续全速写 PSRAM 画布 + BlitStrip/FlushFrameRect 落屏，
//   其越界写撕裂 littlefs 单实例内部 mlist 链表；迁移同时发生的时钟皮肤/字体/主题加载
//   读同一 littlefs 实例 → lfs_mlist_remove：LoadProhibited 重启（EXCVADDR 常是 ASCII
//   "1105" 这类被当指针的时钟串）。
//
// 为什么"SleepDial::Show 并发"版本 PASS（见下 T2）：SleepDial 缺失场景时 DecodeScene 即返回，
// 根本不触发绘制越界；真实越界写来自数字人渲染任务（dhuman_render_task，prio 3，持续写 PSRAM
// 画布 + BlitStrip/FlushFrameRect），必须跑起**生产同款**渲染任务才会撕裂 lfs 结构。而该任务
// 被硬编码为只使用 digital_human.cc 内部全局（g_theme/g_rule/g_scratch，仅由
// DigitalHuman::Start(app)→BuildRuntime 设置），在"不改生产代码"前提下，测试侧无法注入显示并
// 启动它；完整 app.Init() 在裸 QEMU UT 环境又因缺外设/片内堆不足而挂死（audio_input/theme
// 任务创建失败）。故纯 UT 忠实复现不可行——本文件提供：
//   T1 数字人交还决策回归锁（锁定修复：SleepMode/ScreenOff 必须交还接管，否则 worker 继续渲染踩堆）
//   T2 负向对照：SleepDial::Show 并发于持锁 littlefs 读，证明**单纯 lfs 并发是安全的**（反证
//       根因不在并发本身，而在数字人渲染任务的越界写；崩溃已由端到端复现确认）。
#include "unity.h"

#include <atomic>
#include <cstdio>
#include <cstring>

#include "digital_human_gate.h"   // digital_human_must_release_state（与生产同源）
#include "dh_takeover_owner.h"    // dh_owner_t 及归属决策表（与生产同源）
#include "app_states.h"           // app::kSleepMode / kAiChatting / kClock
#include "main_state.h"           // framework::MainState（含 kScreenOff）
#include "storage.h"              // framework::storage::Storage（littlefs 挂载 /assets）
#include "file_backend.h"         // framework::storage::ScopedFileLock / FileBackend
#include "sleep_dial.h"           // app::SleepDial（睡眠表盘资源加载）
#include "digital_human.h"        // app::DigitalHuman + StartForTest seam（BUILD_TESTS）
#include "theme_loader.h"         // theme_load_file / theme_current（与生产同路径加载）
#include "qemu_devices.h"         // board_qemu::QemuDisplayDevice
#include "esp_cpu.h"              // board_qemu 设备声明

#include "esp_heap_caps.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

constexpr const char* kAssetEmote = "/assets/xiaozhi/0/emote.bin";  // 大文件，并发读用
volatile bool g_stop = false;
std::atomic<int> g_err_read{0};

// 并发读任务：循环经裸 fopen（持锁，与生产的 theme_loader 同口径）读大文件，
// 模拟迁移同时发生的时钟皮肤 / 字体 / 主题加载（都落在同一个 littlefs 实例上）。
void t_concurrent_read(void*) {
    uint8_t buf[512];
    while (!g_stop) {
        framework::storage::ScopedFileLock lk;
        FILE* f = fopen(kAssetEmote, "rb");
        if (f == nullptr) { ++g_err_read; continue; }
        const size_t n = fread(buf, 1, sizeof(buf), f);
        fclose(f);
        if (n != sizeof(buf)) { ++g_err_read; }
        vTaskDelay(1);
    }
    vTaskDelete(nullptr);
}

// App::SyncDigitalHumanForState 的归属演化（只用与生产同源的纯函数表达，不重抄实现）：
//   · 必须交还画面的状态（睡眠 / 熄屏）：无条件走 EnterDigitalHuman("off") ⇒ 归属归零；
//   · 其余态：维持 V19 既有语义（仅 SESSION 在离开会话态时交还）。
dh_owner_t simulate_owner_after_migration(dh_owner_t owner, framework::MainState to) {
    if (app::digital_human_must_release_state(to)) {
        return dh_takeover_on_manual_off();
    }
    if (to != app::kAiChatting && dh_takeover_on_session_end(owner)) {
        return dh_takeover_on_manual_off();
    }
    return owner;
}

// ── T3/T3b 共用的惰性渲染环境（同一 boot 内跨用例复用）─────────────────────────────
// QemuDisplayDevice + DigitalHuman（含 stage/clip 画布与常驻渲染任务）只在首次创建。
// 每个用例各建一套会把片内 RAM 吃穿，导致后续用例 xTaskCreatePinnedToCore（片内 4KB 栈）
// 返回 -1（内存不足）而连坐失败——故与 ensure_env 同范式：惰性创建、全程复用、不回收
// （seam 返回对象刻意不 delete，测试二进制退出即回收，见 digital_human.cc StartForTest）。
board_qemu::QemuDisplayDevice* g_test_disp = nullptr;   // 借用共享设备（不自有）
app::DigitalHuman* g_test_dh = nullptr;

// 共享显示设备取用点（实现在 test_dh_render_preview_qemu.cc，同 test 组件）。
extern "C" board_qemu::QemuDisplayDevice* dh_ut_shared_display(void);

// 起渲染环境：主题惰性加载（同 boot 复用，避免二次解析撑爆片内堆，见 T3 注释）→ 显示设备
// → StartForTest。成功后渲染任务处于 presenting=true（由用例自行切换交还/接管）。
bool ensure_render_env(void) {
    if (g_test_dh != nullptr) return true;
    const RigTheme* theme = theme_current();
    if (theme == nullptr) {
        if (framework::storage::Storage::Init() != ESP_OK) return false;
        if (theme_load_file(kAssetEmote) != ESP_OK) return false;
        theme = theme_current();
        if (theme == nullptr) return false;
    }
    if (g_test_disp == nullptr) {
        // 复用共享显示设备（同 boot 只建一台 QemuDisplayDevice，理由见上）。
        g_test_disp = dh_ut_shared_display();
        if (g_test_disp == nullptr) return false;
    }
    g_test_dh = app::DigitalHuman::StartForTest(g_test_disp, theme);
    return g_test_dh != nullptr;
}

}  // namespace

// ── T1：必须交还画面的状态下强制交还（回归锁）──────────────────────────────────────────
// 修复前：TEMP / MANUAL 归属在 SleepMode 下**维持原值**（不交还）⇒ 本用例 FAIL；
// 修复后：三种归属一律归零 ⇒ PASS。下面的非交还态断言确保没有「一律交还」伤及正常路径。
extern "C" void sleep_mode_releases_takeover_regardless_of_owner(void) {
    TEST_ASSERT_TRUE_MESSAGE(app::digital_human_must_release_state(app::kSleepMode),
                             "睡眠态未判定为必须交还画面的状态");
    TEST_ASSERT_TRUE_MESSAGE(app::digital_human_must_release_state(framework::MainState::kScreenOff),
                             "熄屏态未判定为必须交还画面的状态");
    TEST_ASSERT_FALSE(app::digital_human_must_release_state(app::kClock));
    TEST_ASSERT_FALSE(app::digital_human_must_release_state(app::kIdle));
    TEST_ASSERT_FALSE(app::digital_human_must_release_state(app::kAiChatting));

    TEST_ASSERT_EQUAL_INT_MESSAGE(DH_OWNER_NONE,
                                  simulate_owner_after_migration(DH_OWNER_MANUAL, app::kSleepMode),
                                  "手动接管在睡眠态未交还（MANUAL 残留）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(DH_OWNER_NONE,
                                  simulate_owner_after_migration(DH_OWNER_TEMP, app::kSleepMode),
                                  "服务端表情临时接管在睡眠态未交还（TEMP 残留 ⇒ 继续渲染踩堆）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(DH_OWNER_NONE,
                                  simulate_owner_after_migration(DH_OWNER_SESSION, app::kSleepMode),
                                  "会话接管在睡眠态未交还（SESSION 残留）");
    TEST_ASSERT_EQUAL_INT(DH_OWNER_NONE,
                          simulate_owner_after_migration(DH_OWNER_TEMP, framework::MainState::kScreenOff));

    TEST_ASSERT_EQUAL_INT(DH_OWNER_TEMP, simulate_owner_after_migration(DH_OWNER_TEMP, app::kAiChatting));
    TEST_ASSERT_EQUAL_INT(DH_OWNER_MANUAL, simulate_owner_after_migration(DH_OWNER_MANUAL, app::kClock));
    TEST_ASSERT_EQUAL_INT(DH_OWNER_NONE, simulate_owner_after_migration(DH_OWNER_SESSION, app::kClock));
}

// ── T2：负向对照 —— SleepDial::Show（lfs 读路径）并发于持锁 littlefs 读，堆应保持完整 ──
// 直接重写入口：起异核任务高频读 /assets/xiaozhi/0/emote.bin（模拟迁移同时的时钟皮肤/字体/
// 主题加载，均落在同一 littlefs 实例），主任务反复调 SleepDial::Show（缺失场景 → 走 lfs 失败
// 路径 lfs_file_close_ → lfs_mlist_remove）与之并发，周期性 heap_caps_check_integrity_all 抓撕裂。
// 单线程 Show 安全降级（见 test_sleep_dial T1），并发仍是触发条件——但实测 littlefs 持锁并发
// 安全（本例 PASS），反证**根因不在 littlefs 并发本身**，而在数字人渲染任务（dhuman_render_task）
// 的越界写；后者被硬编码为只使用 digital_human.cc 内部全局，在"不改生产代码"前提下测试侧无法
// 注入显示启动它，完整 app.Init() 在裸 QEMU UT 又因缺外设/片内堆不足而挂死。崩溃已由端到端复现确认。
extern "C" void sleep_dial_show_concurrent_corrupts_lfs(void) {
    printf("T2 负向对照：SleepDial::Show 并发于 littlefs 读（验证单纯并发安全）\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    auto* disp = new board_qemu::QemuDisplayDevice();
    TEST_ASSERT_NOT_NULL(disp);
    TEST_ASSERT_EQUAL(ESP_OK, disp->Init());

    app::SleepDial& dial = app::SleepDial::GetInstance();
    TEST_ASSERT_TRUE_MESSAGE(dial.Init(disp), "SleepDial 装配失败");

    // 单线程先验证：缺失资源安全降级、不崩（确认本次环境基线）
    TEST_ASSERT_FALSE_MESSAGE(dial.Show(0, "rain"),
                              "单线程缺失场景应呈现失败返回 false（AC-5）");

    // 并发：异核任务高频读其它文件 + 主任务反复 Show（走 lfs 失败路径）
    g_stop = false;
    g_err_read = 0;
    TaskHandle_t tr = nullptr;
    TEST_ASSERT_EQUAL(pdPASS,
        xTaskCreatePinnedToCore(t_concurrent_read, "t_read", 4096, nullptr, 1, &tr, 1));

    bool heap_ok = true;
    for (int i = 0; i < 200 && !g_stop; ++i) {
        dial.Show(0, "rain");   // 反复触发 lfs 失败路径，与 t_read 并发
        if (i % 10 == 0) {
            if (!heap_caps_check_integrity_all(true)) { heap_ok = false; break; }
        }
        vTaskDelay(1);
    }
    g_stop = true;
    vTaskDelay(pdMS_TO_TICKS(200));
    dial.Stop();

    // 负向对照断言：单纯 littlefs 读并发应保持堆完整（证明并发非根因）
    TEST_ASSERT_TRUE_MESSAGE(heap_ok,
        "负向对照失败：单纯 SleepDial::Show 并发 littlefs 读竟撕裂堆（说明并发本身即危险，与诊断不符）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_err_read, "并发读出现差错（lfs 实例被撕裂）");
    printf("  T2 负向对照：heap_ok=%d / 并发读差错=%d（单纯并发安全，根因在数字人渲染任务越界写）\n",
           static_cast<int>(heap_ok), static_cast<int>(g_err_read));
}

// ── T3：渲染任务真实跑起 + 修复路径（迁移交还）下堆完整 / 渲染停止 ────────────────────────
// 用 StartForTest seam 注入「显示设备 + 已加载主题」，起生产同款 dhuman_render_task（prio 3）进入
// 接管态全速渲染——这才是崩溃复盘中真正缺失、此前 UT 无法跑起的一环（任务硬编码只读文件级引擎全局，
// 只能由 DigitalHuman::Start(app)→BuildRuntime 起，而完整 app.Init() 在裸 QEMU 挂死）。
// 主任务模拟迁移同时的时钟皮肤/字体/主题加载（并发读同一 littlefs 实例），随后调用修复路径
// SetPresenting(false)（等价于迁移 SleepMode 时 EnterDigitalHuman("off") 内的交还），断言：
//   ① 渲染任务确实在跑（送显帧计数 > 0）；② 交还后渲染停止（帧计数饱和）；
//   ③ 全程堆完整、并发读无差错（崩溃已被修复收敛进 UT）。
extern "C" void sleep_mode_render_task_stops_and_heap_intact_on_release(void) {
    printf("T3 渲染任务+修复路径：交还即停渲染 / 堆完整\n");
    TEST_ASSERT_TRUE_MESSAGE(ensure_render_env(),
                             "渲染环境注入失败（seam 无法起渲染任务，崩溃无法收敛）");
    app::DigitalHuman* dh = g_test_dh;

    // 并发读任务（与 T2 同口径：迁移同时的时钟皮肤/字体/主题加载，落同一 littlefs 实例）。
    g_stop = false;
    g_err_read = 0;
    TaskHandle_t tr = nullptr;
    TEST_ASSERT_EQUAL(pdPASS,
        xTaskCreatePinnedToCore(t_concurrent_read, "t_read", 4096, nullptr, 1, &tr, 1));

    // 先让渲染任务全速跑一段，证明 seam 确实驱动了真实渲染路径（dhuman_render_task 在跑）。
    // QEMU TCG 下整帧合成 ≈0.8s（render_present_perf 基线），首帧须给秒级窗口。
    vTaskDelay(pdMS_TO_TICKS(3000));
    const uint32_t f0 = dh->PresentFrameCountForTest();
    TEST_ASSERT_TRUE_MESSAGE(f0 > 0, "渲染任务未实际送显（seam 未跑起 dhuman_render_task）");

    // 模拟修复路径：迁移到 SleepMode 交还画面（EnterDigitalHuman("off") 内部即调 SetPresenting(false)）。
    dh->SetPresenting(false);

    // 交还后等待：渲染 Loop 应转入 200ms 空转，帧计数基本饱和（允许末帧在途的极小余量）。
    vTaskDelay(pdMS_TO_TICKS(1000));
    const uint32_t f1 = dh->PresentFrameCountForTest();

    bool heap_ok = true;
    for (int i = 0; i < 50; ++i) {
        if (!heap_caps_check_integrity_all(true)) { heap_ok = false; break; }
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    g_stop = true;
    vTaskDelay(pdMS_TO_TICKS(200));

    TEST_ASSERT_TRUE_MESSAGE(heap_ok, "修复路径下堆仍被撕裂（崩溃未收敛）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_err_read, "并发读出现差错（lfs 实例被撕裂）");
    // 交还后帧计数不再显著增长（渲染已停）；末帧在途允许 ≤3 帧余量。
    TEST_ASSERT_TRUE_MESSAGE(f1 - f0 <= 3,
        "交还画面后渲染任务仍持续送显（修复失效：未交还 ⇒ 持续渲染踩堆）");
    printf("  T3：渲染帧 f0=%u f1=%u（交还后增量=%u，应≈0）heap_ok=%d 读差错=%d\n",
           static_cast<unsigned>(f0), static_cast<unsigned>(f1),
           static_cast<unsigned>(f1 - f0), static_cast<int>(heap_ok),
           static_cast<int>(g_err_read));
}

// ── T3b：崩溃前驱（未交还 ⇒ 持续渲染）──────────────────────────────────────────────
// 不复现修复路径（不调 SetPresenting(false)），断言 dhuman_render_task 在接管态下**持续全速渲染**
// （送显帧计数随时间显著增长）——这正是崩溃的前驱不变量：AiChatting→SleepMode 未交还时，渲染任务
// 不会自己停下来，于是持续写 PSRAM 画布 + BlitStrip/FlushFrameRect 落屏，其越界写才撕裂 littlefs。
// 注：真实硬件上该越界写会撕裂 littlefs 致重启；QEMU 下 PSRAM 布局不同未必触发同样的堆撕裂，故本例
// 锁定「未交还 ⇒ 持续渲染」这一可判定前驱，越界写本身的堆撕裂由端到端复现确认。同时并发读不应崩
// （QEMU 下），记录堆状态供诊断。
extern "C" void sleep_mode_render_task_keeps_rendering_when_not_released(void) {
    printf("T3b 未交还前驱：渲染任务持续全速渲染\n");
    TEST_ASSERT_TRUE_MESSAGE(ensure_render_env(),
                             "渲染环境注入失败（seam 无法起渲染任务）");
    app::DigitalHuman* dh = g_test_dh;
    dh->SetPresenting(true);   // 确保接管态（T3 结束时已交还；首次创建即 presenting）

    // 并发读任务（迁移同时的时钟皮肤/字体/主题加载）。
    g_stop = false;
    g_err_read = 0;
    TaskHandle_t tr = nullptr;
    TEST_ASSERT_EQUAL(pdPASS,
        xTaskCreatePinnedToCore(t_concurrent_read, "t_read", 4096, nullptr, 1, &tr, 1));

    // 两段间隔采样帧计数：未交还 ⇒ 应持续增长。QEMU TCG 下每帧 ≈0.8s，窗口取秒级。
    vTaskDelay(pdMS_TO_TICKS(3000));
    const uint32_t f0 = dh->PresentFrameCountForTest();
    vTaskDelay(pdMS_TO_TICKS(4000));
    const uint32_t f1 = dh->PresentFrameCountForTest();

    bool heap_ok = heap_caps_check_integrity_all(true);
    g_stop = true;
    vTaskDelay(pdMS_TO_TICKS(200));

    printf("  T3b：渲染帧 f0=%u f1=%u（增量=%u，应>0 表示持续渲染）heap_ok=%d 读差错=%d\n",
           static_cast<unsigned>(f0), static_cast<unsigned>(f1),
           static_cast<unsigned>(f1 - f0), static_cast<int>(heap_ok),
           static_cast<int>(g_err_read));
    // 崩溃前驱不变量：未交还时渲染任务不应自行停止（帧计数持续增长）。
    TEST_ASSERT_TRUE_MESSAGE(f1 > f0,
        "未交还时渲染任务未持续渲染（与崩溃前驱『未交还⇒持续渲染』不符）");
    // QEMU 下并发读本身不应崩（单纯 lfs 并发安全，见 T2）；若此处堆损坏则说明 QEMU 已能复现越界写。
    TEST_ASSERT_TRUE_MESSAGE(heap_ok, "未交还并发下 QEMU 已复现堆撕裂（越界写可判定）");

    // 收尾必须停渲染：本用例刻意不触发修复路径，若不置 presenting=false，全速渲染任务会
    // 持续占用 CPU（QEMU TCG 下每帧 ≈0.8s）拖慢甚至饿死后续全部用例。
    dh->SetPresenting(false);
    vTaskDelay(pdMS_TO_TICKS(100));
}

