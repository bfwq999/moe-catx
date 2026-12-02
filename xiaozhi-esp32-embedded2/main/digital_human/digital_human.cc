// digital_human.cc — 数字人的 C++ 封装（承接 framework 的 DigitalHuman 接入点）。
//
// V20（specs/digital-human design §18）：渲染内核换成**通用部件树引擎**（main/digital_human/rig）。
// 形象完全由主题资源描述驱动：本文件不出现任何部件名 / 表情名 / 换算系数，
// 只做「加载资源包 → 每帧求值 → 整帧合成 → 整帧提交」的固定编排。
//
// V20.5（REQ-25，design §19）：落屏收敛到框架 DisplayDevice 既有原语——
// PushInFlight 避让 → 引擎落自持画布 → Clear 铺设备底色 → BlitStrip 写画布矩形
// → FlushFrameRect 送显（与 clock-theme EAF 同范式）；面板像素格式 / 几何 / 送显实现全部
// 在板级 DisplayDevice 内，本文件不含任何板型常量。无显示设备或画布分配失败 → 降级。
// §19.5（2026-10-22 增量脏矩形）：静止帧跳过 + rig_render_clip 只合成变化区 +
// PresentFrame 只推脏区子矩形（嘴动 / 眨眼 / 切表情三场景），见渲染 Loop 与 PresentFrame。

#include "digital_human.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：dhuman 经 Launch，kPsramOnly 原值平移）

#include <atomic>
#include <cstdio>
#include <cstring>

// 解耦：Start 只用基类 framework::App（app.h，含 GetBoard()），不再依赖完整 app::App
// （application.h 会拖入整条应用头链）。app::App 是 framework::App 的派生类，调用方传
// app::App* 仍能隐式兼容，运行行为零变化。
#include "app.h"             // framework::App（基类完整类型，供 Start 取 GetBoard）
#include "dh_caps_alloc.h"   // 画布分配回退（PSRAM 优先 / INTERNAL|8BIT 兜底，host 可测）
#include "dh_display_gate.h" // 显示通路可用性纯判定（REQ-26 / AC-68，host 可单测）
#include "dh_load_gate.h"     // 接管水位门禁纯判定（F-12 / AC-86，host 可单测）
#include "dh_lifecycle_gate.h" // 渲染资源生命周期门禁纯判定（AC-95/96，host 可单测）
#include "dh_stage_layout.h" // 画布在面板中的居中布局纯函数（REQ-25.2）
#include "device/board.h"    // framework::Board（GetDisplay 取显示设备）
#include "device/network.h"  // framework::NetworkDevice::GetNetworkInterface（Start 注入网络接口）
#include "device/display.h"  // framework::DisplayDevice（Clear / BlitStrip / FlushFrame / PushInFlight）

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 引擎为纯 C 实现，统一以 C 链接包裹其公开头，避免 C++ name mangling 导致链接失败。
extern "C" {
#include "dh_listen_params.h"   // V21：上行聆听形态参数与施加逻辑（纯逻辑，host 可测）
#include "dh_reload_plan.h"     // 热替换决策纯逻辑（V16，design §16.8）
#include "human_command_map.h"  // V18：命令/情绪名 → 主题表情名（纯映射表）
#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"
#include "dh_mouth_driver.h"   // V21：下行嘴形驱动（延迟线 + talk:start/stop），纯逻辑模块
#include "dh_theme_state_report.h"  // T38-12：当前主题 WS 上行上报（装载/热替换成功点调用）
#include "theme_loader.h"
#include "theme_slot.h"         // 双槽路径/NVS key 纯逻辑（V15，design §15.2/§15.3）
}

#include "storage.h"            // framework::storage::Storage（NVS 活动槽持久化，V15）
#include "application.h"  // app::WithDeviceAuth（设备凭证网络接口包装，F-11）

namespace app {

static const char* kTag = "dhuman";

// 引擎逻辑画布尺寸（V20.5，design §19.2）：通用部件树引擎的整帧合成空间固定 360×360
// RGB565——这是引擎属性（RigSurface 目标），与具体面板的格式/尺寸无关。
static constexpr int kStageW = 360;
static constexpr int kStageH = 360;

// 引擎运行时（数字人单实例，故以文件级静态持有；对外接口契约不变）。
static const RigTheme* g_theme = nullptr;
static RigRule* g_rule = nullptr;
static RigScratch* g_scratch = nullptr;
// V21：下行嘴形驱动（延迟线 + voice 行为激活），抽至 dh_mouth_driver 纯逻辑模块；与 g_rule 同生命周期。
static MouthDriver* g_mouth_driver = nullptr;
// 输出延迟补偿（板相关，真机按 I2S 缓冲调）；与历史 kMouthLatencyMs 一致。
static constexpr uint32_t kMouthLatencyMs = 60;

// 送显帧计数（每成功落屏一帧 +1）：默认编译下不引入任何运行行为变化；仅 BUILD_TESTS 下
// 经 DigitalHuman::PresentFrameCountForTest 暴露给 UT，用于判定渲染任务确实在跑、修复路径
// （交还→SetPresenting(false)）后确实停止。
static std::atomic<uint32_t> g_present_frames{0};

// dhuman 渲染任务句柄（Start 时 Launch 登记，20261124_dh-unload-stuck）：仅供超时诊断
// 快照读取 eTaskState / 栈高水位，不参与任何运行时控制流。任务常驻（while(true)）不退出，
// 崩溃即整机复位重启、句柄随重启重置，不存在「任务已删句柄悬垂」的稳态。
static TaskHandle_t g_render_task_handle = nullptr;

// 超时诊断快照（20261124_dh-unload-stuck）：交还等待超 5s 时随限流 WARN 打印渲染任务
// 状态，区分卡点——eBlocked=卡板级送显互斥 / esp_lcd 事务（LockFrame portMAX_DELAY，
// 递归互斥无优先级继承）；eReady/eRunning=被饿死或长帧；句柄空=任务从未创建。
static void LogRenderTaskState() {
    if (g_render_task_handle == nullptr) {
        ESP_LOGW(kTag, "渲染任务诊断：句柄为空（任务从未创建）");
        return;
    }
    const eTaskState st = eTaskGetState(g_render_task_handle);
    const char* st_name =
        (st == eRunning)   ? "Running"   :
        (st == eReady)     ? "Ready"     :
        (st == eBlocked)   ? "Blocked"   :
        (st == eSuspended) ? "Suspended" :
        (st == eDeleted)   ? "Deleted"   : "Unknown";
    const UBaseType_t hwm_words = uxTaskGetStackHighWaterMark(g_render_task_handle);
    ESP_LOGW(kTag, "渲染任务诊断：状态=%s 栈高水位=%u 字节",
             st_name, static_cast<unsigned>(hwm_words * sizeof(StackType_t)));
}

DigitalHuman::DigitalHuman() = default;
DigitalHuman::~DigitalHuman() = default;

bool DigitalHuman::Active() { return active_; }

void DigitalHuman::PlayByName(const char* text) {
    if (!active_ || text == nullptr || g_rule == nullptr) return;
    // 说话指令：叠加嘴部序列驱动（主题声明的 talk 驱动器；主题未声明则命令不存在，安全忽略）。
    // 20261030：human speak 须真正驱动嘴型（帮助文字承诺「非音量同步的说话口型」）。talk:start
    // 仅激活 voice（audio 型）行为，而命令路径不接真实音频流，故另置 speak_anim_ 标志，由渲染
    // Loop 每帧经 TickSpeakAnimation 注入合成 RMS 包络，使嘴随合成节奏开合（见下方 tick 实现）。
    if (std::strcmp(text, "speak") == 0 || std::strcmp(text, "talk") == 0) {
        // 注：talk 是 rig **命令**名（talk:start / talk:stop），真正的驱动器行为 id 是 voice
        // （theme.json：talk:start → behavior voice / action start）。toggle 须查 voice 行为是否
        // 激活——查 "talk" 恒为 false（无该行为），会导致 speak 永远只 start、无法关闭。
        if (rig_rule_is_active(g_rule, "voice")) {
            rig_rule_command(g_rule, "talk:stop");
            speak_anim_ = false;
            printf("[dhuman] speak off（停止说话口型）\n");
        } else {
            rig_rule_command(g_rule, "talk:start");
            speak_anim_ = true;
            speak_t_ms_ = 0.0;
            printf("[dhuman] speak on（叠加说话口型，非音量同步）\n");
        }
        return;
    }
    if (std::strcmp(text, "speakon") == 0 || std::strcmp(text, "talkon") == 0) {
        rig_rule_command(g_rule, "talk:start");
        speak_anim_ = true;
        speak_t_ms_ = 0.0;
        return;
    }
    if (std::strcmp(text, "speakoff") == 0 || std::strcmp(text, "talkoff") == 0) {
        rig_rule_command(g_rule, "talk:stop");
        speak_anim_ = false;
        return;
    }
    // V18（REQ-19.4）：上层映射已产出**主题表情名**（HAPPY / WINK / …），
    // 直接交给运行时按名播放；未知名会被 rig_rule_play 拒绝（返回 false，
    // 不再是"静默无效"），调用方上层（REPL/服务端）仍按既有契约处理。
    if (!rig_rule_play(g_rule, text, nullptr)) {
        ESP_LOGW(kTag, "play 未命中主题表情：%s", text);
    } else {
        ESP_LOGI(kTag, "play %s", text);
    }
}

void DigitalHuman::TickSpeakAnimation(double dt_ms) {
    if (!speak_anim_ || g_rule == nullptr) return;
    speak_t_ms_ += dt_ms;
    // 非音量同步的说话口型：正弦包络（dh_speak_synth_rms）驱动 voice 行为（audio 型）的
    // MouthShape 开合度。命令路径不接真实音频流，故用合成包络使嘴随合成节奏开合。
    const double rms = dh_speak_synth_rms(speak_t_ms_);
    rig_rule_feed_audio(g_rule, rms, dt_ms);
}

void DigitalHuman::ResetBase() {
    if (!active_) return;
    // V20：引擎每帧整帧合成，不存在"底图残留"问题；保留标记仅为兼容既有调用语义
    // （接管边沿由渲染 Loop 在下一次送显避让后强制重画一帧）。
    base_dirty_ = true;
}

// 渲染任务：固定节拍 → 引擎求值 → 增量合成（脏区）→ 脏区提交（design §19.4/§19.5）。
// 仅在「接管画面」(presenting_) 时全速渲染；否则低频空转（仅轮询接管标志），避免 prio 3
// 持续占用 core0 饿死其它 prio 2 任务与系统任务。
// 另：面板帧缓冲由本任务与板级送显任务共享——每次写入前须避让「送显在途」，否则并发读写撕裂。
void dhuman_render_task(void* arg) {
    DigitalHuman* self = static_cast<DigitalHuman*>(arg);
    bool first_frame = true;
    unsigned push_wait_ms = 0;
    static uint32_t fps_frames_ = 0;     // 渲染帧率诊断：实际送显帧计数（每 5s 一报）
    static uint32_t fps_skip_ = 0;       // 静止跳过帧计数（design §19.5 ①，诊断增量收益）
    static uint64_t fps_dirty_px_ = 0;   // 送显帧脏区像素累计（诊断平均脏区，design §19.5 ②）
    static int64_t fps_t0_us_ = 0;       // 上次报帧率的时间戳
    static bool s_compose_failed = false; // 合成失败标志（失败/恢复各一条日志，避免刷屏）
    int64_t last_push_warn_us = 0;   // 送显避让 WARN 限流（2026-10-14，5s 一条）
    constexpr unsigned kMaxPushWaitMs = 300;  // 送显避让上限：超时即降级照常渲染
    // 帧预算：原 100ms（≈10fps）口型过卡；音频任务优先级(8)高于本 Loop(3)，不会因提速被饿死，
    // 故收紧到 40ms（≈25fps）以让嘴型顺滑（design §19.4 优化）。
    constexpr int kFrameBudgetMs = 40;
    int64_t last_tick_us = esp_timer_get_time();
    while (true) {
        if (!self->ShouldRender()) {
            self->render_idle_.store(true, std::memory_order_release);  // 已停渲染、不访问任何缓冲
            // 交还进行中（非阻塞 Unload 标记）：本任务已空闲、确认不再访问任何缓冲 → 轻量释放
            // （长驻形态：只清 LRU 展开缓存，压缩流/结构/画布/运行时保留驻留），随后触发交还
            // 完成回调。释放发生在渲染任务上下文、严格在「已空闲」之后，杜绝 use-after-free，
            // 也避免阻塞 esp_timer 等调用方。
            // 栈域红线（2026-11-05）：本任务栈在 PSRAM，cb 只可投递事件等纯内存动作，
            // 恢复前台等会读 littlefs 的动作必须转交片内栈任务，否则关 cache 断言复位。
            // ReleaseVolatile 同为纯内存动作（rig_theme_evict_pixel_cache），PSRAM 栈上安全。
            if (self->unloading_.load(std::memory_order_acquire)) {
                self->ReleaseVolatile();
                if (self->release_done_cb_ != nullptr) {
                    void (*cb)(void*) = self->release_done_cb_;
                    void* arg = self->release_done_arg_;
                    self->release_done_cb_ = nullptr;
                    self->release_done_arg_ = nullptr;
                    cb(arg);
                }
            }
            vTaskDelay(pdMS_TO_TICKS(200));  // 空闲：不渲染、不抢 CPU
            continue;
        }
        // 毒态自愈（20261124_dh-unload-stuck）：unloading_ 为真但 ShouldRender() 为真——
        // 说明一次新接管在「交还标记置位后、渲染任务回到空闲分支前」重新生效了 presenting_
        // （EnsureLoaded 幂等早退后 SetPresenting(true) 重申），渲染任务不会再进空闲分支，
        // 该标记将永远无人清理 → 后续 EnsureLoaded 等待分支死等（moe 真机 WARN 刷屏）。
        // 此时本次交还已作废：仅清标记，不执行轻量释放（展开缓存保留反而利于本次接管）、
        // 不触发交还完成回调（接管进行中恢复前台是错误语义）。
        if (self->unloading_.load(std::memory_order_acquire)) {
            self->unloading_.store(false, std::memory_order_release);
            ESP_LOGW(kTag, "交还标记作废：接管已在交还窗口内重新生效（毒态自愈，跳过轻量释放与前台恢复回调）");
        }
        self->render_idle_.store(false, std::memory_order_release);  // 即将渲染，可能访问画布/运行时
        // 关键同步（2026-10-09 花屏修复 + 2026-10-10 冻结修复）：送显在途时避让，但**有上限**，
        // 否则无图形消费者时画面会被永久冻结——宁可偶发撕裂，也不停画。
        if (self->display_device() != nullptr && self->display_device()->PushInFlight()) {
            if (push_wait_ms < kMaxPushWaitMs) {
                push_wait_ms += 3;
                vTaskDelay(pdMS_TO_TICKS(3));
                continue;
            }
            const int64_t warn_now = esp_timer_get_time();
            if (warn_now - last_push_warn_us > 5 * 1000 * 1000) {
                printf("[dhuman] WARN: 送显在途超 %ums，降级为不同步渲染（可能偶发撕裂，但停止冻结）\n",
                       kMaxPushWaitMs);
                last_push_warn_us = warn_now;
            }
            push_wait_ms = 0;
        } else {
            push_wait_ms = 0;
        }
        // 底图待重画标记（接管/重置时置位）：增量渲染下必须强制整帧重画，故取走并纳入 need_full。
        const bool base_dirty_pending = self->TakeBaseDirty();

        const int64_t t0 = esp_timer_get_time();
        // 引擎按真实经过时间推进（上限 500ms，避免长时挂起后一次性跳变）
        double dt_ms = static_cast<double>(t0 - last_tick_us) / 1000.0;
        if (dt_ms < 0) dt_ms = 0;
        if (dt_ms > 500.0) dt_ms = 500.0;
        last_tick_us = t0;
        // 20261030：human speak 自播放说话口型（非音量同步）——渲染帧内注入合成 RMS 包络
        // 驱动 voice 行为，使嘴随合成节奏开合（命令路径不接真实音频流，故不走 OnDownlinkAudio）。
        self->TickSpeakAnimation(dt_ms);
        const double* values = rig_rule_update(g_rule, dt_ms);
        // 画布为自持运行时内存（V20.5，design §19.2）：引擎合成落这里，不碰面板帧缓冲。
        uint16_t* stage = self->stage();
        if (stage == nullptr) {
            vTaskDelay(pdMS_TO_TICKS(50));  // 画布不可用：降级空转，不崩
            continue;
        }
        // ③ 增量脏矩形（design §19.5）：首帧 / 接管清底 / 底图待重画 → 整帧；
        // 否则 rig_render_clip 按相邻帧部件变化自动定脏区，只合成+量化变化区。
        const bool need_full = first_frame || self->need_clear_ || base_dirty_pending;
        RigSurface surf;
        surf.pixels = stage;
        surf.width = kStageW;
        surf.height = kStageH;
        surf.stride_bytes = kStageW * static_cast<int>(sizeof(uint16_t));
        surf.format = RIG_FMT_RGB565_LE;
        RigClipRect dirty{};
        const int drawn = rig_render_clip(g_theme, g_scratch, values, &surf, nullptr, need_full, &dirty);
        if (drawn < 0) {
            // 合成失败（入参非法 / 累积缓冲 acc 分配失败）：**不再静默跳过**——
            // 此前 rig_render_clip 的两个早退分支既不写 out_dirty 又不返回失败值，调用方按
            // 「静止帧」处理，于是每帧都跳过送显：屏幕永远没有数字人，且**没有任何告警**
            // （真机 175C 现场：接管日志齐全但首帧永不提交）。失败时 out_dirty 由引擎置零，
            // 本帧自然走「静止跳过」不送显；此处只做失败/恢复各一条日志（避免刷屏）。
            if (!s_compose_failed) {
                ESP_LOGE(kTag, "合成失败（rig_render_clip=%d）：本帧不送显，画面保持上一帧", drawn);
                s_compose_failed = true;
            }
        } else if (s_compose_failed) {
            ESP_LOGI(kTag, "合成已恢复");
            s_compose_failed = false;
        }
        // ① 静止帧跳过：内部脏区为空（无补间 / 无 pulse / 无口型驱动）→ 不提交、不送显。
        if (dirty.w <= 0 || dirty.h <= 0) {
            ++fps_skip_;
        } else {
            // ② 脏区送显：只把变化区写入面板居中布局对应区域并推该子矩形。
            self->PresentFrame(dirty.x0, dirty.y0, dirty.x0 + dirty.w, dirty.y0 + dirty.h);
            if (first_frame) {
                first_frame = false;
                printf("[dhuman] render loop: 首帧已提交（接管渲染开始）\n");
            }
        }
        // 渲染帧率诊断（5s 一报，便于确认增量优化生效；无图形消费者时仍会触发，属预期）。
        // fps 只计「实际送显帧」；静止帧被 ① 跳过、单列计数；均脏区量化 ② 的送显缩减。
        if (dirty.w > 0 && dirty.h > 0) {
            ++fps_frames_;
            fps_dirty_px_ += static_cast<uint64_t>(dirty.w) * static_cast<uint64_t>(dirty.h);
        }
        if (fps_t0_us_ == 0) fps_t0_us_ = t0;
        else if (t0 - fps_t0_us_ >= 5000000) {
            const double fps = fps_frames_ * 1000000.0 / static_cast<double>(t0 - fps_t0_us_);
            const unsigned long long avg_dirty = fps_frames_ ? fps_dirty_px_ / fps_frames_ : 0;
            printf("[dhuman] 渲染统计: ≈%.1f fps（送显 %lu 帧，均脏区 ≈%llupx²/满舞台 %upx²/静止跳过 %lu 帧/%.1fs，帧预算 %ums）\n",
                   fps, static_cast<unsigned long>(fps_frames_), avg_dirty,
                   static_cast<unsigned>(kStageW * kStageH),
                   static_cast<unsigned long>(fps_skip_),
                   (t0 - fps_t0_us_) / 1000000.0, kFrameBudgetMs);
            fps_t0_us_ = t0;
            fps_frames_ = 0;
            fps_skip_ = 0;
            fps_dirty_px_ = 0;
        }
        const int64_t sleep_us = (t0 + kFrameBudgetMs * 1000) - esp_timer_get_time();
        if (sleep_us > 1000) {
            vTaskDelay(pdMS_TO_TICKS(sleep_us / 1000));
        } else {
            vTaskDelay(1);
        }
    }
}

// 落屏一帧（V20.5 design §19.4 + §19.5 增量脏矩形）：入参为 stage_ 逻辑坐标脏区矩形
// （开区间端点，由 rig_render_clip 的 out_dirty 给出）。need_clear_ 置位（接管首帧）时
// 先整屏 Clear 铺边框并退化为整舞台推送；否则只把脏区抠成紧凑缓冲，BlitStrip 到面板居中
// 布局对应区域、FlushFrameRect 仅推该子矩形——送显数据量随脏区缩小（嘴动 / 眨眼远小于
// 360² 舞台），直接缩短 QEMU 总线忙等（rgb_qemu_draw_bitmap 自旋）时长。舞台含中性底图
// 完全不透明、脏区外画面跨帧稳定，偶发撕裂下一帧自愈；与 clock-theme EAF 同原语。
void DigitalHuman::PresentFrame(int dx0, int dy0, int dx1, int dy1) {
    if (disp_ == nullptr || stage_ == nullptr) return;
    int rx = 0, ry = 0;
    dh_stage_rect(disp_->Width(), disp_->Height(), kStageW, kStageH, &rx, &ry);
    // 首帧需要**整帧**送显一次：Clear() 把整屏（含舞台外的边框）铺成设备底色，
    // 若只推舞台子矩形，边框区域会残留上一位主人（时钟画面）的像素。
    // 20261101 真机修复：此前本函数恒走 FlushFrameRect，而 175C 板未覆写该入口
    // → 退化为整屏 FlushFrame()，于是**每个增量脏区帧**都整屏送显 434KB（单帧 50~150ms，
    // 远超 40ms 帧预算），并与时钟渲染任务并发把 panel_io 事务池打乱 → 双方卡死、
    // 首帧永不提交（真机表现：接管日志齐全但屏幕无猫）。现在板级支持子矩形送显，
    // 增量帧只推变化区，只有首帧推整帧。
    bool full_flush = false;
    if (need_clear_) {            // 仅首帧整屏清底（铺边框），之后由不透明舞台覆盖
        disp_->Clear();
        need_clear_ = false;
        dx0 = 0; dy0 = 0; dx1 = kStageW; dy1 = kStageH;   // 清屏帧必须整舞台重绘，否则边框外残留
        full_flush = true;
    }
    // 脏区钳制到舞台内（开区间端点）。
    if (dx0 < 0) dx0 = 0;
    if (dy0 < 0) dy0 = 0;
    if (dx1 > kStageW) dx1 = kStageW;
    if (dy1 > kStageH) dy1 = kStageH;
    if (dx1 <= dx0 || dy1 <= dy0) return;   // 空脏区（正常由渲染 Loop 内部脏区判定拦下，双保险）
    // BlitStrip 源要求紧凑矩形（内部按 cols=x2-x1 逐行读）：整舞台直接传 stage_；
    // 否则把脏区从 stage_（行跨距 360）抠成 w×h 紧凑缓冲，再写面板对应区域。
    // clip_buf_ 分配失败（极端内存不足）时退化为整舞台推送：正确优先于优化。
    if (clip_buf_ == nullptr) {
        dx0 = 0; dy0 = 0; dx1 = kStageW; dy1 = kStageH;
        full_flush = true;   // 退化为整舞台推送时同样需要整帧送显（否则边框残留旧画面）
    }
    const uint16_t* src;
    if (dx0 == 0 && dy0 == 0 && dx1 == kStageW && dy1 == kStageH) {
        src = stage_;
    } else {
        // BlitStrip 源要求紧凑矩形（内部按 cols=x2-x1 逐行读）：把脏区从 stage_（行跨距 360）
        // 抠成 w×h 紧凑缓冲（PSRAM，单渲染任务访问无并发），再写面板居中布局对应区域。
        const int w = dx1 - dx0;
        const int h = dy1 - dy0;
        for (int y = 0; y < h; ++y) {
            std::memcpy(clip_buf_ + static_cast<size_t>(y) * w,
                        stage_ + static_cast<size_t>(dy0 + y) * kStageW + dx0,
                        sizeof(uint16_t) * static_cast<size_t>(w));
        }
        src = clip_buf_;
    }
    disp_->BlitStrip(rx + dx0, ry + dy0, rx + dx1, ry + dy1, src);
    if (full_flush) {
        disp_->FlushFrame();     // 首帧：整帧送显（边框一并换成新底色）
    } else {
        disp_->FlushFrameRect(rx + dx0, ry + dy0, rx + dx1, ry + dy1);  // 仅推脏区子矩形
    }
    g_present_frames.fetch_add(1, std::memory_order_relaxed);
}

bool DigitalHuman::SetPresenting(bool on) {
    if (on && !presenting_) {
        // 接管边沿：重量级资源按需加载（首入时分配画布 + 加载主题 + 建运行时）。
        // 加载失败则保持未接管（降级为无渲染），不置 presenting_，避免渲染 Loop 拿到空画布。
        // 返回 false 让上层回滚已经施加到前台的动作（暂停 / 交还重资源）——否则前台停刷、
        // 数字人又不出画，屏幕冻结在最后一帧（20261026 修复，specs/digital-human F-7 降级口径：
        // 降级为无渲染不得阻断其他功能）。
        if (!EnsureLoaded()) {
            ESP_LOGW(kTag, "接管失败：数字人资源加载失败（降级为无渲染）");
            return false;
        }
        need_clear_ = true;   // 接管首帧整屏清底铺边框（design §19.4 优化）
    }
    presenting_ = on;
    return true;
}

void DigitalHuman::OnSpeechActivity(bool speaking) {
    if (!active_ || g_rule == nullptr || g_mouth_driver == nullptr) return;
    // V10→V20→V21：仅**下行**（服务端播报）走这里，经 MouthDriver 驱动主题的 voice 行为
    // （audio 型，连续 RMS → MouthShape 开合度）。上行改走 OnUplinkSpeechActivity（聆听呈现）。
    mouth_driver_set_speaking(g_mouth_driver, speaking);
}

void DigitalHuman::OnDownlinkAudio(float rms, uint32_t dt_ms) {
    if (!active_ || g_rule == nullptr || g_mouth_driver == nullptr) return;
    // 输出延迟补偿（kMouthLatencyMs）由 MouthDriver 内部延迟线承担：把能量推迟到样本离开
    // DAC 时才喂 rig 的 voice 行为，使嘴在声音被听到时才开（消除恒定提前量，design §12.11）。
    // 与 OnSpeechActivity(talk:start/stop) 配合：二值激活 voice 行为，连续 RMS 驱动其开合度。
    mouth_driver_feed_audio(g_mouth_driver, static_cast<double>(rms), static_cast<double>(dt_ms));
}

void DigitalHuman::OnUplinkSpeechActivity(bool speaking) {
    if (!active_ || g_rule == nullptr) return;
    // 上行语音活动 ⇒ 叠加/清除聆听形态参数（参数名与施加逻辑在纯逻辑模块
    // dh_listen_params，host 可单测）；手动值覆盖在表情补间与驱动器之后求值，故不会
    // 改写当前情绪表情；主题未声明的参数逐项静默无效（AC-67 降级为无聆听反应）。
    dh_listen_apply(g_rule, speaking ? 1 : 0);
}

// 注：此处原有一份同名的手动延迟线实现（mouth_delay_* + rig_rule_feed_audio），与上方
// MouthDriver 版本重复定义导致编译失败。保留 MouthDriver 版本（延迟线已内建，见上方注释），
// 手动延迟线成员暂不使用。

/* 释放并置空引擎全局运行时指针（20261109_dh-render-uaf / AC-96）。
 * 顺序固定：mouth 驱动 → scratch → rule → 最后把 g_theme 置空，保证任何时刻其它任务
 * （音频 / 消息回调）经判空早退，不会拿到半释放的 rule。调用方必须先停呈现、确认
 * 渲染任务空闲，并持有 rebuild_busy_ 互斥；不得在渲染帧内调用。 */
static void ReleaseRuntimeGlobals() {
    if (g_mouth_driver != nullptr) { mouth_driver_free(g_mouth_driver); g_mouth_driver = nullptr; }
    if (g_scratch != nullptr) { rig_scratch_free(g_scratch); g_scratch = nullptr; }
    if (g_rule != nullptr) { rig_rule_free(g_rule); g_rule = nullptr; }
    g_theme = nullptr;
}

/* 装载/重建互斥的作用域守卫：任何 return 都自动释放 busy，避免失败路径永久忙拒。 */
struct LifecycleBusyGuard {
    std::atomic<bool>& flag;
    explicit LifecycleBusyGuard(std::atomic<bool>& f) : flag(f) {}
    ~LifecycleBusyGuard() { flag.store(false, std::memory_order_release); }
};

/** 建立引擎运行时（主题 → rule + scratch）。失败返回 false 并释放半建状态。 */
static bool BuildRuntime() {
    ReleaseRuntimeGlobals();   // 热替换路径：先释放并置空旧运行时，杜绝悬空 g_theme
    g_theme = theme_current();
    if (g_theme == nullptr) return false;
    g_rule = rig_rule_new(g_theme);
    if (g_rule == nullptr) { ReleaseRuntimeGlobals(); return false; }
    g_scratch = rig_scratch_new(g_theme);
    if (g_scratch == nullptr) { ReleaseRuntimeGlobals(); return false; }
    // 绑定 mouth 驱动（voice 行为由主题声明；未声明时驱动静默无效）。
    g_mouth_driver = mouth_driver_new(g_rule, kMouthLatencyMs);
    if (g_mouth_driver == nullptr) { ReleaseRuntimeGlobals(); return false; }
    return true;
}

void DigitalHuman::Start(framework::App* app) {
    active_ = false;
    loaded_ = false;
    app_ = app;

    // V20.5（REQ-25，design §19.1）：显示通路 = 框架 DisplayDevice 既有原语，无自建后端。
    // 可用性判定（REQ-26 / AC-68，20261024_dh-realhw-render）：只要求框架提供了显示设备——
    // 渲染落自持画布、落屏只经 Clear/BlitStrip/FlushFrameRect，不直取面板帧缓冲，故「帧缓冲
    // 直取通道是否暴露」不参与判定（旧口径曾查 GetFramebuffer() != nullptr，随 V20.5 直写后端
    // dh_display_qemu 删除而失效；board-moe AC-12 契约恒不暴露直取，旧口径致其启动即降级）。
    // 判定抽至 dh_display_gate.h 纯函数（零依赖，host 可单测锁口径）。
    framework::DisplayDevice* disp = nullptr;
    if (app != nullptr && app->GetBoard() != nullptr) {
        disp = app->GetBoard()->GetDisplay();
    }
    if (!dh_display_available(disp != nullptr)) {
        ESP_LOGE(kTag, "无可用显示设备（框架 DisplayDevice 缺失），数字人降级为无渲染");
        return;
    }
    disp_ = disp;

    // 内存预算（20261110_dh-resident-load 口径换代）：懒展开 + 门禁右尺寸化后主题稳态占用
    // ≈2.0MB（压缩流 1.16 + 结构/运行时 0.3 + 画布 0.52），8MB PSRAM 上与时钟皮肤（1.3MB）
    // 可共存——主题资源由开机预装载（kBootComplete → kDigitalHumanPreload → 片内栈任务执行
    // EnsureLoaded）长驻内存，消除每次唤起的重装载；水位门禁不过时回退「首次接管时装载」
    // 的旧延迟语义（EnsureLoaded 失败仅告警）。渲染任务在此创建一次并常驻：未接管
    // （ShouldRender()==false）时 200ms 空转、不访问画布。
    // 任务栈指定 SPIRAM 能力（片内堆余量常低于 8KB）；经统一门面 Launch（kPsramOnly，仅 PSRAM 不回退）
    framework::task::TaskSpec dhuman_spec{"dhuman", 32768, 3, 1,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(dhuman_spec, dhuman_render_task, this, &g_render_task_handle)) {
        ESP_LOGE(kTag, "渲染任务创建失败（PSRAM 栈亦不足），数字人降级为无渲染");
        disp_ = nullptr;
        return;
    }
    ESP_LOGI(kTag, "数字人已就绪（主题资源开机长驻装载；水位不足时回退首次接管装载）");
}

bool DigitalHuman::EnsureLoaded() {
    // 进行中的交还（unloading_==true）：渲染任务尚未真正释放，loaded_ 仍为真但内存正被释放。
    // 必须先等其完成再决定装载，否则会误判「已装载」并发起新装载 → NO_MEM 降级 / 并发踩内存。
    // 此等待发生在接管路径（app 任务 / 状态迁移任务上下文），不会阻塞 esp_timer 任务。
    if (unloading_.load(std::memory_order_acquire)) {
        const int64_t w0 = esp_timer_get_time();
        int64_t last_diag_us = 0;   // 限流基准（20261124_dh-unload-stuck：5s 一条，旧实现超时后每 10ms 刷屏）
        while (unloading_.load(std::memory_order_acquire)) {
            const int64_t now = esp_timer_get_time();
            if (now - w0 > 5000000 && now - last_diag_us > 5000000) {
                last_diag_us = now;
                // 附三标志快照：presenting=true 即「毒态」（接管已在交还窗口内重申，渲染任务
                // 会经毒态自愈清标记）；presenting=false 且渲染任务 Blocked → 候选②（卡板级
                // 送显互斥 / esp_lcd 事务，见 LogRenderTaskState 诊断）。
                ESP_LOGW(kTag, "EnsureLoaded：交还 5s 未完成（继续等待，避免并发装载踩内存）"
                               " presenting=%d render_idle=%d rebuild_busy=%d",
                         static_cast<int>(presenting_),
                         static_cast<int>(render_idle_.load(std::memory_order_acquire)),
                         static_cast<int>(rebuild_busy_.load(std::memory_order_acquire)));
                LogRenderTaskState();
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    // AC-95（20261109_dh-render-uaf）：「判忙 + 置忙」串行化整个装载过程。
    // 旧实现仅用普通 bool loaded_ 做幂等：两个任务同时接管会双双通过检查 → 两次
    // theme_load_file()，第二次的 theme_unload() 释放第一次刚挂上的主题，而 g_theme
    // 仍指向它 → 渲染帧 use-after-free（QEMU 日志两次 loaded + LoadProhibited）。
    if (rebuild_busy_.exchange(true, std::memory_order_acq_rel)) {
        const int64_t w0 = esp_timer_get_time();
        while (rebuild_busy_.load(std::memory_order_acquire)) {
            if (esp_timer_get_time() - w0 > 5000000) {
                ESP_LOGW(kTag, "EnsureLoaded：并发装载 5s 未完成，本次接管降级（不重复装载）");
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        return loaded_ ? active_ : false;   // 不复位别人的 busy，按幂等语义给结果
    }
    LifecycleBusyGuard busy_guard(rebuild_busy_);
    if (loaded_) return active_;   // 互斥内的幂等早退：并发接管只装载一次
    if (disp_ == nullptr) {
        ESP_LOGE(kTag, "无可用显示设备，无法加载数字人资源");
        return false;
    }

    // 水位前置检查（20261108 接管门禁右尺寸化，design §10 / AC-86）：流式逐素材装载
    // （AC-70）单素材展开峰值仅 518400B，真实失效模式是「总量不足」（design §8 预言）
    // 而非「连续块不足」；旧门禁 kLoadFloor=2200KB 要求「最大连续块 ≥ 整工作集」是整包
    // 一次性驻留时代的过期不变量，与流式装载口径错配——真机第二次接管（空闲 5.39MB /
    // 最大块 2.13MB）仅差 ~24KB 即被拒，数字人第二次唤醒不出画。改为总量底线 +
    // 连续块底线双判（纯函数 dh_load_gate.h），两道同时满足才放行；诊断日志同时打印
    // 空闲 / 最大块与两道底线，便于真机区分是哪道不足。
    const size_t free_now = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    const size_t largest_now = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
    if (!app::dh_load_water_ok(free_now, largest_now)) {
        ESP_LOGW(kTag, "PSRAM 水位不足，数字人接管暂缓（空闲=%zu 最大连续块=%zu < 总量底线 %zu / 连续块底线 %zu）"
                       "——待前台资源交还后重试即可",
                 free_now, largest_now,
                 (size_t)app::kLoadTotalFloor, (size_t)app::kLoadContigFloor);
        return false;
    }

    // 失败清理：归还已分配的画布，避免半建态泄漏（下次接管重试可重新分配）。
    auto release_buffers = [this]() {
        if (clip_buf_ != nullptr) { heap_caps_free(clip_buf_); clip_buf_ = nullptr; }
        if (stage_ != nullptr) { heap_caps_free(stage_); stage_ = nullptr; }
    };

    // AC-95：重分配前先归还旧画布，杜绝覆盖式泄漏（日志 PSRAM 4365472→3758216）。
    release_buffers();

    // V20.5（design §19.2）：画布自持——引擎整帧合成的写目标，PSRAM 优先、INTERNAL|8BIT 兜底
    // （分配策略与回退路径同 dh_caps_alloc 既有 host 用例，T-UT6）。
    stage_ = static_cast<uint16_t*>(dh_caps_alloc(
        heap_caps_malloc, sizeof(uint16_t) * kStageW * kStageH,
        MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT));
    if (stage_ == nullptr) {
        ESP_LOGE(kTag, "画布分配失败（%zuB，PSRAM/INTERNAL 均不足），数字人降级为无渲染",
                 sizeof(uint16_t) * kStageW * kStageH);
        return false;
    }
    // 紧凑脏区缓冲（design §19.5）：BlitStrip 源要求紧凑矩形，把 stage_ 脏区抠进来再写面板；
    // 与 stage_ 同分配策略（PSRAM 优先，勿放内部 DRAM .bss）。分配失败不致命：退化为整舞台推送。
    clip_buf_ = static_cast<uint16_t*>(dh_caps_alloc(
        heap_caps_malloc, sizeof(uint16_t) * kStageW * kStageH,
        MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT));
    if (clip_buf_ == nullptr) {
        ESP_LOGW(kTag, "紧凑脏区缓冲分配失败，落屏退化为整舞台推送（功能不受影响）");
    }
    std::memset(stage_, 0, sizeof(uint16_t) * kStageW * kStageH);

    // V15/V16：向主题更新器注入板级网络接口（供 `human update` / 服务端 xiaozhi 下发）。
    if (app_ != nullptr && app_->GetBoard() != nullptr) {
        framework::NetworkDevice* net = app_->GetBoard()->GetNetwork();
        if (net != nullptr) {
            ThemeUpdater::SetNetworkInterface(app::WithDeviceAuth(net));  // F-11
        }
    }

    // V15（REQ-12~14，design §15.3）：主题包唯一来源 = assets 分区 A/B 双槽。
    int32_t slot = DH_SLOT_A;
    auto& nvs = framework::storage::Storage::nvs();
    if (nvs.GetInt<int32_t>(DH_SLOT_NVS_KEY, &slot) != ESP_OK) {
        slot = DH_SLOT_A;  // 无记录 = 出厂首次启动
    }
    slot = dh_slot_normalize(slot);

    char path[128] = {0};
    esp_err_t te = ESP_FAIL;
    dh_slot_path(slot, path, sizeof(path));
    te = theme_load_file(path);
    if (te != ESP_OK) {
        const int standby = dh_slot_standby(slot);
        ESP_LOGW(kTag, "DH XIAOZHI active slot %d unavailable(%s), fallback %d",
                 slot, esp_err_to_name(te), standby);
        dh_slot_path(standby, path, sizeof(path));
        te = theme_load_file(path);
        if (te != ESP_OK) {
            // 诊断埋点（20261026）：双槽皆败时报出此刻的 PSRAM 余量。注意此刻 stage_/clip_buf_
            // 仍被持有（随后才 release_buffers），故该快照是「含画布」的真实占用口径。
            ESP_LOGE(kTag, "主题加载失败时 PSRAM 空闲=%u 最大连续块=%u（含画布 2×%u 字节）",
                     static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                     static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)),
                     static_cast<unsigned>(sizeof(uint16_t) * kStageW * kStageH));
            ESP_LOGE(kTag, "DH XIAOZHI both slots unavailable, degraded (%s / %s)",
                     esp_err_to_name(te), theme_last_error());
            release_buffers();
            return false;
        }
        if (nvs.SetInt<int32_t>(DH_SLOT_NVS_KEY, standby) != ESP_OK) {
            ESP_LOGW(kTag, "DH XIAOZHI rollback persist failed (slot=%d)", standby);
        }
        ESP_LOGW(kTag, "DH XIAOZHI rollback persisted slot=%d", standby);
        slot = standby;
    }
    ESP_LOGI(kTag, "DH XIAOZHI slot=%d id=%s", slot, theme_loaded_id() ? theme_loaded_id() : "?");
    // 诊断：主题常驻 PSRAM 后剩余容量，供排查其它大块资源分配失败（时钟皮肤 EAF）。
    ESP_LOGI(kTag, "PSRAM 空闲=%u 最大连续块=%u",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));

    // 懒展开预算（20261102_dh-lazy-pixel / AC-83）：装载后按实测空闲 PSRAM 动态设定
    // 像素展开缓存预算——工作集越大、跨帧重展开越少（渲染更平滑），同时给落屏/其它
    // 大块留余量、并钳制上限。展开只碰 RAM（压缩流已常驻）、不读 flash，故渲染任务
    // （PSRAM 栈）上安全。budget 属主题内部可变记账，theme_current() 的 const 仅约束外部。
    if (RigTheme* th = const_cast<RigTheme*>(theme_current())) {
        const size_t free_psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        const size_t canvas =
            sizeof(uint16_t) * kStageW * kStageH * (clip_buf_ != nullptr ? 2 : 1);
        const size_t margin = 1024u * 1024u;   // 给落屏 / 其它大块留 1MB 余量
        // 内存紧张（free ≤ canvas+margin）时回落到**小**预算，而非 2MB 默认——物理可用已不足以
        // 支撑大缓存，回落 2MB 只会让缓存无界膨胀直到分配失败（2026-11-03「连续切表情后底图
        // 变黑」复盘：装载后 PSRAM 空闲仅 207KB，预算却取了 2MB 默认值）。256KB 下限保底
        // 「底图+眼嘴」小工作集可驻留，超出部分靠 LRU 淘汰 + 渲染侧两阶段取像兜底。
        constexpr size_t kPixCacheFloor = 256u * 1024u;
        size_t budget = (free_psram > canvas + margin)
                            ? (free_psram - canvas - margin)
                            : kPixCacheFloor;
        const size_t kCap = 3u * 1024u * 1024u;   // 上限 3MB：典型工作集足够、又保守
        if (budget > kCap) budget = kCap;
        rig_theme_set_pixel_cache_budget(th, budget);
        ESP_LOGI(kTag, "DH 像素展开缓存预算=%u 字节（PSRAM 空闲=%u）",
                 static_cast<unsigned>(budget), static_cast<unsigned>(free_psram));
    }

    if (!BuildRuntime()) {
        ESP_LOGE(kTag, "引擎运行时建立失败（主题=%s），数字人降级为无渲染",
                 theme_last_error());
        ReleaseRuntimeGlobals();   // 失败路径不得把 g_theme 留在悬空态
        release_buffers();
        return false;
    }

    active_ = true;
    loaded_ = true;
    // 设备当前主题 WS 上行上报（20261116_standard-emotion-set T38-12 / AC-107/110）时机①：
    // 装载成功（含开机预装载）尝试上报 meta.theme_id；未装载不上报（装载失败路径不会走到此）。
    // 会话未就绪（开机预装载早于 OTA/握手）时由发送出口门控安全跳过，真正上报在 WS 会话
    // 建立时机③补发；上报失败仅告警不断链（返回值忽略，装载流程零依赖；幂等早退不重复上报）。
    (void)dh_send_theme_state(theme_loaded_id());
    printf("[dhuman] ready: display=framework active=1 presenting=%d\n",
           static_cast<int>(presenting_));
    return true;
}

// T38-12（AC-107/110）：当前已装载主题的 meta.theme_id 只读访问器（未装载返回 nullptr）。
// 供 WS 会话建立（hello 完成）时机上报当前主题；实参语义与装载/热替换成功点一致
// （theme_loaded_id() 为 NULL ⇒ 发送函数按「未装载不上报」安全早退）。
const char* DigitalHuman::loaded_theme_id() const { return theme_loaded_id(); }

void DigitalHuman::Unload() {
    // 非阻塞交还（长驻形态，20261110_dh-resident-load）：仅停接管态并标记 unloading_，
    // 真正的轻量释放（ReleaseVolatile：只清 LRU 展开缓存，保留压缩流/结构/画布/运行时）
    // 由渲染任务在确认空闲（render_idle_==true，已不在任何一帧里访问缓冲）后于其任务
    // 上下文执行。这样避免在 esp_timer 定时器上下文（EmoteReturnTimerCb 调度
    // EnterDigitalHuman("off")）同步阻塞数秒导致栈溢出；也避免与随后并发的接管
    // （EnsureLoaded 误判已装载）竞争内存。交还完成后的后置动作（恢复被暂停前台等）
    // 经 SetReleaseDoneHandler 注册的回调延后执行。
    // **active_ 不再清零**：长驻形态下运行时保留，后续 EnsureLoaded 幂等早退返回 active_
    // （若清零会把二次接管误判为装载失败）；停渲染由 presenting_=false 保证。
    if (!loaded_ && !unloading_) return;   // 无资源可释放
    if (unloading_) {
        // 竞态兜底（20261124_dh-unload-stuck）：交还标记在途时，接管可能已在窗口内重新生效
        // （presenting_ 被 SetPresenting(true) 重申为真，渲染任务因此不进空闲分支、标记无人
        // 清理 → 毒态卡死）。重申停呈现，交还随后由渲染任务正常收尾；若期间又有新接管重申
        // presenting_，则由渲染循环头的毒态自愈清标记作废本次交还——两条路径均收敛、无卡死。
        presenting_ = false;
        return;
    }
    presenting_ = false;
    speak_anim_ = false;   // 清残留说话动画态，避免下次接管后未敲 speak 嘴也自动动
    unloading_ = true;
    ESP_LOGI(kTag, "数字人交还中（非阻塞，等待渲染任务空闲后释放资源）");
}

void DigitalHuman::CancelUnloadForTimeout() {
    if (!unloading_.exchange(false, std::memory_order_acq_rel)) return;
    // 渲染任务未回空闲分支（真机实证 eTaskState=Blocked、render_idle=0）时，
    // 交还标记将无人清理。此处只清标记、不触碰画布/主题；后续渲染任务若恢复空闲
    // 看到 unloading_==false 会跳过回调，完成事件由调用方幂等投递一次。
    ESP_LOGW(kTag, "交还超时兜底：强制清交还标记（渲染任务未回空闲）");
}

void DigitalHuman::SetReleaseDoneHandler(void (*cb)(void*), void* arg) {
    release_done_cb_ = cb;
    release_done_arg_ = arg;
}

// 轻量交还释放（长驻形态，20261110_dh-resident-load / AC-99）：仅由渲染任务在确认空闲、
// unloading_ 为真时调用。此时渲染 Loop 已回到循环头、不在任何一帧里访问画布/运行时，
// 释放安全（杜绝 use-after-free）。只清除 LRU 展开缓存（易变部分），主题压缩流 / 结构 /
// 画布 / 运行时**全部保留驻留**（loaded_ 保持 true，后续 EnsureLoaded 幂等早退零装载）；
// 调用方（渲染任务空闲分支）在调用本方法后触发交还完成回调（机制不变，前台恢复无需再等
// 大块内存归位）。清缓存为纯内存动作（rig_theme_evict_pixel_cache），PSRAM 栈上安全。
void DigitalHuman::ReleaseVolatile() {
    need_clear_ = true;
    base_dirty_ = false;
    // 交还边沿把像素展开缓存整体让出（交还期间前台可能需要大块 PSRAM），下次取用重展开。
    RigTheme* th = const_cast<RigTheme*>(theme_current());
    rig_theme_evict_pixel_cache(th);
    unloading_ = false;
    ESP_LOGI(kTag, "数字人交还（长驻）：展开缓存已清，压缩流/结构/画布保留（PSRAM 空闲=%u 最大块=%u）",
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
}

// V16：运行中热替换（REQ-17，design §16.3）。停渲染 → 等渲染任务确认空闲 →
// 置空引擎全局指针 → 从活动槽重新加载 → 重建运行时 → 恢复。
// 20261109_dh-render-uaf（AC-96）：旧实现用固定 302ms 延时替代同步，theme_unload()
// 可能撞上仍在出帧的渲染任务 → 主题对象 use-after-free。改为有界等待 render_idle_
// （纯函数 dh_lifecycle_decide 判定），并与 EnsureLoaded 共用 rebuild_busy_ 互斥。
void DigitalHuman::ReloadTheme() {
    if (!active_) {
        ESP_LOGW(kTag, "reload 跳过：数字人未激活");
        return;
    }
    if (rebuild_busy_.exchange(true, std::memory_order_acq_rel)) {
        ESP_LOGW(kTag, "reload 跳过：已有装载/重建在途（避免并发卸载主题）");
        return;
    }
    LifecycleBusyGuard busy_guard(rebuild_busy_);
    const bool was_presenting = presenting_;
    SetPresenting(false);  // 1) 停渲染（ShouldRender 另受 rebuild_busy_ 原子兜底）

    // 2) 有界等待渲染任务自报空闲；超时即放弃本次热替换、保持暂停，绝不静默放行。
    const int64_t w0 = esp_timer_get_time();
    bool idle_ok = false;
    for (;;) {
        app::LifecycleState s{
            presenting_,
            render_idle_.load(std::memory_order_acquire),
            unloading_.load(std::memory_order_acquire),
            false,  // busy 由本任务持有，不是本轮等待的阻塞条件
            static_cast<uint32_t>((esp_timer_get_time() - w0) / 1000),
            kLifecycleWaitLimitMs};
        const auto d = app::dh_lifecycle_decide(s);
        if (d == app::LifecycleDecision::kAllow) { idle_ok = true; break; }
        if (d == app::LifecycleDecision::kReject) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (!idle_ok) {
        ESP_LOGE(kTag, "reload 中止：渲染任务未确认空闲/等待超时，保持暂停（不并发卸载主题）");
        return;
    }

    // 3) 先释放并置空引擎全局运行时，再允许 theme_load_file() 内部卸载旧主题；
    //    此时渲染已停、无人引用旧主题，杜绝悬空指针。
    ReleaseRuntimeGlobals();

    // 4) 从活动槽重新加载主题（失败回挂一次）
    int32_t slot = DH_SLOT_A;
    auto& nvs = framework::storage::Storage::nvs();
    if (nvs.GetInt<int32_t>(DH_SLOT_NVS_KEY, &slot) != ESP_OK) slot = DH_SLOT_A;
    slot = dh_slot_normalize(slot);
    char path[128] = {0};
    dh_slot_path(slot, path, sizeof(path));
    ESP_LOGI(kTag, "DH XIAOZHI reload begin slot=%d path=%s", slot, path);

    esp_err_t te = theme_load_file(path);
    if (te != ESP_OK) {
        ESP_LOGW(kTag, "reload load failed(%s), remount old", esp_err_to_name(te));
        te = theme_load_file(path);  // 回挂同一活动槽文件
    }
    bool degraded = false, reset_base = false;
    dh_reload_after_load(te == ESP_OK, te == ESP_OK, &degraded, &reset_base);
    if (degraded) {
        ESP_LOGE(kTag, "reload degraded：活动槽主题不可用，数字人暂停渲染（不崩不黑屏）");
        return;  // presenting 保持 false
    }

    // 5) 重建运行时（旧 rule/scratch 已由 ReleaseRuntimeGlobals 释放）
    if (!BuildRuntime()) {
        ESP_LOGE(kTag, "reload 运行时重建失败（%s），保持暂停", theme_last_error());
        ReleaseRuntimeGlobals();
        return;
    }

    ResetBase();
    // 资源已就位，直接恢复呈现态：本任务仍持有 rebuild_busy_，若再走
    // SetPresenting(true)→EnsureLoaded 会等自己释放 busy（自等 5s 后误降级）。
    need_clear_ = true;
    presenting_ = was_presenting;
    // 设备当前主题 WS 上行上报（20261116_standard-emotion-set T38-12 / AC-107/110）时机②：
    // 热替换/翻槽提交成功（新主题装载 + 运行时重建完成）尝试上报新 meta.theme_id；
    // degraded/重建失败路径不走到此（保持旧主题不上报）。会话未就绪时由发送出口门控跳过、
    // 会话建立后由时机③补发；上报失败仅告警不断链（返回值忽略）。
    (void)dh_send_theme_state(theme_loaded_id());
    ESP_LOGI(kTag, "reload done slot=%d id=%s presenting=%d", slot,
             theme_loaded_id() ? theme_loaded_id() : "?", static_cast<int>(was_presenting));
}

// ── 测试 seam（仅 BUILD_TESTS 下编译，发布构建不含，运行行为零变化）─────────────────
// 崩溃复盘（specs/... AiChatting→SleepMode Double Exception）根因：迁移未交还数字人接管 ⇒
// dhuman_render_task（prio 3）继续全速渲染 + BlitStrip/FlushFrameRect 落屏，越界写撕裂 littlefs
// 单实例 mlist ⇒ LoadProhibited 重启。该任务硬编码只读文件级全局 g_theme/g_rule/g_scratch，只能
// 由 DigitalHuman::Start(app)→BuildRuntime 起，而完整 app.Init() 在裸 QEMU UT 下因缺外设/片内堆
// 不足挂死，故此前 UT 无法真正跑起它（test_sleep_transition_qemu.cc 的 T1/T2 只能锁判定/做负向对照）。
//
// 本 seam 在不依赖完整 app.Init() 的前提下，注入「已加载主题 + 真实显示设备」并起渲染任务进入接管
// 态（presenting=true），使 UT 能复现「接管未交还」的真实渲染路径。测试随后调用公开的
// SetPresenting(false) 模拟修复路径（迁移 SleepMode 交还），断言渲染停止 / 堆完整——把崩溃收敛进 UT。
//
// 设计要点：返回 new 出的 DigitalHuman*；失败或测试结束时**不 delete**（避免触发 ThemeUpdater
// 析构链路，从而无需把 theme_updater.cc / esp-ml307 链进测试二进制；测试进程退出即回收，可接受）。
#ifdef BUILD_TESTS
uint32_t DigitalHuman::PresentFrameCountForTest() const {
    return g_present_frames.load(std::memory_order_relaxed);
}

DigitalHuman* DigitalHuman::StartForTest(framework::DisplayDevice* display, const RigTheme* theme) {
    if (display == nullptr || theme == nullptr) return nullptr;
    if (display->GetFramebuffer() == nullptr) return nullptr;   // 与生产降级口径一致

    // ① 自持画布（PSRAM 优先，与生产同源 dh_caps_alloc 策略）。
    uint16_t* stage = static_cast<uint16_t*>(dh_caps_alloc(
        heap_caps_malloc, sizeof(uint16_t) * kStageW * kStageH,
        MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT));
    if (stage == nullptr) return nullptr;
    uint16_t* clip = static_cast<uint16_t*>(dh_caps_alloc(
        heap_caps_malloc, sizeof(uint16_t) * kStageW * kStageH,
        MALLOC_CAP_SPIRAM, MALLOC_CAP_8BIT));
    // clip_buf_ 分配失败非致命：PresentFrame 退化为整舞台推送（与生产同源）。

    // ② 引擎运行时（文件级全局，与 BuildRuntime 同构但跳过 NVS 槽位/网络注入）。
    RigRule* rule = rig_rule_new(theme);
    if (rule == nullptr) { heap_caps_free(stage); heap_caps_free(clip); return nullptr; }
    RigScratch* scratch = rig_scratch_new(theme);
    if (scratch == nullptr) {
        rig_rule_free(rule); heap_caps_free(stage); heap_caps_free(clip); return nullptr;
    }

    auto* self = new DigitalHuman();   // 默认构造不依赖 ThemeUpdater 外部符号
    self->disp_ = display;
    self->stage_ = stage;
    self->clip_buf_ = clip;
    std::memset(self->stage_, 0, sizeof(uint16_t) * kStageW * kStageH);

    // 注入引擎全局（与 BuildRuntime 等价，但由注入主题驱动，与 theme_load_file 同源）。
    g_theme = theme;
    g_rule = rule;
    g_scratch = scratch;

    self->active_ = true;
    self->SetPresenting(true);   // 进入接管态全速渲染（复现「未交还」场景）
    framework::task::TaskSpec dhuman_spec{"dhuman", 32768, 3, 1,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(dhuman_spec, dhuman_render_task, self, nullptr)) {
        self->active_ = false;
        // 不 delete（避免 ThemeUpdater 析构链路），测试二进制退出即回收。
        return nullptr;
    }
    return self;
}
#endif  // BUILD_TESTS

}  // namespace app
