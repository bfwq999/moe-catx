// QEMU 板 D4 显示适配器实现（REQ-23：每个设备一个 .cc；显示通路落地见 REQ-37）。
//
// 通路：Init() 以**板级配置**创建 QEMU 虚拟 RGB 面板，取该面板的线性帧缓冲（QEMU 直接
// 读取这一块内存）。本设备**只提供显示绘制实现**（Clear / DrawText / Refresh），不持有任何
// 业务文案 —— 具体显示什么内容由主程序在调用 display 接口时经 DrawText 传入（REQ-37① 改为
// 调用侧驱动）。字形是内嵌的 8x8 点阵子集（设备实现的一部分），不依赖字体组件与资源分区（REQ-37⑥）。
//
// 像素格式：**32bpp XRGB8888（小端 0xAARRGGBB，与 QEMU PIXMAN_x8r8g8b8 一致）**。
// 根因见 design.md「实现偏差记录（REQ-37 追加）」第 5 条：本版本 esp_lcd_qemu_rgb 驱动
// 不会把 bpp 写进 QEMU 寄存器，QEMU 侧固定按 32bpp 渲染；故帧缓冲必须为 32bpp，否则会
// 被当成 4 字节/像素读而错位（实测曾出现红块显绿、文字横向撑满）。
//
// 写像素与送显**分开**（实测教训，同上节第 2 条）：面板驱动的送显调用内部会**忙等** QEMU
// 取走内容，而 QEMU 无图形后端时该等待不会结束。因此 Init() 只做不阻塞的部分（建面板 /
// 取帧缓冲 / 写像素），把送显交给一次性独立任务：有图形后端时任务立即完成、内容即刻上屏；
// 后端缺失时仅该任务停住，其它任务与设备启动不受影响（REQ-37④「显示不可用只降级、不阻断启动」）。

#include "qemu_devices.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：qemu_disp 经 Launch，kInternalFirst 原值平移）

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "esp_cache.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_qemu_rgb.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "config.h"

#include "display_font.h"

namespace board_qemu {
namespace {

constexpr const char* kTag = "qemu.display";

// 底色与字色（32bpp XRGB8888，小端 0xAARRGGBB）：深底浅字，保证肉眼可辨的对比度（REQ-37②）。
// 注：具体显示文案由主程序经 DrawText 传入（设备只提供绘制实现，不持有业务内容）。
constexpr uint32_t kBackdrop = 0xFF281810;  // 深蓝灰
constexpr uint32_t kInk = 0xFFFFFFFF;       // 白

// ── 内嵌 8x8 点阵字形子集 ───────────────────────────────────────────────────
// 只收录绘制显示文案所需的字符。约定：每字符 8 行、每行 8 位，**最高位是最左像素**；
// 字形按常用 5x7 点阵写法给出（列 0..4 有效，列 5..7 留白作为字距）。
struct Glyph {
    char ch;
    uint8_t rows[8];
};

constexpr Glyph kGlyphs[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {'h', {0x80, 0x80, 0xF0, 0x88, 0x88, 0x88, 0x88, 0x00}},
    {'e', {0x00, 0x00, 0x70, 0x88, 0xF8, 0x80, 0x70, 0x00}},
    {'l', {0x40, 0x40, 0x40, 0x40, 0x40, 0x40, 0x70, 0x00}},
    {'o', {0x00, 0x00, 0x70, 0x88, 0x88, 0x88, 0x70, 0x00}},
    {'w', {0x00, 0x00, 0x88, 0x88, 0xA8, 0xF8, 0x50, 0x00}},
    {'r', {0x00, 0x00, 0x60, 0x90, 0x80, 0x80, 0x80, 0x00}},
    {'d', {0x08, 0x08, 0x78, 0x88, 0x88, 0x88, 0x78, 0x00}},
    // 启动文案 "Booting..." 所需字符（REQ-48④）：'g' 带下降部（占满 8 行）。
    {'g', {0x00, 0x00, 0x70, 0x88, 0x88, 0x78, 0x08, 0x70}},

    // 配网步骤等英文 UI 所需字符（REQ-3 屏幕呈现扩展）。屏幕点阵仅支持 ASCII，不支持中文；
    // 以下按 5 列有效（bit7=最左）、8 行点阵构造，覆盖 WiFi Setup / AP: / Open / 地址中的字母数字符号。
    {'A', {0x70, 0x88, 0x88, 0xF8, 0x88, 0x88, 0x88, 0x00}},
    {'B', {0xF0, 0x88, 0x88, 0xF0, 0x88, 0x88, 0xF0, 0x00}},
    {'E', {0xF0, 0x80, 0x80, 0xF0, 0x80, 0x80, 0xF0, 0x00}},
    {'F', {0xF0, 0x80, 0x80, 0xF0, 0x80, 0x80, 0x80, 0x00}},
    {'I', {0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x70, 0x00}},
    {'M', {0x88, 0xD8, 0xA8, 0x88, 0x88, 0x88, 0x88, 0x00}},
    {'O', {0x70, 0x88, 0x88, 0x88, 0x88, 0x88, 0x70, 0x00}},
    {'P', {0xF0, 0x88, 0x88, 0xF0, 0x80, 0x80, 0x80, 0x00}},
    {'Q', {0x70, 0x88, 0x88, 0x88, 0x98, 0x90, 0x70, 0x00}},
    {'R', {0xF0, 0x88, 0x88, 0xF0, 0x90, 0x88, 0x88, 0x00}},
    {'S', {0x70, 0x88, 0x80, 0x70, 0x08, 0x88, 0x70, 0x00}},
    {'U', {0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x70, 0x00}},
    {'W', {0x88, 0x88, 0x88, 0xA8, 0xD8, 0x88, 0x88, 0x00}},
    {'X', {0x88, 0x88, 0x50, 0x20, 0x50, 0x88, 0x88, 0x00}},
    {'a', {0x00, 0x70, 0x88, 0xF8, 0x88, 0x88, 0x70, 0x00}},
    {'i', {0x00, 0x20, 0x20, 0x20, 0x20, 0x20, 0x20, 0x00}},
    {'m', {0x00, 0x88, 0xA8, 0xA8, 0x88, 0x88, 0x88, 0x00}},
    {'n', {0x00, 0x90, 0xB0, 0xA0, 0x80, 0x80, 0x80, 0x00}},
    {'p', {0x00, 0x90, 0xB0, 0xA0, 0x80, 0x80, 0x80, 0x00}},
    {'s', {0x00, 0x70, 0x88, 0x80, 0x70, 0x08, 0x88, 0x70}},
    {'t', {0x00, 0x20, 0x70, 0x20, 0x20, 0x70, 0x00, 0x00}},
    {'u', {0x00, 0x88, 0x88, 0x88, 0x88, 0x70, 0x00, 0x00}},
    {'z', {0x00, 0xF8, 0x10, 0x20, 0x40, 0xF8, 0x00, 0x00}},
    {'0', {0x70, 0x88, 0x98, 0xA8, 0xC8, 0x88, 0x70, 0x00}},
    {'1', {0x20, 0x60, 0x20, 0x20, 0x20, 0x20, 0x70, 0x00}},
    {'2', {0x70, 0x88, 0x10, 0x20, 0x40, 0x80, 0xF8, 0x00}},
    // REQ-32（钟表）：补齐数字 3/4/5/6/9（与真机板字形表同款），否则时间 / 日期必然缺字。
    {'3', {0x70, 0x88, 0x08, 0x30, 0x08, 0x88, 0x70, 0x00}},
    {'4', {0x10, 0x30, 0x50, 0x90, 0xF8, 0x10, 0x10, 0x00}},
    {'5', {0xF8, 0x80, 0xF0, 0x08, 0x08, 0x88, 0x70, 0x00}},
    {'6', {0x30, 0x40, 0x80, 0xF0, 0x88, 0x88, 0x70, 0x00}},
    {'7', {0xF0, 0x10, 0x10, 0x20, 0x20, 0x40, 0x40, 0x00}},
    {'8', {0x70, 0x88, 0x88, 0x70, 0x88, 0x88, 0x70, 0x00}},
    {'9', {0x70, 0x88, 0x88, 0x78, 0x08, 0x10, 0x60, 0x00}},
    {':', {0x00, 0x20, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x10, 0x00}},
    {'-', {0x00, 0x00, 0x00, 0x38, 0x00, 0x00, 0x00, 0x00}},
};

constexpr int kGlyphW = 5;   // 字形有效列数
constexpr int kGlyphH = 8;   // 字形行数
constexpr int kAdvance = 6;  // 字符前进列数（5 列字形 + 1 列字距）
constexpr int kScale = 4;    // 放大倍数：字高 32 px，普通屏上肉眼清晰（REQ-37②）
constexpr int kFontScale = 40; // 矢量字体目标字号(px)；BlitText 经 SetFontSize 应用（替代放大倍数）

// 常驻送显任务：栈大小与优先级。任务长期运行、被信号量唤醒后做一次/多次面板刷新调用
//（不需要大栈）；优先级取 **1**（与 IDF main task 同级，而非更高）—— 面板驱动的刷新
// 内部是**纯自旋**忙等，若优先级高于 main，会把启动流程饿死（实测现象：QEMU 无图形后端时
// 日志停在显示初始化处）。任务绑核 core1（多核时），无图形后端 busy-wait 不返回也只占满 core1。
constexpr uint32_t kRefreshTaskStack = 16384;
// 送显任务优先级必须**高于所有会调 Refresh/FlushFrameRect 的渲染任务**（数字人 prio 3、
// 钟面 prio 2，且同绑 core1）：否则渲染任务长期占核时，送显任务拿不到 CPU 去取信号量，
// 帧永远推不出去 —— boot 首帧能否画出全凭时序运气，之后屏永久冻住（「卡在 Booting」根因，
// 2026-10-28）。送显本身是「取信号量 → 推帧 → 回等」的短临界动作，且面板驱动 draw_bitmap
// 的忙等已有 20ms 超时兜底、自旋有界，提高优先级不会反过来饿死渲染任务。
constexpr UBaseType_t kRefreshTaskPriority = 4;

const Glyph* FindGlyph(char ch) {
    for (const Glyph& glyph : kGlyphs) {
        if (glyph.ch == ch) {
            return &glyph;
        }
    }
    return nullptr;
}

// 8x8 点阵回落：仅当某 ASCII 字符 LVGL 字体缺字形且在 kGlyphs 内时使用（REQ-4 降级兼容）。
static void Blit8x8Char(char ch, int origin_x, int origin_y, uint32_t color, uint32_t* fb, int w, int h) {
    const Glyph* glyph = FindGlyph(ch);
    if (glyph == nullptr) {
        return;
    }
    for (int row = 0; row < kGlyphH; ++row) {
        const uint8_t bits = glyph->rows[row];
        for (int col = 0; col < kGlyphW; ++col) {
            if (((bits >> (7 - col)) & 0x01) == 0) {
                continue;
            }
            for (int dy = 0; dy < kScale; ++dy) {
                const int y = origin_y + row * kScale + dy;
                if (y < 0 || y >= h) {
                    continue;
                }
                for (int dx = 0; dx < kScale; ++dx) {
                    const int x = origin_x + col * kScale + dx;
                    if (x < 0 || x >= w) {
                        continue;
                    }
                    fb[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] = color;
                }
            }
        }
    }
}

// ── 帧缓冲 cache 回写 ───────────────────────────────────────────────────────
// QEMU 虚拟面板的线性帧缓冲落在**内部 SRAM**，而 esp32s3 的 cache 只覆盖 Flash / PSRAM
// （内部 SRAM 不经过 cache），故 esp_cache_msync 对它必然返回 ESP_ERR_NOT_SUPPORTED(262)。
// 内部 SRAM 的 CPU 写入对 QEMU 天然可见，回写失败与丢帧无关；且该情形**每帧都会出现**。
// 故按环境缓存实测结果：确认「本环境不支持」后不再重复调用、不再重复打印，避免日志刷屏
// （每帧调用一次同步整屏本也无意义）。
enum class CacheSyncState { kUnknown, kSupported, kUnsupported };
CacheSyncState g_cache_sync = CacheSyncState::kUnknown;

// 尽力把帧缓冲写回物理内存；仅在尚未确认「本环境不支持」时尝试，失败只提示一次。
void SyncFramebuffer(uint32_t* fb, size_t bytes, const char* scene) {
    if (g_cache_sync == CacheSyncState::kUnsupported) {
        return;
    }
    const esp_err_t err = esp_cache_msync(fb, bytes, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
    if (err == ESP_OK) {
        g_cache_sync = CacheSyncState::kSupported;
        return;
    }
    g_cache_sync = CacheSyncState::kUnsupported;
    ESP_LOGW(kTag, "cache sync not performed (err=%d, %s), %s; framebuffer is CPU-visible here (no retry)",
             static_cast<int>(err), esp_err_to_name(err), scene);
}

}  // namespace

esp_err_t QemuDisplayDevice::Init() {
    // 面板参数取自板级配置（REQ-37③），不在实现里写死分辨率。bpp 固定 32（见文件头根因说明）。
    const esp_lcd_rgb_qemu_config_t cfg = {
        .width = BOARD_DISPLAY_WIDTH,
        .height = BOARD_DISPLAY_HEIGHT,
        .bpp = RGB_QEMU_BPP_32,
    };

    esp_err_t err = esp_lcd_new_rgb_qemu(&cfg, &panel_);
    if (err != ESP_OK) {
        // 真机等没有 QEMU 面板能力的环境：降级，不阻断启动（REQ-37④）。
        ESP_LOGW(kTag, "QEMU RGB panel unavailable (err=%d), display degraded", static_cast<int>(err));
        panel_ = nullptr;
        return ESP_OK;
    }

    err = esp_lcd_panel_reset(panel_);
    if (err == ESP_OK) {
        err = esp_lcd_panel_init(panel_);
    }

    void* framebuffer = nullptr;
    if (err == ESP_OK) {
        err = esp_lcd_rgb_qemu_get_frame_buffer(panel_, &framebuffer);
    }
    if (err != ESP_OK || framebuffer == nullptr) {
        ESP_LOGW(kTag, "QEMU panel not usable (err=%d, fb=%p), display degraded", static_cast<int>(err),
                 framebuffer);
        esp_lcd_panel_del(panel_);
        panel_ = nullptr;
        return ESP_OK;
    }

    width_ = BOARD_DISPLAY_WIDTH;
    height_ = BOARD_DISPLAY_HEIGHT;
    // 注意：帧缓冲按 32bpp 使用（见文件头根因说明），故以 uint32_t* 访问。
    fb_ = static_cast<uint32_t*>(framebuffer);
    usable_ = true;
    ESP_LOGI(kTag, "display ready: %dx%d XRGB8888, linear framebuffer %p", width_, height_, fb_);

    // 常驻送显任务（偏差 15 / AC-19）：Init 一次性创建长期运行任务，Refresh 只置脏 + 给信号量
    // 唤醒，不再每帧 xTaskCreatePinnedToCore/vTaskDelete（避免堆不足时每帧分配失败刷屏）。
    // 信号量先行：保证「任务存在 ⟺ 信号量存在」，否则 RefreshTask 无信号量可等会立即退出，
    // 而任务退出时 refresh_running_ 若不清会永久卡 true（PushInFlight 恒真 → 渲染永久避让）。
    refresh_sem_ = xSemaphoreCreateBinary();
    if (refresh_sem_ == nullptr) {
        ESP_LOGW(kTag, "refresh semaphore not created at init; display degraded (fallback to per-call task)");
    } else {
        const BaseType_t core_id = (configNUM_CORES > 1) ? 1 : tskNO_AFFINITY;
        framework::task::TaskSpec qemu_disp_spec{"qemu_disp", kRefreshTaskStack, kRefreshTaskPriority, core_id,
            framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
        if (!framework::task::Launch(qemu_disp_spec, &QemuDisplayDevice::RefreshTaskEntry, this, &refresh_task_)) {
            vSemaphoreDelete(refresh_sem_);
            refresh_sem_ = nullptr;
            refresh_task_ = nullptr;
            ESP_LOGW(kTag, "refresh task not created at init; display degraded (fallback to per-call task)");
        }
    }

    // 字体加载已上移应用层（font-render REQ-12 / D-FONT-07）：板级不再内置字体路径，
    // 由应用侧经 framework 字体接口自行加载，便于后续换字体。

    // 本设备**不主动上屏**：绘制由上层（main）经状态事件监听调用 Clear / DrawText / Refresh
    // 触发（见 main/application.cc 的 App::OnEvent），以验证「事件 → 状态机 → 广播 → 业务订阅者
    // → display 接口」的框架链路。具体显示内容由调用方经 DrawText 传入，设备只做绘制实现。
    return ESP_OK;
}

void QemuDisplayDevice::Poll() {}

void QemuDisplayDevice::SetBacklight(bool on) {
    // QEMU 虚拟面板没有真实背光硬件，这里只记录状态（保持既有语义）。
    backlight_on_ = on;
}

void QemuDisplayDevice::SetBrightness(int percent) {
    // QEMU 无真实背光硬件：仅记录像素增益因子，送显时按 factor 缩放（AC-5c 仿真）。
    float factor = 1.0f;
    if (percent <= 0) {
        factor = 0.0f;
    } else if (percent < 100) {
        factor = static_cast<float>(percent) / 100.0f;
    }
    brightness_factor_ = factor;
    // 立即触发一次整屏送显以反映当前帧亮度变化（持久、可逆：factor 改回 1 即恢复）。
    if (usable_ && panel_ != nullptr) {
        TriggerFlush(0, 0, width_, height_);
    }
}

bool QemuDisplayDevice::BacklightOn() const { return backlight_on_; }

void QemuDisplayDevice::StartRefreshTask() {
    // 有新绘制内容待上屏：先记脏。送显任务收尾时会据该标记补送一次，保证「最后一次绘制」
    // **一定**到达面板 —— 否则在上一帧未送完时丢弃本次请求，后画的内容（如配网指南覆盖开机
    // 演示文案）就永远上不了屏（配网态屏幕呈现缺陷修复，wifi-provisioning AC-11）。
    dirty_ = true;
    // 常驻任务已建：只唤醒，由它收尾补帧（既不新建任务、也不丢帧，且不再每帧 malloc 栈）。
    if (refresh_sem_ != nullptr) {
        xSemaphoreGive(refresh_sem_);
        return;
    }
    // 极端降级：Init 连常驻任务都没建起来（堆严重不足）。退回「每帧临时建一次性任务」，
    // 但为避免刷屏，失败日志仅首次打印一次。
    if (refresh_running_) {
        // 上一次送显尚未返回（正常情况下转瞬即完成；无图形后端时会一直停在里面）：
        // 任务已在跑，本次只记脏，由它收尾补帧。
        return;
    }
    refresh_running_ = true;
    // 送显任务**绑到 core 1**（多核时）：面板驱动的刷新是纯自旋忙等，QEMU 无图形后端时
    // 不会返回；绑核后即使它占满一个核，core0 上的启动流程与其它任务也不受影响（REQ-37④）。
    // 单核配置退化为不绑核，此时靠「与 main 同级」的时间片轮转保证启动能继续。
    const BaseType_t core_id = (configNUM_CORES > 1) ? 1 : tskNO_AFFINITY;
    framework::task::TaskSpec qemu_disp_spec{"qemu_disp", kRefreshTaskStack, kRefreshTaskPriority, core_id,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(qemu_disp_spec, &QemuDisplayDevice::RefreshTaskEntry, this, nullptr)) {
        refresh_running_ = false;
        static bool s_reported = false;
        if (!s_reported) {
            s_reported = true;
            ESP_LOGW(kTag, "refresh task not created; frame not pushed to panel");
        }
    }
}

void QemuDisplayDevice::RefreshTaskEntry(void* arg) {
    static_cast<QemuDisplayDevice*>(arg)->RefreshTask();
}

// EnsureBlitBuf 已移除：QEMU 虚拟面板设备（hw/display/esp_rgb.c）现按**面板 stride** 读源、
// 且源地址空间覆盖整个 guest 物理内存（2026-10-23 花屏根因修复），故子矩形送显可直接传帧
// 缓冲子区域，无需紧凑暂存缓冲。

void QemuDisplayDevice::RefreshTask() {
    // 常驻送显任务（偏差 15 / AC-19）：被信号量唤醒后把所有脏帧推给面板（驱动内部忙等
    // QEMU 取走内容），随后回等信号量，不再每帧创建/删除任务。draw_bitmap 在无图形后端时
    // busy-wait 不返回，此时任务占满 core1，core0 启动/其它任务不受影响（REQ-37④）。
    for (;;) {
        // 等待唤醒：Refresh 置 dirty_ 并 give 信号量。binary 信号量不累积，但 dirty_ 已记脏，
        // while 循环会据它再送一次，保证最后一帧必达面板（不丢帧、且不堆积任务）。
        if (refresh_sem_ != nullptr) {
            xSemaphoreTake(refresh_sem_, portMAX_DELAY);
        } else {
            // 信号量未建立（极端降级且本任务不应被创建）：空转退出，避免空耗。
            break;
        }
        while (dirty_) {
            dirty_ = false;
            refresh_running_ = true;
            // 进入面板驱动 = 这一帧真正推出去了（回归哨兵 push_count 的统计点）。
            push_count_.fetch_add(1, std::memory_order_relaxed);
            // 送显源已由 TriggerFlush 按「紧凑矩形」准备好（见该函数根因说明）；此处只管推。
            esp_lcd_panel_draw_bitmap(panel_, flush_x1_, flush_y1_, flush_x2_, flush_y2_, flush_src_);
            refresh_running_ = false;
            // 诊断（digital-human 不显示排查）：draw_bitmap 返回即帧已交给 QEMU；若 human on 后
            // 此计数不再增长，说明 draw_bitmap 在 busy-wait 等图形消费者（屏冻在时钟，memory 81636635 坑②）。
            // throttle：每 30 帧打一次，避免刷屏（约 1Hz @30fps）。
            static uint32_t s_pushed = 0;
            if ((++s_pushed % 30) == 0) {
                //ESP_LOGI(kTag, "frame pushed to QEMU panel (%dx%d) pushed=%u", width_, height_, s_pushed);
            }
        }
    }
    // 走到这里说明信号量缺失（Init 已保证任务⟺信号量同在，正常不应发生）：务必清在途标志，
    // 否则 PushInFlight 恒 true → 数字人渲染 Loop 永久避让、画面冻结（300ms 告警风暴）。
    refresh_running_ = false;
    refresh_task_ = nullptr;
    // 退出前注销总账句柄，避免 TaskMon 采样悬垂 TCB（2026-11-05 真机复盘）。
    framework::task::UnregisterTask(xTaskGetCurrentTaskHandle());
    vTaskDelete(nullptr);
}

void QemuDisplayDevice::Refresh() {
    // 显示通路未就绪（降级，REQ-37④）时无帧可送：直接返回，避免起任务后空指针送显。
    if (!usable_ || panel_ == nullptr || fb_ == nullptr) {
        return;
    }
    // 把已绘制（DrawText）的帧缓冲推给面板；送显放在独立任务里（见 StartRefreshTask）。
    // 文本/时钟类整屏变更，送显整面板。
    TriggerFlush(0, 0, width_, height_);
}

void QemuDisplayDevice::TriggerFlush(int x1, int y1, int x2, int y2) {
    if (!usable_ || panel_ == nullptr || fb_ == nullptr) {
        return;
    }
    // 记录本次送显子矩形（开区间端点），交由常驻送显任务执行（见 RefreshTask）。
    flush_x1_ = x1; flush_y1_ = y1; flush_x2_ = x2; flush_y2_ = y2;
    // 送显源 = 帧缓冲内该子区域（线性 stride = width_）。QEMU 虚拟面板设备 rgb_update 现已按
    // **面板 stride** 逐行读源（hw/display/esp_rgb.c 2026-10-23 修复：src += s->width*bpp），
    // 故整屏/子矩形可统一直推帧缓冲子区域、无需紧凑暂存缓冲（花屏根因修复见 design §19.4）。
    const void* src = fb_ + static_cast<size_t>(y1) * width_ + x1;
    // 亮度仿真（AC-5c）：factor != 1 时把该子矩形从 fb_ 缩放进 scaled_buf_，送显源改为缩放缓冲。
    if (brightness_factor_ != 1.0f) {
        const int rect_w = x2 - x1, rect_h = y2 - y1;
        if (rect_w > 0 && rect_h > 0) {
            // 懒分配全帧缩放缓冲（32bpp），仅分配一次。
            if (scaled_buf_ == nullptr) {
                scaled_buf_ = static_cast<uint32_t*>(heap_caps_malloc(
                    static_cast<size_t>(width_) * height_ * sizeof(uint32_t),
                    MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            }
            if (scaled_buf_ != nullptr) {
                for (int y = 0; y < rect_h; ++y) {
                    const uint32_t* s = fb_ + static_cast<size_t>(y1 + y) * width_ + x1;
                    uint32_t* d = scaled_buf_ + static_cast<size_t>(y1 + y) * width_ + x1;
                    for (int x = 0; x < rect_w; ++x) {
                        const uint32_t p = s[x];
                        const uint8_t r = static_cast<uint8_t>(((p >> 16) & 0xFF) * brightness_factor_);
                        const uint8_t g = static_cast<uint8_t>(((p >> 8) & 0xFF) * brightness_factor_);
                        const uint8_t b = static_cast<uint8_t>((p & 0xFF) * brightness_factor_);
                        d[x] = (p & 0xFF000000u) | (static_cast<uint32_t>(r) << 16) |
                               (static_cast<uint32_t>(g) << 8) | b;
                    }
                }
                src = scaled_buf_ + static_cast<size_t>(y1) * width_ + x1;
            }
        }
    }
    flush_src_ = src;
    // 同步捕获「输入到设备的源」：在送显任务异步执行**之前**把该矩形（按帧缓冲 stride）紧凑化
    // 拷入捕获缓冲，供 UT 断言「送显内容正确」。等价于在 display.h 送显出口拦截输送内容，不依赖
    // QEMU 内部；确定性（同步）故 UT 无需等待异步送显任务。
    if (cap_buf_ != nullptr) {
        const int rect_w = x2 - x1, rect_h = y2 - y1;
        if (rect_w > 0 && rect_h > 0 &&
            static_cast<size_t>(rect_w) * rect_h <= cap_px_) {
            const uint32_t* src = static_cast<const uint32_t*>(flush_src_);
            for (int y = 0; y < rect_h; ++y) {
                memcpy(cap_buf_ + static_cast<size_t>(y) * rect_w,
                       src + static_cast<size_t>(y) * width_,
                       sizeof(uint32_t) * static_cast<size_t>(rect_w));
            }
            cap_w_ = rect_w;
            cap_h_ = rect_h;
        }
    }
    StartRefreshTask();
}

void QemuDisplayDevice::Clear() {
    if (!usable_ || fb_ == nullptr) {
        return;
    }
    const size_t pixel_count = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    for (size_t i = 0; i < pixel_count; ++i) {
        fb_[i] = kBackdrop;
    }
    const size_t bytes = pixel_count * sizeof(uint32_t);
    SyncFramebuffer(fb_, bytes, "clearing as-is");
}

void QemuDisplayDevice::DrawText(int x, int y, const char* text, uint32_t color) {
    BlitText(x, y, text, color);
}

void QemuDisplayDevice::DrawTextCentered(const char* text, uint32_t color) {
    if (text == nullptr) {
        return;
    }
    // 居中布局：按矢量字体实际字形宽度测量（末列不留字距）。
    const int text_w = measure_text_lvgl(text, 1);
    const int text_h = FontLineHeight();
    const int origin_x = (width_ - text_w) / 2;
    const int origin_y = (height_ - text_h) / 2;
    BlitText(origin_x, origin_y, text, color);
}

void QemuDisplayDevice::DrawTextCenteredAt(const char* text, int y, uint32_t color) {
    if (text == nullptr) {
        return;
    }
    // 水平居中、垂直由调用方给定：供多行布局（钟表的时间行 / 日期行，REQ-32）使用。
    const int text_w = measure_text_lvgl(text, 1);
    BlitText((width_ - text_w) / 2, y, text, color);
}

void QemuDisplayDevice::BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) {
    // EAF 引擎输出通道（clock-theme REQ-14）：把 RGB565 条带写入 XRGB8888 线性帧缓冲。
    // 只搬像素、不送显（送显由 FlushFrame 触发，复用既有 dirty + 送显任务机制）。
    if (!usable_ || fb_ == nullptr || rgb565 == nullptr) {
        return;
    }
    const int x_end = (x2 < width_) ? x2 : width_;
    const int y_end = (y2 < height_) ? y2 : height_;
    if (x1 < 0 || y1 < 0 || x1 >= x_end || y1 >= y_end) {
        return;
    }
    const int cols = x_end - x1;
    for (int y = y1; y < y_end; ++y) {
        const uint16_t* src = rgb565 + static_cast<size_t>(y - y1) * cols;
        uint32_t* dst = fb_ + static_cast<size_t>(y) * width_ + x1;
        for (int x = 0; x < cols; ++x) {
            const uint16_t c = src[x];
            // RGB565 → XRGB8888（5/6/5 位扩到 8 位：补齐低位，避免整屏偏暗）
            const uint32_t r = ((c >> 11) & 0x1F) * 255u / 31u;
            const uint32_t g = ((c >> 5) & 0x3F) * 255u / 63u;
            const uint32_t b = (c & 0x1F) * 255u / 31u;
            dst[x] = (0xFFu << 24) | (r << 16) | (g << 8) | b;
        }
    }
}

void QemuDisplayDevice::FlushFrame() {
    // 整帧完成：复用既有送显（dirty + 独立任务），不另起通路。
    // clock-theme EAF 整屏变更，送显整面板。
    TriggerFlush(0, 0, width_, height_);
}

void QemuDisplayDevice::FlushFrameRect(int x1, int y1, int x2, int y2) {
    // 数字人优化（design §19.4 优化）：画布居中且尺寸小于面板，只推舞台子矩形，
    // 送显数据量约降 40%（466² → 360² 像素），直接缩短 QEMU 总线忙等时长。
    TriggerFlush(x1, y1, x2, y2);
}

void QemuDisplayDevice::BlitText(int origin_x, int origin_y, const char* text, uint32_t color) {
    if (!usable_ || fb_ == nullptr || text == nullptr) {
        return;
    }
    // XRGB8888 合成：把 4bit 字形覆盖度 a(0..15) 按 alpha 把前景色混入背景像素。
    auto blend = [](uint32_t* p, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        const uint8_t br = (*p >> 16) & 0xFF;
        const uint8_t bg = (*p >> 8) & 0xFF;
        const uint8_t bb = *p & 0xFF;
        const float t = a / 15.0f;
        const uint8_t nr = static_cast<uint8_t>(br + (r - br) * t);
        const uint8_t ng = static_cast<uint8_t>(bg + (g - bg) * t);
        const uint8_t nb = static_cast<uint8_t>(bb + (b - bb) * t);
        *p = (0xFFu << 24) | (static_cast<uint32_t>(nr) << 16) | (static_cast<uint32_t>(ng) << 8) | nb;
    };

    // 主路径：LVGL 字体引擎（embedded 中文字体）光栅化。
    // 基线 = 文本行盒顶部 + 上升量；缺字形且为 ASCII 且在 8x8 表内时回落点阵，否则占位跳过。
    // 矢量字体：一套 TTF 运行时缩放到目标字号（取代固定点阵 + 放大）。
    SetFontSize(kFontScale);
    int pen_x = origin_x;
    const int baseline_y = origin_y + FontAscent();
    int i = 0;
    while (true) {
        const uint32_t cp = utf8_next(text, &i);
        if (cp == 0) {
            break;
        }
        if (font_has_glyph(cp)) {
            blit_glyph(cp, pen_x, baseline_y, color, 1, fb_, width_, height_, blend);
            pen_x += font_adv_px(cp, 1);
        } else if (cp < 128 && FindGlyph(static_cast<char>(cp)) != nullptr) {
            Blit8x8Char(static_cast<char>(cp), pen_x, origin_y, color, fb_, width_, height_);
            pen_x += kAdvance * kScale;
        } else {
            pen_x += 8 * 1;
        }
    }
    // 尽力把 CPU cache 写回物理内存（QEMU 不探测 CPU D-cache）；本环境首帧即判定为不支持，
    // 此后不再重复尝试（见 SyncFramebuffer）。
    const size_t pixel_count = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    const size_t bytes = pixel_count * sizeof(uint32_t);
    SyncFramebuffer(fb_, bytes, "pushing frame as-is");
}

}  // namespace board_qemu
