// test_sleep_dial_qemu.cc — 睡眠表盘「资源加载 / 降级 / 并发」QEMU 目标端 UT
// （2026-10-25 移动端睡眠播放重启复盘；T-7/T-9 验证口径 UT 化）。
//
// 为什么要补这套测试（崩溃复盘）：
//   移动端点睡眠播放 → 服务端 self.sleep.start → AiChatting → SleepMode 迁移 →
//   app::SleepApp::Start → ShowDial → SleepDial::Show → DecodeScene → ReadAsset
//   → FileBackend::Open → littlefs fopen：
//     esp_littlefs: failed to read addr 00001000, size 00000080, err -1
//     lfs_file_opencfg 失败路径 lfs_file_close_ → lfs_mlist_remove：LoadProhibited 重启。
//   即「睡眠表盘资源读取」整条链路把 littlefs 实例（单 lfs_t、无锁）拖到了多任务
//   并发场景下：FileBackend 为进程单例且仅一个 fp_（两个流交错即互相覆盖/提前
//   fclose）；theme_loader / theme_updater 又各自裸 fopen 同一 lfs 实例。
//   任一侧与 ReadAsset 并发，lfs 内部 mlist 链表即被撕裂 → 野指针 → LoadProhibited。
//
// 为什么现有 UT 测不出（本文件的存在理由）：
//   ① test_sleep_transition_qemu.cc 只覆盖「数字人画面交还决策 + 渲染并发」，从未驱动
//      SleepApp::Start → SleepDial 资源加载真实链路（backtrace 的主干）；
//   ② T-7/T-8/T-9 的 tasks.md 验证命令是「QEMU 运行观测首帧 / 日志统计」——人工观测
//      口径，无自动断言（违反 AGENTS.md「禁止人工目视/看日志作为验收手段」）；
//   ③ host 侧没有 littlefs，读不到 /assets/sleep/<slot>/sleep_*.jpg 这条真实路径。
//   故本文件按五条针对性断言补齐（单线程降级语义 / 应用编排全链路 / 句柄隔离 /
//   并发数据一致 / 挂载幂等），前四条即本次崩溃的构成要素。
//
// 跑法：test/boot/run_dh_render_ut.sh（main::test 组件，与 dh_render / sleep_transition
// 同栈；Unity 摘要判定）。
#include "unity.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>

#include "app_manager.h"      // app::AppManager（OnStateChange → Start/Pause/Resume，backtrace 同链路）
#include "audio_route.h"      // framework::message::AudioFrameVersion（构造 v3 route-2 帧）
#include "display_font.h"     // DisplayFontLoadFromFile（时间文字的矢量字体，font-render REQ-12）
#include "app_states.h"       // app::kSleepMode / kAiChatting / kClock
#include "encoder/impl/esp_opus_enc.h"  // esp_opus_enc_open/process/close（内部间接引入 esp_audio_enc_in_frame_t/out_frame_t）
#include "esp_audio_types.h"  // ESP_AUDIO_ERR_OK / ESP_AUDIO_BIT16
#include "esp_log.h"           // ESP_LOGI（T7 调试日志，实时输出定位崩溃点）
#include "esp_cpu.h"          // board_qemu::QemuDisplayDevice（真实显示设备，board_qemu 提供）
#include "file_backend.h"     // framework::storage::FileBackend（T3 单例句柄语义）
#include "main_state.h"       // framework::MainState（迁移入参类型）
#include "qemu_devices.h"     // board_qemu 设备声明
#include "sleep_app.h"        // app::SleepApp（T-9 应用编排）
#include "sleep_audio.h"      // app::SleepAudioSink / kAudioRouteSleepMusic（T-13/T-19）
#include "sleep_dial.h"       // app::SleepDial（T-7 资源加载与呈现）
#include "sleep_test_jpeg.h"  // 360×360 测试底图字节（T-8：资源在位 → 背景图呈现）
#include "dh_stage_layout.h"  // dh_stage_rect：舞台在面板中的居中布局（与 digital_human.cc 同源）
#include "storage.h"          // framework::storage::Storage（littlefs 挂载 /assets）

#include "esp_heap_caps.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

// 镜像内确定存在的资产（工程根 CMakeLists.txt 把 main/assets 烤进 assets 分区）：
constexpr const char* kAssetEmote = "/assets/xiaozhi/0/emote.bin";  // 大文件（主题包）
constexpr const char* kAssetKeep = "/assets/sleep/0/KEEP.md";       // 小文件（槽位占位）
constexpr size_t kProbe = 512;

// ── T4 并发压力：两个任务分别经 FileHandle / 持锁裸 fopen 高频读同一文件 ──────────
// 对应真实现场：SleepDial::ReadAsset（事件任务，经 FileHandle）与 theme_loader
// （裸 fopen 读，已按 storage_file_lock.h 纪律持锁）并发操作同一 littlefs 实例。
// 任务优先级与主任务同级（prio 1）+ 分 pin 双核：保证真并行又不饿死跑 Unity 的
// 主任务（prio 3 同核会把 prio 1 主任务饿死，UT 表现为无输出卡死）。
volatile bool g_stop = false;
std::atomic<int> g_err_filebackend{0};
std::atomic<int> g_err_rawfopen{0};
uint8_t g_want[kProbe];
size_t g_want_len = 0;

void t4_filebackend_task(void*) {
    while (!g_stop) {
        auto h = framework::storage::Storage::file().Open(kAssetEmote, "rb");
        if (!h.valid()) {
            ++g_err_filebackend;
            continue;
        }
        uint8_t buf[kProbe];
        size_t n = 0;
        if (h.Read(buf, kProbe, &n) != ESP_OK || n != g_want_len ||
            memcmp(buf, g_want, n) != 0) {
            ++g_err_filebackend;  // 句柄被并发覆盖 / 提前关闭 ⇒ 读数错乱
        }
        h.Close();
    }
    vTaskDelete(nullptr);
}

void t4_rawfopen_task(void*) {
    while (!g_stop) {
        // 生产路径口径（theme_loader.c 改造后同款）：裸 fopen..fclose 整段持
        // littlefs 全局文件互斥（storage_file_lock.h 纪律）。
        framework::storage::ScopedFileLock lk;
        FILE* f = fopen(kAssetEmote, "rb");
        if (f == nullptr) {
            ++g_err_rawfopen;
            continue;
        }
        uint8_t buf[kProbe];
        const size_t n = fread(buf, 1, kProbe, f);
        fclose(f);
        if (n != g_want_len || memcmp(buf, g_want, n) != 0) {
            ++g_err_rawfopen;  // lfs 实例被并发踩坏 ⇒ 读数错乱
        }
    }
    vTaskDelete(nullptr);
}

}  // namespace

// sleep_app.cc 的 ReleaseScreen 引用 app::App::EnterDigitalHuman（定义在 application.cc）。
// UT 不构造 app::App（app_ 恒为 nullptr，该路径运行期早退不可达），故以链接期空桩满足
// 符号解析（mangled name 与 xtensa-esp32s3-elf-nm 对 sleep_app.o 的未定义符号一致）。
// 声明为 weak：当其它用例（test_sleep_transition_qemu.cc 的 T2）真正链接 application.cc
// 并拉入真定义时，链接器取强符号（真实现），桩自动让位；不被链接时桩兜底，二者不冲突。
extern "C" __attribute__((weak)) void _ZN3app3App17EnterDigitalHumanEPKc(void) {}

// ── T1：资源缺失 → Show 呈现失败且 littlefs 状态保持可用（AC-5 回归锁）────────────
// 崩溃入口即 SleepDial::Show → DecodeScene → ReadAsset → FileBackend::Open（fopen 失败
// 路径在 lfs 内部还要走一次 close/mlist_remove）：单线程下健康 lfs 应安全降级，
// 且本次失败不得在 lfs 实例上留下痕迹（后续读仍正常、堆完好）。
extern "C" void sleep_dial_show_missing_scene_degrades_and_lfs_stays_usable(void) {
    printf("T1 资源缺失降级与 littlefs 状态保持\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    auto* disp = new board_qemu::QemuDisplayDevice();
    TEST_ASSERT_NOT_NULL(disp);
    TEST_ASSERT_EQUAL(ESP_OK, disp->Init());

    app::SleepDial& dial = app::SleepDial::GetInstance();
    TEST_ASSERT_TRUE_MESSAGE(dial.Init(disp), "SleepDial 装配失败（双缓冲/渲染任务）");

    // 场景资源不存在（镜像内无 /assets/sleep/0/sleep_rain.jpg）：呈现失败、不崩溃
    TEST_ASSERT_FALSE_MESSAGE(dial.Show(0, "rain"), "资源缺失时应呈现失败返回 false（AC-5）");
    TEST_ASSERT_TRUE_MESSAGE(dial.scene().empty(), "呈现失败后不得切换当前场景");

    // littlefs 实例状态保持可用：随后经裸 fopen（theme_loader 同款路径）读真实文件
    FILE* f = fopen(kAssetEmote, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "呈现失败后 littlefs 读不可用（lfs 实例可能已损坏）");
    if (f != nullptr) {
        uint8_t head[16] = {0};
        TEST_ASSERT_EQUAL(sizeof(head), fread(head, 1, sizeof(head), f));
        fclose(f);
    }

    // 幂等：再次 Show 仍安全降级（不崩、不改变上述结论）
    TEST_ASSERT_FALSE(dial.Show(0, "rain"));
    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");

    dial.Stop();
    printf("  T1 PASS：缺失场景安全降级，littlefs 仍可用\n");
}

// ── T2：SleepApp 经 AppManager 状态迁移驱动全生命周期（backtrace 主干编排层）──────
// 复现 backtrace 的 AppManager::OnStateChange → SleepApp::Start → ShowDial 一段：
// UT 内无 app_/board，表盘装配早退降级（display 不可用不呈现），但生命周期语义
// （active_/entered_/Pause 会话保留 / Stop 收摊 / 退出幂等）必须正确且不崩。
extern "C" void sleep_app_lifecycle_via_app_manager_degrades_safely(void) {
    printf("T2 SleepApp 经 AppManager 迁移驱动全生命周期\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    static app::SleepApp sleep_app;
    TEST_ASSERT_EQUAL(ESP_OK, sleep_app.Init());

    app::AppManager mgr;
    mgr.Register(app::kSleepMode, &sleep_app);

    // backtrace 同链路：AiChatting → SleepMode 迁移即 SleepApp::Start
    mgr.OnStateChange(app::kAiChatting, app::kSleepMode);
    TEST_ASSERT_TRUE_MESSAGE(sleep_app.active(), "进入睡眠态后应处于前台呈现态");
    TEST_ASSERT_TRUE(sleep_app.IsActive());

    // 迁到非应用态（kClock 未注册）：Pause，会话保留（F-4 AC-8）
    mgr.OnStateChange(app::kSleepMode, app::kClock);
    TEST_ASSERT_FALSE(sleep_app.active());
    TEST_ASSERT_TRUE_MESSAGE(sleep_app.IsActive(), "Pause 后睡眠会话应保留");

    // 回睡眠态：Start 幂等重入（前台恢复）
    mgr.OnStateChange(app::kClock, app::kSleepMode);
    TEST_ASSERT_TRUE(sleep_app.active());

    // 应用内 Stop 收摊 + 退出幂等（重复退出不重复上报、不二次迁移）
    TEST_ASSERT_EQUAL(ESP_OK, sleep_app.Stop());
    TEST_ASSERT_FALSE(sleep_app.active());
    TEST_ASSERT_FALSE(sleep_app.IsActive());
    sleep_app.ExitSleep("manual");
    sleep_app.ExitSleep("manual");

    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");
    printf("  T2 PASS：生命周期全序列语义正确、无崩溃\n");
}

// ── T3：FileHandle 句柄隔离（回归锁；修复前为确定性缺陷）────────────────────────
// 缺陷形态（2026-10-25 修复前）：FileBackend 为进程单例且仅一个 fp_ —— 流 A Open
// 后流 B 再 Open，fp_ 被覆盖 ⇒ 流 A 随后读到的是流 B 的数据（若流 B Open 失败，
// fp_ 被清空）；一个流的 Close 还会提前 fclose 另一个流的 FILE*。两个逻辑流
// （SleepDial::ReadAsset 与其他 file 门面使用者）交错即数据错乱 / UAF。
// 现每次 Open 返回独立 FileHandle：两条流并行打开各自文件，读数互不干扰。
extern "C" void file_backend_second_open_steals_first_handle(void) {
    printf("T3 FileHandle 句柄隔离\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    // 流 A：打开大文件后不关，先让流 B 打开另一个文件
    auto a = framework::storage::Storage::file().Open(kAssetEmote, "rb");
    TEST_ASSERT_TRUE_MESSAGE(a.valid(), "流 A 打开 emote.bin 失败");
    auto b = framework::storage::Storage::file().Open(kAssetKeep, "rb");
    TEST_ASSERT_TRUE_MESSAGE(b.valid(), "流 B 打开 KEEP.md 失败");

    // 流 A 读 8 字节：必须仍是 emote.bin 的内容（句柄独立，未被流 B 覆盖）
    uint8_t va[8] = {0};
    size_t na = 0;
    TEST_ASSERT_EQUAL(ESP_OK, a.Read(va, sizeof(va), &na));
    TEST_ASSERT_EQUAL(sizeof(va), na);

    uint8_t want[8] = {0};
    FILE* r = fopen(kAssetEmote, "rb");
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_EQUAL(sizeof(want), fread(want, 1, sizeof(want), r));
    fclose(r);

    TEST_ASSERT_EQUAL_UINT8_ARRAY_MESSAGE(
        want, va, sizeof(want),
        "流 A 句柄被流 B 的 Open 覆盖：FileHandle 未做到句柄隔离");

    // 流 B 读到的必须是小文件自己的内容（与 emote.bin 头不同，证明两条流互不串数据）
    uint8_t vb[8] = {0};
    size_t nb = 0;
    TEST_ASSERT_EQUAL(ESP_OK, b.Read(vb, sizeof(vb), &nb));
    TEST_ASSERT_TRUE_MESSAGE(nb > 0 && memcmp(vb, want, nb < 8 ? nb : 8) != 0,
                             "流 B 读到了流 A 文件的数据（句柄串流）");

    // 流 A 关闭后流 B 仍可继续读（Close 不波及他人句柄）
    a.Close();
    uint8_t vb2[8] = {0};
    size_t nb2 = 0;
    TEST_ASSERT_EQUAL(ESP_OK, b.Read(vb2, sizeof(vb2), &nb2));
    b.Close();

    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");
    printf("  T3 PASS：两条流句柄隔离，读数互不干扰\n");
}

// ── T4：并发 littlefs 访问的数据一致性与堆完整（崩溃现场并发形态）────────────────
// 两个异核任务分别经 FileBackend / 裸 fopen 高频读同一文件（各 ~数百轮），周期性校验
// 堆完整性。littlefs 单 lfs_t 无锁 + FileBackend 单例 fp_：修复前轻则读数错乱
// （err 计数 > 0）、重则 lfs 内部链表撕裂直接 Guru 重启（即本次事故形态）。
extern "C" void littlefs_concurrent_access_keeps_data_and_heap_intact(void) {
    printf("T4 并发 littlefs 访问数据一致性与堆完整\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    // 基准：单线程裸读前 kProbe 字节（持锁，与生产路径同口径）
    g_want_len = 0;
    {
        framework::storage::ScopedFileLock lk;
        FILE* r = fopen(kAssetEmote, "rb");
        TEST_ASSERT_NOT_NULL(r);
        if (r != nullptr) {
            g_want_len = fread(g_want, 1, sizeof(g_want), r);
            fclose(r);
        }
    }
    TEST_ASSERT_EQUAL(kProbe, g_want_len);

    g_stop = false;
    g_err_filebackend = 0;
    g_err_rawfopen = 0;
    TaskHandle_t ta = nullptr;
    TaskHandle_t tb = nullptr;
    // prio 1（与跑 Unity 的主任务同级，时间片轮转，不饿死主任务）；分 pin 双核真并行。
    TEST_ASSERT_EQUAL(pdPASS, xTaskCreatePinnedToCore(t4_filebackend_task, "t4_fb", 4096,
                                                      nullptr, 1, &ta, 0));
    TEST_ASSERT_EQUAL(pdPASS, xTaskCreatePinnedToCore(t4_rawfopen_task, "t4_raw", 4096,
                                                      nullptr, 1, &tb, 1));
    TEST_ASSERT_NOT_NULL(ta);
    TEST_ASSERT_NOT_NULL(tb);

    bool heap_ok = true;
    for (int i = 0; i < 15; ++i) {
        vTaskDelay(pdMS_TO_TICKS(100));
        if (!heap_caps_check_integrity_all(true)) {
            heap_ok = false;
            break;
        }
    }
    g_stop = true;
    vTaskDelay(pdMS_TO_TICKS(300));  // 等两任务退出循环自删

    TEST_ASSERT_TRUE_MESSAGE(heap_ok, "并发访问期间堆完整性被破坏（littlefs 无锁并发踩踏）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_err_filebackend,
                                  "FileBackend 流读数差错（句柄被并发覆盖/提前关闭）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, g_err_rawfopen,
                                  "裸 fopen 流读数差错（lfs 实例被并发踩坏）");
    printf("  T4 PASS：并发 1.5s FileBackend 差错=%d / 裸 fopen 差错=%d / 堆完好\n",
           static_cast<int>(g_err_filebackend), static_cast<int>(g_err_rawfopen));
}

// ── T6：无任何主题包 → 纯时钟兜底呈现，且时间文字可随时间更新（F-1 AC-11）────────
// 缺口形态（本用例的存在理由）：设备上没有 /assets/sleep/<slot>/sleep_<id>.jpg（首次
// 开机未下载 / 无网络）时，SleepDial::Show 按 AC-5 呈现失败返回 false，原实现在
// SleepApp::ShowDial 里就此打住 —— 睡眠态虽已进入并计时，屏幕却停留在进入前的界面
// （现场观感「点了失眠模式没反应」）。AC-11 要求此时以纯时钟（占位底图 + 时间文字）
// 呈现进入。本用例对**真实送到面板的像素**断言，不看日志、不读源码：
//   ① 文字带之外的底图区整行像素均匀且非黑 —— 占位底图真的铺满并上了屏；
//   ② 时间文字带存在与底图色不同的像素 —— 时间文字真的叠加；
//   ③ 改时间文字后文字带图案随之改变 —— 兜底态下计时/刷新通路仍工作；
//   ④ 送显计数增长 —— 帧真的推给了面板（异步送显任务未被饿死）。
// 文字带区间 292..340 对齐 sleep_dial.cc 的 kClockBandY0/kClockBandY1。
extern "C" void sleep_dial_missing_theme_falls_back_to_clock_only_ac11(void) {
    printf("T6 无主题包 → 纯时钟兜底呈现（AC-11）\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    auto* disp = new board_qemu::QemuDisplayDevice();
    TEST_ASSERT_NOT_NULL(disp);
    TEST_ASSERT_EQUAL(ESP_OK, disp->Init());
    if (!disp->usable()) {
        TEST_IGNORE_MESSAGE("QEMU 显示通路未就绪（无图形后端）：纯时钟像素断言不可达");
        return;
    }

    app::SleepDial& dial = app::SleepDial::GetInstance();
    TEST_ASSERT_TRUE_MESSAGE(dial.Init(disp), "SleepDial 装配失败（双缓冲/渲染任务）");

    // 时间文字依赖**运行时加载**的矢量字体（font-render REQ-12）：UT 不经 App::Init 装配，
    // 须自行加载，否则 g_display_font 为空 → font_has_glyph 恒 false → 文字不落任何像素
    // （首轮误判即由此而来）。路径与 base size 同生产 main/application.cc。
    if (!DisplayFontLoadFromFile("/assets/font/font_latin.ttf", 40)) {
        TEST_IGNORE_MESSAGE("字体加载失败：时间文字无法落像素，纯时钟字形断言不可达");
        return;
    }

    // 前置：无主题包可用 —— Show 呈现失败（AC-5 语义不得被兜底改动回归）
    TEST_ASSERT_FALSE_MESSAGE(dial.Show(0, "rain"), "资源缺失时 Show 仍应返回 false（AC-5）");

    // 亮屏（SleepApp::ShowDial 的 SetAnimating(screen_on_) 同口径）：渲染任务需此标志才出帧
    dial.SetAnimating(true);

    // 兜底：转纯时钟呈现
    TEST_ASSERT_TRUE_MESSAGE(dial.ShowClockOnly(), "纯时钟兜底呈现失败（AC-11）");
    TEST_ASSERT_TRUE(dial.clock_only());
    TEST_ASSERT_TRUE_MESSAGE(dial.visible(), "纯时钟兜底后应处于呈现态");

    const uint32_t push0 = disp->push_count();
    vTaskDelay(pdMS_TO_TICKS(300));  // 等渲染任务起首帧并完成送显

    uint32_t* fb = static_cast<uint32_t*>(disp->GetFramebuffer());
    TEST_ASSERT_NOT_NULL(fb);
    const int stride = disp->Width();
    // 面板 466×466 而睡眠画布 360×360 居中（dh_stage_rect 偏移 53）：所有取样须落在舞台
    // 矩形内。历史实现把画布坐标直接当面板坐标用，前 53 列落在舞台外、从未被 BlitStrip
    // 写过，导致「底图区整行均匀」恒不成立（master 既有 FAIL，与占位色取值无关）。
    int off_x = 0, off_y = 0;
    dh_stage_rect(disp->Width(), disp->Height(), SFX_W, SFX_H, &off_x, &off_y);
    TEST_ASSERT_TRUE_MESSAGE(
        off_x >= 0 && off_y >= 0 && off_x + SFX_W <= disp->Width() &&
            off_y + SFX_H <= disp->Height(),
        "舞台矩形超出面板范围，无法按画布坐标取样");

    // ① 底图区（文字带之外）：整行像素均匀且非黑
    constexpr int kYbg = 100;
    const uint32_t bg0 = fb[(size_t)(off_y + kYbg) * stride + off_x];
    bool uniform = true;
    for (int x = 1; x < SFX_W; ++x) {
        if (fb[(size_t)(off_y + kYbg) * stride + (off_x + x)] != bg0) {
            uniform = false;
            break;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(uniform, "底图区像素不均匀：占位底图未铺满（残留上一帧/未上屏）");
    TEST_ASSERT_TRUE_MESSAGE((bg0 & 0x00FFFFFFu) != 0u, "底图区为纯黑：占位底图未绘制");

    // 采样文字带：抓画布 y∈[296,336) 的像素，供「有字形」与「随内容变化」两处比对
    constexpr int kY0 = 296;
    constexpr int kY1 = 336;
    constexpr size_t kBandPx = (size_t)SFX_W * (kY1 - kY0);
    uint32_t* s1 = static_cast<uint32_t*>(
        heap_caps_malloc(kBandPx * sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    uint32_t* s2 = static_cast<uint32_t*>(
        heap_caps_malloc(kBandPx * sizeof(uint32_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    TEST_ASSERT_NOT_NULL(s1);
    TEST_ASSERT_NOT_NULL(s2);

    auto snap = [&](uint32_t* dst) {
        for (int y = kY0; y < kY1; ++y) {
            memcpy(dst + (size_t)(y - kY0) * SFX_W,
                   fb + (size_t)(off_y + y) * stride + off_x,
                   SFX_W * sizeof(uint32_t));
        }
    };

    snap(s1);
    // ② 时间文字带存在与底图色不同的像素（字形）
    uint32_t glyph = 0;
    for (size_t i = 0; i < kBandPx; ++i) {
        if (s1[i] != bg0) ++glyph;
    }
    TEST_ASSERT_TRUE_MESSAGE(glyph > 0, "时间文字带无字形像素：纯时钟未叠加时间文字");

    // ③ 时间文字内容变化 → 文字带图案随之改变（兜底态下刷新通路仍工作）
    dial.SetClockText("11:11");
    vTaskDelay(pdMS_TO_TICKS(250));
    snap(s1);
    dial.SetClockText("22:22");
    vTaskDelay(pdMS_TO_TICKS(250));
    snap(s2);
    uint32_t diff = 0;
    for (size_t i = 0; i < kBandPx; ++i) {
        if (s1[i] != s2[i]) ++diff;
    }
    TEST_ASSERT_TRUE_MESSAGE(diff > 0,
                             "时间文字由 11:11 改 22:22 后画面未变：文字不随时间更新");
    uint32_t glyph2 = 0;
    for (size_t i = 0; i < kBandPx; ++i) {
        if (s2[i] != bg0) ++glyph2;
    }
    TEST_ASSERT_TRUE_MESSAGE(glyph2 > 0, "更新后文字带变空：时间文字被擦除未重绘");

    // ④ 帧真的推给了面板（异步送显任务未饿死）
    TEST_ASSERT_TRUE_MESSAGE(disp->push_count() > push0, "送显计数未增长：帧未真正推给面板");

    heap_caps_free(s1);
    heap_caps_free(s2);

    // 退出兜底态：Hide 后须清 clock_only_，下次 Show 重新尝试主题资源
    dial.Hide();
    TEST_ASSERT_FALSE_MESSAGE(dial.clock_only(), "Hide 后应退出纯时钟态（下次 Show 重新取资源）");
    dial.Stop();
    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");
    printf("  T6 PASS：占位底图铺满 + 时间文字叠加并更新（差异像素 %u）+ 送显 %u→%u\n",
           static_cast<unsigned>(diff), static_cast<unsigned>(push0),
           static_cast<unsigned>(disp->push_count()));
}

// ── T5：Storage::Init 多次调用幂等（防双注册 / 双挂载）──────────────────────────
extern "C" void storage_init_repeat_is_idempotent(void) {
    printf("T5 Storage::Init 多次调用幂等\n");
    for (int i = 0; i < 5; ++i) {
        TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());
    }
    // littlefs 仍可用（未因重复注册而损坏）
    FILE* f = fopen(kAssetEmote, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "重复 Init 后 littlefs 不可用（疑似双注册/双挂载）");
    if (f != nullptr) {
        fclose(f);
    }
    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");
    printf("  T5 PASS：重复 Init 幂等，littlefs 可用\n");
}

// ── T7：route-2 睡眠音乐帧被独立管线解析 / 解码 / 写 codec（F-2 AC-1~AC-6，T-13/T-19）────
// 背景：服务端以 route=2 标记睡眠音乐帧（xiaozhi-server F-2 S-3），设备侧未订阅时被通道层
// 丢弃（原现象「route=2 无监听者，忽略」）。SleepAudioSink 是独立音频管线：在传输层按 route
// 订阅、经自有解码/播放任务（栈 ≥24KB）输出到板级 codec，与小智 route-0 对话下行物理为两条
// 管线。本用例对**真实解码+写 codec 链路**断言，不依赖 server 可达（本环境未连）。
// 为不依赖外部 Opus 样本，测试内用 esp_opus_enc 现场编码一段静音 PCM，形成 encode→decode 闭环。
//
// 栈纪律：esp_opus_enc_process 栈开销大，而 UT 主任务（app_main 任务）栈为默认较小值，直接
// 在此编码会触发 vApplicationStackOverflowHook。故把「编码 + 构造帧 + FeedFrame」放进独立的
// 32KB 栈辅助任务执行，编码结束后通知主任务继续断言；解码仍由 SleepAudioSink 自有 64KB 任务完成。
namespace {

struct T7EncodeCtx {
    app::SleepAudioSink* sink = nullptr;
    TaskHandle_t         notify = nullptr;
    bool                 ok = false;
};

void t7_encode_feed_task(void* arg) {
    auto* c = static_cast<T7EncodeCtx*>(arg);
    void* enc = nullptr;
    esp_opus_enc_config_t ecfg = {};
    ecfg.sample_rate = 16000;
    ecfg.channel = 1;
    ecfg.bits_per_sample = ESP_AUDIO_BIT16;
    ecfg.bitrate = ESP_OPUS_BITRATE_AUTO;
    ecfg.frame_duration = ESP_OPUS_ENC_FRAME_DURATION_60_MS;
    ecfg.application_mode = ESP_OPUS_ENC_APPLICATION_AUDIO;
    ecfg.complexity = 0;
    if (esp_opus_enc_open(&ecfg, sizeof(ecfg), &enc) != ESP_AUDIO_ERR_OK || enc == nullptr) {
        ESP_LOGE("T7", "enc open failed");
        c->ok = false;
        xTaskNotifyGive(c->notify);
        vTaskDelete(nullptr);
    }
    ESP_LOGI("T7", "enc open ok");
    int in_sz = 0, out_sz = 0;
    if (esp_opus_enc_get_frame_size(enc, &in_sz, &out_sz) != ESP_AUDIO_ERR_OK) {
        esp_opus_enc_close(enc);
        c->ok = false;
        xTaskNotifyGive(c->notify);
        vTaskDelete(nullptr);
    }
    std::vector<int16_t> pcm(static_cast<size_t>(in_sz) / 2, 0);  // 静音样本
    std::vector<uint8_t> obuf(static_cast<size_t>(out_sz), 0);
    esp_audio_enc_in_frame_t ein = {};
    ein.buffer = reinterpret_cast<uint8_t*>(pcm.data());
    ein.len = static_cast<uint32_t>(in_sz);
    esp_audio_enc_out_frame_t eout = {};
    eout.buffer = obuf.data();
    eout.len = static_cast<uint32_t>(out_sz);
    eout.encoded_bytes = 0;
    const bool process_ok =
        (esp_opus_enc_process(enc, &ein, &eout) == ESP_AUDIO_ERR_OK && eout.encoded_bytes > 0);
    esp_opus_enc_close(enc);
    if (!process_ok) {
        ESP_LOGE("T7", "enc process failed (%u bytes)", (unsigned)eout.encoded_bytes);
        c->ok = false;
        xTaskNotifyGive(c->notify);
        vTaskDelete(nullptr);
    }
    // 构造 v3 route-2 帧：type(0=OPUS) | route(2) | payload_size(2,BE) | payload
    std::vector<uint8_t> frame;
    frame.reserve(4 + static_cast<size_t>(eout.encoded_bytes));
    frame.push_back(0);
    frame.push_back(2);
    frame.push_back(static_cast<uint8_t>((eout.encoded_bytes >> 8) & 0xFF));
    frame.push_back(static_cast<uint8_t>(eout.encoded_bytes & 0xFF));
    frame.insert(frame.end(), obuf.begin(), obuf.begin() + eout.encoded_bytes);
    c->sink->FeedFrame(reinterpret_cast<const char*>(frame.data()), frame.size(), 2);
    ESP_LOGI("T7", "fed frame len=%d", (int)frame.size());
    c->ok = true;
    xTaskNotifyGive(c->notify);
    vTaskDelete(nullptr);
}

}  // namespace

extern "C" void sleep_audio_route2_frames_decoded_and_written(void) {
    setvbuf(stdout, nullptr, _IONBF, 0);  // 实时输出，崩溃前最后一步可见
    printf("T7 睡眠音乐 route-2 帧解析→解码→写 codec（T-13/T-19）\n");

    // 帧格式置 v3（route 分发需要 v3 路由头）
    auto& ch = framework::message::MessageChannel::Instance();
    ch.SetAudioFrameVersion(framework::message::AudioFrameVersion::kV3);

    auto* codec = new board_qemu::QemuCodecDevice();
    TEST_ASSERT_NOT_NULL(codec);
    TEST_ASSERT_EQUAL(ESP_OK, codec->Init());
    ESP_LOGI("T7", "codec init ok");

    app::SleepAudioSink sink(codec, 2);  // 构造即起解码/播放任务
    TEST_ASSERT_TRUE_MESSAGE(sink.Subscribe(), "route-2 订阅失败（监听者未注册）");
    TEST_ASSERT_TRUE(sink.sub_id() > 0);
    sink.SetActive(true);  // unduck：否则 duck 路径直接丢弃入队

    // 编码 + FeedFrame 放到独立 32KB 栈任务（避开 UT 主任务栈溢出），完成后通知本任务
    T7EncodeCtx ctx{&sink, xTaskGetCurrentTaskHandle(), false};
    TaskHandle_t enc_task = nullptr;
    TEST_ASSERT_EQUAL(pdPASS, xTaskCreatePinnedToCore(t7_encode_feed_task, "t7_enc", 32768,
                                                      &ctx, 5, &enc_task, 0));
    TEST_ASSERT_NOT_NULL(enc_task);
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(2000));  // 等编码并 FeedFrame 完成
    TEST_ASSERT_TRUE_MESSAGE(ctx.ok, "route-2 帧编码/构造失败（Opus 编码链路未通）");

    vTaskDelay(pdMS_TO_TICKS(300));  // 等解码任务取出并写 codec
    ESP_LOGI("T7", "waited decoded=%u written=%u",
             (unsigned)sink.decoded_frames(), (unsigned)sink.written_samples());

    TEST_ASSERT_TRUE_MESSAGE(sink.decoded_frames() > 0,
                             "route-2 帧未解码：解析/解码链路未通（或 route 分发未生效）");
    TEST_ASSERT_TRUE_MESSAGE(sink.written_samples() > 0,
                             "解码后未写 codec：播放链路未通（QEMU patched 下应真实写 PLAY FIFO）");

    // route-2 订阅不应破坏 route-0 订阅机制（间接证据：订阅 route-0 仍成功）
    int r0 = ch.SubscribeAudio(0, [](const char*, size_t, uint8_t) {});
    TEST_ASSERT_TRUE_MESSAGE(r0 > 0, "route-2 订阅后 route-0 订阅失败：路由分发被破坏");
    if (r0 > 0) ch.UnsubscribeAudio(r0);

    sink.Shutdown();
    delete codec;
    printf("  T7 PASS：route-2 解码 %u 帧 / 写 codec %u 样本\n",
           static_cast<unsigned>(sink.decoded_frames()),
           static_cast<unsigned>(sink.written_samples()));
}

// ── T8：主题资源在位 → 背景图真实解码并呈现（T-22 / F-1 AC-9）────────────────────
// 缺口形态（本用例的存在理由）：设备端主题资源由服务端运行期下发、下载到 assets 槽位
// （T-22 落地），而**下载落盘后的呈现路径**此前无机器判定用例：出厂镜像不含任何主题包，
// 既有 T1/T6 只锁了「资源缺失 → 安全降级 / 纯时钟兜底」。本用例在运行期把一张 360×360
// 底图写入 assets 活动槽（littlefs 运行期可写，等价于「下载落盘」后的状态），驱动真实
// JPEG 解码与送显，对**送到面板的真实像素**断言：底图铺满、非兜底占位色、色调正确。
extern "C" void sleep_dial_scene_asset_present_renders_background_ac9(void) {
    printf("T8 主题资源在位 → 背景图呈现（AC-9）\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    // 写入测试底图到活动槽（等价于下载落盘后的状态）
    constexpr const char* kScenePath = "/assets/sleep/0/sleep_it.jpg";
    FILE* f = nullptr;
    {
        framework::storage::ScopedFileLock lk;
        f = fopen(kScenePath, "wb");
    }
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "测试底图写入失败（assets 运行期不可写）");
    if (f != nullptr) {
        size_t wrote = 0;
        {
            framework::storage::ScopedFileLock lk;
            wrote = fwrite(kSleepTestJpeg, 1, kSleepTestJpegSize, f);
        }
        {
            framework::storage::ScopedFileLock lk;
            fclose(f);
        }
        TEST_ASSERT_EQUAL(kSleepTestJpegSize, wrote);
    }

    auto* disp = new board_qemu::QemuDisplayDevice();
    TEST_ASSERT_NOT_NULL(disp);
    TEST_ASSERT_EQUAL(ESP_OK, disp->Init());
    if (!disp->usable()) {
        TEST_IGNORE_MESSAGE("QEMU 显示通路未就绪（无图形后端）：背景图像素断言不可达");
        return;
    }

    app::SleepDial& dial = app::SleepDial::GetInstance();
    TEST_ASSERT_TRUE_MESSAGE(dial.Init(disp), "SleepDial 装配失败（双缓冲/渲染任务）");

    // 资源在位 → 真实解码并呈现成功（与 T1 的缺失降级形成对照）
    TEST_ASSERT_TRUE_MESSAGE(dial.Show(0, "it"), "资源在位时呈现应成功（下载落盘后的呈现路径）");
    TEST_ASSERT_EQUAL_STRING("it", dial.scene().c_str());
    TEST_ASSERT_FALSE_MESSAGE(dial.clock_only(), "资源在位时不应处于纯时钟兜底态");

    dial.SetAnimating(true);
    vTaskDelay(pdMS_TO_TICKS(300));  // 等渲染任务起帧并完成送显

    uint32_t* fb = static_cast<uint32_t*>(disp->GetFramebuffer());
    TEST_ASSERT_NOT_NULL(fb);
    const int stride = disp->Width();
    TEST_ASSERT_TRUE_MESSAGE(stride >= SFX_W, "面板宽度小于表盘宽，无法按 SFX 坐标取样");

    // 底图区（文字带之外）取样：真实底图为照片、该行像素本就有细节，故不要求整行均匀；
    // 判据为「不是纯时钟兜底占位色」且「非纯黑」——即画面确由真实底图解码上屏。
    constexpr int kYbg = 100;
    bool any_not_placeholder = false;
    bool any_not_black = false;
    for (int x = 0; x < SFX_W; ++x) {
        const uint32_t px = fb[(size_t)kYbg * stride + x];
        if ((px & 0xFFFFu) != app::SleepDial::kPlaceholderBg) {
            any_not_placeholder = true;
        }
        if ((px & 0xFFFFFFu) != 0u) {
            any_not_black = true;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(any_not_placeholder, "画面仍是纯时钟兜底占位色：背景图未呈现");
    TEST_ASSERT_TRUE_MESSAGE(any_not_black, "画面为纯黑：背景图未上屏");
    // 送显计数：首帧整屏推送可能发生在取样之前，故以「总计数 > 0」判定帧确已推给面板
    TEST_ASSERT_TRUE_MESSAGE(disp->push_count() > 0, "送显计数为 0：帧未真正推给面板");

    dial.Stop();
    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");
    printf("  T8 PASS：背景图真实解码并呈现（底图区非兜底色像素存在）\n");
}

// T9（2026-11-11 渲染回归）：纯时钟兜底上屏后，主题资源到位并 Show 热替换 → 主题首帧必须
// 做整屏推送，把「上一幅画面」清干净。
// 复现根因：full_redraw_ 全屏矩形曾被 sfx_render 的「输出参数」清零语义吞掉，导致动画未覆盖的
// 画布边缘永远停在上一幅画面（实测：主题上屏后四周残留纯时钟占位蓝块）。
//
// 判据与画面颜色解耦：BlitStrip 的 RGB565→XRGB8888 输出中，R/B 只能取 8 的倍数、G 只能取 4
// 的倍数（5/6/5 位扩到 8 位），故 0xFF00FF01（G=255、B=1）这类颜色 **永远不可能** 由送显
// 写出。Show 前把面板舞台涂成该哨兵色，Show 后只要还残留一个哨兵像素，就证明整屏推送没发生。
// 这样既不受主题底图自身暗色像素干扰，也不必做颜色容差比对。
extern "C" void sleep_dial_theme_hot_swap_covers_whole_stage(void) {
    printf("T9 纯时钟兜底→主题热替换：整屏推送清除上一画面（回归）\n");
    TEST_ASSERT_EQUAL(ESP_OK, framework::storage::Storage::Init());

    // 写入完整主题包（模拟下载落盘）：底图 jpg + 场景定义 scene.json + 最小资源 fxz。
    // ★ 关键：SceneFx("it") 返回 nullptr（内置只有 fireplace/ocean/purr/cafe/forest/rain），
    //   若不注入 scene.json + fxz，Show() 里 fx_scene 会被置空 → RenderFrame 不进
    //   sfx_render 分支 → 缺陷路径完全走不到（既有 UT 全绿却漏掉本 bug 的真正原因）。
    constexpr const char* kJpgPath = "/assets/sleep/0/sleep_it.jpg";
    constexpr const char* kSceneDefPath = "/assets/sleep/0/sleep_it.scene.json";
    constexpr const char* kResPath = "/assets/sleep/0/sleep_it.fxz";
    // 单效果 SFX_GLOW（type=2），rect 仅 40×40、参数全 0：fx_glow 的 rr=p[2]²=0 会令全部
    // 像素 continue（不画），但 sfx_render 仍会 restore + add_dirty 这一小块 —— dirty 只含小矩形，
    // 因此「首帧是否整屏推送」可被哨兵色清晰区分。
    constexpr const char* kSceneDefJson =
        "{\"id\":\"ut_tiny\",\"effects\":[{\"type\":2,\"rect\":[40,40,80,80],"
        "\"p\":[0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}]}";
    // SFXZ = "SFXZ" + u32 解压长度(8) + zlib("SFXR" + u32 chunk 数 0)；sfx_res_parse 对
    // n=0 的空资源直接返回 0，足以让 LoadResources 成功，无需真实贴图。
    static constexpr uint8_t kMinSfxz[] = {
        0x53, 0x46, 0x58, 0x5A, 0x08, 0x00, 0x00, 0x00, 0x78, 0x9C, 0x0B,
        0x76, 0x8B, 0x08, 0x62, 0x00, 0x02, 0x00, 0x08, 0x34, 0x01, 0x44};
    auto write_asset = [](const char* path, const void* data, size_t len) -> bool {
        FILE* fp = nullptr;
        { framework::storage::ScopedFileLock lk; fp = fopen(path, "wb"); }
        if (fp == nullptr) return false;
        size_t n = 0;
        { framework::storage::ScopedFileLock lk; n = fwrite(data, 1, len, fp); }
        { framework::storage::ScopedFileLock lk; fclose(fp); }
        return n == len;
    };
    TEST_ASSERT_TRUE_MESSAGE(write_asset(kJpgPath, kSleepTestJpeg, kSleepTestJpegSize), "主题底图写入失败");
    TEST_ASSERT_TRUE_MESSAGE(write_asset(kSceneDefPath, kSceneDefJson, strlen(kSceneDefJson)), "场景定义写入失败");
    TEST_ASSERT_TRUE_MESSAGE(write_asset(kResPath, kMinSfxz, sizeof(kMinSfxz)), "最小资源写入失败");

    auto* disp = new board_qemu::QemuDisplayDevice();
    TEST_ASSERT_NOT_NULL(disp);
    TEST_ASSERT_EQUAL(ESP_OK, disp->Init());
    if (!disp->usable()) {
        TEST_IGNORE_MESSAGE("QEMU 显示通路未就绪（无图形后端）：像素断言不可达");
        return;
    }

    app::SleepDial& dial = app::SleepDial::GetInstance();
    TEST_ASSERT_TRUE_MESSAGE(dial.Init(disp), "SleepDial 装配失败");

    uint32_t* fb = static_cast<uint32_t*>(disp->GetFramebuffer());
    TEST_ASSERT_NOT_NULL(fb);
    const int stride = disp->Width();
    int off_x = 0, off_y = 0;
    dh_stage_rect(disp->Width(), disp->Height(), SFX_W, SFX_H, &off_x, &off_y);
    constexpr uint32_t kSentinel = 0xFF00FF01u;

    // ① 模拟主题未就绪：进入纯时钟兜底并起一帧（复现「先占位底图、后主题下来」）。
    //    随后停动画，避免渲染任务在涂哨兵色与 Show 之间插入出帧。
    dial.SetShowClock(true);
    TEST_ASSERT_TRUE_MESSAGE(dial.ShowClockOnly(), "纯时钟兜底应成功");
    dial.SetAnimating(true);
    vTaskDelay(pdMS_TO_TICKS(150));
    dial.SetAnimating(false);

    // ② 把【面板】舞台矩形涂成哨兵色，模拟「主题上屏前屏幕停在上一幅画面」。
    //    哨兵只能被 SleepDial 的 BlitStrip 逐行覆盖，别无其它写入者。
    for (int y = 0; y < SFX_H; ++y) {
        for (int x = 0; x < SFX_W; ++x) {
            fb[(size_t)(off_y + y) * stride + (off_x + x)] = kSentinel;
        }
    }

    // ③ 主题资源就位 → Show 热替换（Show 内部重新置 animating_ 并 notify 起首帧）
    TEST_ASSERT_TRUE_MESSAGE(dial.Show(0, "it"), "主题热替换应成功");
    vTaskDelay(pdMS_TO_TICKS(300));

    // ④ 断言舞台整幅哨兵被清干净：只要首帧做了整屏推送，所有哨兵都会被主题帧覆盖。
    int leftover = 0;
    for (int y = 0; y < SFX_H; ++y) {
        for (int x = 0; x < SFX_W; ++x) {
            if (fb[(size_t)(off_y + y) * stride + (off_x + x)] == kSentinel) ++leftover;
        }
    }
    printf("  T9 哨兵残留 %d / %d px\n", leftover, SFX_W * SFX_H);
    TEST_ASSERT_EQUAL_INT_MESSAGE(
        0, leftover,
        "舞台整幅残留上一画面：主题首帧未做整屏推送（full_redraw 全屏矩形被 sfx_render 清零吞掉）");

    dial.Stop();
    TEST_ASSERT_TRUE_MESSAGE(heap_caps_check_integrity_all(true), "堆完整性被破坏");
    printf("  T9 PASS：主题首帧整屏推送，上一画面无残留\n");
}

