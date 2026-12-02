// Waveshare 1.75C 板 D4 显示适配器实现（REQ-23：每个设备一个 .cc）。
//
// 通路：Init() 以板级配置创建 CO5300 QSPI AMOLED 面板（SPI2 四线总线 + panel_io + vendor
// 初始化序列），分配一块 RGB565 帧缓冲（置于 PSRAM）；本设备提供显示绘制实现
// （Clear / DrawText / Refresh），不持有任何业务文案 —— 具体显示内容由主程序在调用
// display 接口时经 DrawText 传入。文本统一由 framework 的矢量字体引擎（display_font.h，
// tiny_ttf）光栅化，原内嵌 8x8 点阵字形子集已按 font-render REQ-11 / D-FONT-06 移除。

#include "waveshare_devices.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "config.h"

#include "display_font.h"

namespace board_ws175c {
namespace {

constexpr const char* kTag = "ws175c.display";

// 底色与字色（XRGB8888）。深底浅字保证对比度。0xFFFFFFFF（白）→ RGB565 0xFFFF。
constexpr uint32_t kBackdropXrgb = 0xFF281810;  // 深蓝灰
constexpr uint32_t kInkXrgb = 0xFFFFFFFF;       // 白

// 矢量字体目标字号(px)；BlitText 经 SetFontSize 应用。
constexpr int kFontScale = 40;

// XRGB8888 → RGB565（仅取 RGB 分量，忽略 alpha）。
uint16_t Xrgb8888ToRgb565(uint32_t c) {
    const uint8_t r = (c >> 16) & 0xFF;
    const uint8_t g = (c >> 8) & 0xFF;
    const uint8_t b = c & 0xFF;
    return static_cast<uint16_t>(((static_cast<uint16_t>(r >> 3) << 11) |
                                  (static_cast<uint16_t>(g >> 2) << 5) |
                                  static_cast<uint16_t>(b >> 3)));
}

// CO5300 vendor 初始化序列（与 xiaozhi-esp32-embedded 1.75C 板一致）。
constexpr co5300_lcd_init_cmd_t kVendorInit[] = {
    {0xFE, (uint8_t[]){0x20}, 1, 0},
    {0x19, (uint8_t[]){0x10}, 1, 0},
    {0x1C, (uint8_t[]){0xA0}, 1, 0},
    {0xFE, (uint8_t[]){0x00}, 1, 0},
    {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x3A, (uint8_t[]){0x55}, 1, 0},
    {0x35, (uint8_t[]){0x00}, 1, 0},
    {0x53, (uint8_t[]){0x20}, 1, 0},
    {0x51, (uint8_t[]){0xFF}, 1, 0},
    {0x63, (uint8_t[]){0xFF}, 1, 0},
    {0x2A, (uint8_t[]){0x00, 0x06, 0x01, 0xD7}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xD1}, 4, 600},
    {0x11, nullptr, 0, 600},
    {0x29, nullptr, 0, 0},
};

}  // namespace

esp_err_t Co5300DisplayDevice::Init() {
    const int w = BOARD_DISPLAY_WIDTH;
    const int h = BOARD_DISPLAY_HEIGHT;
    width_ = w;
    height_ = h;

    // SPI2 四线总线（CO5300 走 QSPI）。
    // 数据线两套字段名都显式赋值：spi_bus_config_t 里 mosi/miso/quadwp/quadhd 与
    // data0/data1/data2/data3 是 union 别名（共享存储），但若两者实为独立字段，只赋一套
    // 会让另一套保持 0，驱动便把数据线配到 GPIO0 —— 这正是 "GPIO 0 is conflict" 的来源，
    // 也会让真正的屏数据线（4/5/6/7）没被配置。两套都写可同时消除警告与该风险。
    spi_bus_config_t buscfg = {};
    buscfg.sclk_io_num = BOARD_PIN_LCD_PCLK;
    buscfg.mosi_io_num = BOARD_PIN_LCD_DATA0;
    buscfg.miso_io_num = BOARD_PIN_LCD_DATA1;
    buscfg.quadwp_io_num = BOARD_PIN_LCD_DATA2;
    buscfg.quadhd_io_num = BOARD_PIN_LCD_DATA3;
    buscfg.data0_io_num = BOARD_PIN_LCD_DATA0;
    buscfg.data1_io_num = BOARD_PIN_LCD_DATA1;
    buscfg.data2_io_num = BOARD_PIN_LCD_DATA2;
    buscfg.data3_io_num = BOARD_PIN_LCD_DATA3;
    // octal 专用线（本板为 quad，不使用）置 NC，避免残留 0 被当成 GPIO0 配置。
    buscfg.data4_io_num = GPIO_NUM_NC;
    buscfg.data5_io_num = GPIO_NUM_NC;
    buscfg.data6_io_num = GPIO_NUM_NC;
    buscfg.data7_io_num = GPIO_NUM_NC;
    buscfg.max_transfer_sz = w * h * static_cast<int>(sizeof(uint16_t));
    buscfg.flags = SPICOMMON_BUSFLAG_QUAD;
    esp_err_t err = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "spi_bus_initialize failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // 面板 IO（QSPI：命令/参数通过 cmd 字节区分，dc=NC）。
    esp_lcd_panel_io_spi_config_t io_config = {};
    io_config.cs_gpio_num = static_cast<gpio_num_t>(BOARD_PIN_LCD_CS);
    io_config.dc_gpio_num = GPIO_NUM_NC;
    io_config.spi_mode = 0;
    io_config.pclk_hz = 40 * 1000 * 1000;
    io_config.trans_queue_depth = 10;
    io_config.lcd_cmd_bits = 32;
    io_config.lcd_param_bits = 8;
    io_config.flags.quad_mode = true;
    err = esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &panel_io_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel_io_spi failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // CO5300 面板（vendor 初始化序列 + QSPI 接口）。
    const co5300_vendor_config_t vendor_config = {
        .init_cmds = &kVendorInit[0],
        .init_cmds_size = sizeof(kVendorInit) / sizeof(co5300_lcd_init_cmd_t),
        .flags = {.use_mipi_interface = 0, .use_qspi_interface = 1},
    };
    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = static_cast<gpio_num_t>(BOARD_PIN_LCD_RST);
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_config.bits_per_pixel = BOARD_DISPLAY_BPP;  // 16 (RGB565)
    panel_config.vendor_config = (void*)&vendor_config;
    err = esp_lcd_new_panel_co5300(panel_io_, &panel_config, &panel_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel_co5300 failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_set_gap(panel_, 0x06, 0);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel set gap failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_reset(panel_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel reset failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_init(panel_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel init failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_invert_color(panel_, false);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel invert config failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_mirror(panel_, BOARD_DISPLAY_MIRROR_X, BOARD_DISPLAY_MIRROR_Y);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel mirror config failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_disp_on_off(panel_, true);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel display enable failed (err=%d)", static_cast<int>(err));
        return err;
    }
    // The controller may ignore brightness set before sleep-out/display-on; reapply it now.
    err = SetBrightnessImpl(0xFF);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel brightness init failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // 注：这里曾加过 CO5300 寄存器回读诊断（读 ID / 电源模式），已移除——实测 esp_lcd_panel_io_spi
    // 的 rx_param 不插入任何 dummy 时钟，读回的第 1 字节恒为 dummy，读数无判别意义（曾误据此
    // 得出"面板无响应"的错误结论）。判断面板是否响应请以实际画面为准。

    // 帧缓冲（RGB565，置于 PSRAM；466*466*2 ≈ 434KB，内部 SRAM 放不下）。
    // 须 32 字节（cache line）对齐：否则 esp_cache_msync 因地址/长度未对齐返回
    // ESP_ERR_INVALID_ARG、CPU 写入无法回写；同时避免单帧 434KB 传输要求 SPI 驱动
    // 分配超大私有 TX 缓冲（内部 SRAM 不足 → "Failed to allocate priv TX buffer"）。
    const size_t fb_bytes =
        static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint16_t);
    fb_bytes_aligned_ = (fb_bytes + 31U) & ~31U;  // 向上取整到 32 字节
    fb_ = static_cast<uint16_t*>(
        heap_caps_aligned_alloc(32, fb_bytes_aligned_, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (fb_ == nullptr) {
        ESP_LOGE(kTag, "framebuffer alloc failed (%u bytes); need CONFIG_SPIRAM=y",
                 static_cast<unsigned>(fb_bytes));
        return ESP_ERR_NO_MEM;
    }
    Clear();  // 先铺底色

    // 送显中转缓冲：**Init 阶段预分配一次并复用**（运行时再分配会因应用已占用内部
    // SRAM 而失败——「refresh chunk buffer alloc failed」即此因）。内部 SRAM 免 cache，
    // DMA 直读可见。分块行数取 16（对齐 MOE 板 gc9b72 的 kBlockRows），按可用内存逐级降级
    // （16 → 8 → 1 行），1 行即退化为逐行发送。
    {
        const size_t row_bytes = static_cast<size_t>(w) * sizeof(uint16_t);
        static const int kCandidateRows[] = {16, 8, 1};
        for (int rows : kCandidateRows) {
            const size_t bytes = row_bytes * static_cast<size_t>(rows);
            uint16_t* buf = static_cast<uint16_t*>(heap_caps_aligned_alloc(
                32, (bytes + 31u) & ~static_cast<size_t>(31u),
                MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
            if (buf != nullptr) {
                tx_buf_ = buf;
                tx_rows_ = rows;
                ESP_LOGI(kTag, "tx buffer ready: %d rows (%u bytes, internal SRAM DMA)",
                         rows, static_cast<unsigned>((bytes + 31u) & ~static_cast<size_t>(31u)));
                break;
            }
            ESP_LOGW(kTag, "tx buffer alloc failed for %d rows, trying smaller", rows);
        }
        if (tx_buf_ == nullptr) {
            ESP_LOGE(kTag, "no tx buffer available, display output disabled");
            return ESP_ERR_NO_MEM;
        }
    }

    usable_ = true;

    // 帧缓冲访问互斥（20261101 真机修复）：时钟渲染任务与数字人渲染任务并发送显时，
    // CO5300 panel_io 的事务池（无锁，假定「一个 panel_io 一个使用者」）会被打乱，
    // 双方一起卡在 get_trans_result(portMAX_DELAY) → 唤醒后数字人首帧永不提交、屏幕无猫。
    // 递归互斥（同一任务内可重入：Clear→BlitStrip→FlushFrame 路径不会自锁）。
    send_mutex_ = xSemaphoreCreateRecursiveMutex();
    if (send_mutex_ == nullptr) {
        ESP_LOGW(kTag, "帧缓冲互斥锁创建失败，送显将无并发保护（可能撕裂 / 卡死）");
    }

    // 字体加载已上移应用层（font-render REQ-12 / D-FONT-07）：板级不再内置字体路径，
    // 由应用侧经 framework 字体接口自行加载，便于后续换字体。

    ESP_LOGI(kTag, "display ready: %dx%d RGB565, fb %p", w, h, fb_);
    return ESP_OK;
}

void Co5300DisplayDevice::Poll() {}

// 帧缓冲访问互斥（20261101 真机修复「唤醒后数字人不显示」）：
// CO5300 panel_io 的事务池无锁，假定「一个 panel_io 一个使用者」；真机上时钟渲染任务
// （clock_app）与数字人渲染任务（dhuman）会并发送显（接管瞬间时钟任务尚未退出），
// 双方一起卡在 get_trans_result(portMAX_DELAY) → 首帧永不提交、屏幕无猫。
// 这里把「写帧缓冲」与「读帧缓冲送显」串行化，并在占用期间对外暴露 PushInFlight=true，
// 让渲染方在写帧缓冲前主动避让（数字人 digital_human.cc:170、时钟 clock_app.cc:423 已有避让逻辑）。
void Co5300DisplayDevice::LockFrame() {
    if (send_mutex_ != nullptr) {
        xSemaphoreTakeRecursive(send_mutex_, portMAX_DELAY);
    }
    send_locked_.store(true, std::memory_order_release);
}

void Co5300DisplayDevice::UnlockFrame() {
    send_locked_.store(false, std::memory_order_release);
    if (send_mutex_ != nullptr) {
        xSemaphoreGiveRecursive(send_mutex_);
    }
}

void Co5300DisplayDevice::Clear() {
    if (!usable_ || fb_ == nullptr) {
        return;
    }
    const uint16_t bg = Xrgb8888ToRgb565(kBackdropXrgb);
    const size_t pixels = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    LockFrame();
    for (size_t i = 0; i < pixels; ++i) {
        fb_[i] = bg;
    }
    UnlockFrame();
}

void Co5300DisplayDevice::DrawText(int x, int y, const char* text, uint32_t color) {
    BlitText(x, y, text, color);
}

void Co5300DisplayDevice::DrawTextCentered(const char* text, uint32_t color) {
    if (text == nullptr) {
        return;
    }
    const int text_w = measure_text_lvgl(text, 1);
    const int text_h = FontLineHeight();
    BlitText((width_ - text_w) / 2, (height_ - text_h) / 2, text, color);
}

void Co5300DisplayDevice::DrawTextCenteredAt(const char* text, int y, uint32_t color) {
    if (text == nullptr) {
        return;
    }
    // 水平居中、垂直由调用方给定：供多行布局（钟表的时间行 / 日期行，REQ-32）使用。
    const int text_w = measure_text_lvgl(text, 1);
    BlitText((width_ - text_w) / 2, y, text, color);
}

void Co5300DisplayDevice::BlitText(int origin_x, int origin_y, const char* text, uint32_t color) {
    if (!usable_ || fb_ == nullptr || text == nullptr) {
        return;
    }
    // RGB565 合成：把 4bit 字形覆盖度 a(0..15) 按 alpha 把前景色混入背景像素。
    auto blend = [](uint16_t* p, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        const uint16_t bg = *p;
        const uint8_t br = (bg >> 11) & 0x1F;
        const uint8_t bg6 = (bg >> 5) & 0x3F;
        const uint8_t bb = bg & 0x1F;
        const uint8_t br8 = static_cast<uint8_t>((br << 3) | (br >> 2));
        const uint8_t bg8 = static_cast<uint8_t>((bg6 << 2) | (bg6 >> 4));
        const uint8_t bb8 = static_cast<uint8_t>((bb << 3) | (bb >> 2));
        const float t = a / 15.0f;
        const uint8_t nr = static_cast<uint8_t>(br8 + (r - br8) * t);
        const uint8_t ng = static_cast<uint8_t>(bg8 + (g - bg8) * t);
        const uint8_t nb = static_cast<uint8_t>(bb8 + (b - bb8) * t);
        *p = static_cast<uint16_t>(((nr >> 3) << 11) | ((ng >> 2) << 5) | (nb >> 3));
    };

    // 主路径：矢量字体（tiny_ttf，display_font 引擎）光栅化，一套 TTF 运行时缩放到目标字号。
    // 基线 = 文本行盒顶部 + 上升量；缺字形 / 字体未加载时按占位宽度前进，不崩（REQ-11）。
    // 20261101：写帧缓冲与送显互斥（同 BlitStrip，避免与在途送显并发读写）。
    SetFontSize(kFontScale);
    int pen_x = origin_x;
    const int baseline_y = origin_y + FontAscent();
    LockFrame();
    int i = 0;
    while (true) {
        const uint32_t cp = utf8_next(text, &i);
        if (cp == 0) {
            break;
        }
        if (font_has_glyph(cp)) {
            blit_glyph(cp, pen_x, baseline_y, color, 1, fb_, width_, height_, blend);
            pen_x += font_adv_px(cp, 1);
        } else {
            pen_x += 8;  // 缺字形占位：按 8px 前进
        }
    }
    UnlockFrame();
}

void Co5300DisplayDevice::Refresh() {
    SendRegion(0, 0, width_, height_);
}

// 子矩形送显（20261101 真机修复）：只推 [x1,y1)–[x2,y2) 区域。
//
// 此前本板未覆写该入口 → 落到框架基类的「退化为整屏 FlushFrame()」，使数字人**每个增量脏区
// 帧**都整屏送显 434KB（cache 回写 + 30 块 QSPI 分块，单帧 50~150ms，远超其 40ms 帧预算），
// 与时钟渲染任务并发时更会把 panel_io 事务池打乱 → 双方卡死、首帧永不提交。
void Co5300DisplayDevice::FlushFrameRect(int x1, int y1, int x2, int y2) {
    SendRegion(x1, y1, x2, y2);
}

// 送显子区域（开区间 [x0,x1)×[y0,y1)）：cache 回写 + 分块 QSPI 推送。
// 帧缓冲访问全程持 send_mutex_（与 BlitStrip 写路径互斥），保证「读帧缓冲送显」不会与
// 另一任务「写帧缓冲」并发（撕裂 / 事务池竞态）。
bool Co5300DisplayDevice::SendRegion(int x0, int y0, int x1, int y1) {
    if (!usable_ || panel_ == nullptr || fb_ == nullptr) {
        return false;
    }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > width_) x1 = width_;
    if (y1 > height_) y1 = height_;
    if (x1 <= x0 || y1 <= y0) {
        return false;   // 空区域：无事可送
    }

    LockFrame();
    bool ok = true;

    // ── 关键：帧缓冲在 PSRAM（S3 上 cacheable），CPU 写入的像素停留在 cache 里，
    // GPDMA 直读 PSRAM 会绕过 cache 拿到**旧数据**（初始全 0）→ 面板收到全 0 → 黑屏。
    // 官方 LcdDisplay/LVGL 路径的 buffer 在内部 SRAM（无 cache）故无此问题。
    // 因此送显前必须把 cache 回写（writeback）到 PSRAM，且地址/长度需 cache-line 对齐
    // （fb_ 已 32 字节对齐，fb_bytes_aligned_ 已向上取整到 32 → 满足）。
    // 注：行宽 466×2=932 字节非 32 的倍数，**子矩形无法按行对齐回写**，故仍统一整帧回写
    // （回写是纯内存操作，代价远小于 SPI 传输；省下的是 QSPI 传输量）。
    if (fb_bytes_aligned_ > 0) {
        const esp_err_t sync =
            esp_cache_msync(fb_, fb_bytes_aligned_, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
        if (sync != ESP_OK) {
            ESP_LOGE(kTag, "cache msync failed (err=%d), 画面可能是陈旧数据", static_cast<int>(sync));
            ok = false;
        } else {
            ESP_LOGD(kTag, "cache writeback ok (%u bytes)", static_cast<unsigned>(fb_bytes_aligned_));
        }
    }
    // 分块送显：每块 tx_rows_ 行，经内部 SRAM 缓冲中转（内部 SRAM 无 cache，DMA 可见）。
    // 缓冲在 Init 时已预分配（运行时分配会因应用占用内部 SRAM 而失败）。
    // RGB565 字节序修正（**花屏根因**，做法对齐 MOE 板 gc9b72 的 20261025 花屏修复）：
    // 屏侧 SPI 线上要求**大端（高字节在前）**，而本工程全链路（EAF 引擎/帧缓冲/文本栅格）
    // 均为小端 → 必须在上线（tx_color）前逐像素交换 16 位。白 0xFFFF/黑 0x0000 交换不变，
    // 故纯文本/黑白画面不暴露，彩色画面则表现为「文字清晰 + 背景彩噪」的花屏。
    // 帧缓冲 fb_ 保持小端（供 BlitText 同域做 alpha 混合），**仅此一处交换，勿在别处重复**。
    const int cols = x1 - x0;
    for (int y = y0; y < y1; y += tx_rows_) {
        const int rows = (y1 - y < tx_rows_) ? (y1 - y) : tx_rows_;
        for (int r = 0; r < rows; ++r) {
            const uint16_t* src = fb_ + static_cast<size_t>(y + r) * width_ + x0;
            uint16_t* dst = tx_buf_ + static_cast<size_t>(r) * cols;
            for (int i = 0; i < cols; ++i) {
                dst[i] = static_cast<uint16_t>(__builtin_bswap16(src[i]));
            }
        }
        const esp_err_t draw = esp_lcd_panel_draw_bitmap(panel_, x0, y, x1, y + rows, tx_buf_);
        if (draw != ESP_OK) {
            ESP_LOGW(kTag, "draw_bitmap chunk y=%d failed (err=%d)", y, static_cast<int>(draw));
            ok = false;
            break;
        }
    }

    UnlockFrame();
    return ok;
}

void Co5300DisplayDevice::BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) {
    // EAF 引擎输出通道（clock-theme REQ-14）：帧缓冲本就是 RGB565，条带逐行直拷。
    // 与 Refresh() 同源策略：只写 PSRAM 帧缓冲，送显由 FlushFrame()/FlushFrameRect() 触发。
    // 20261101：写帧缓冲与「读帧缓冲送显」互斥（防撕裂 / panel_io 事务池竞态）。
    if (!usable_ || fb_ == nullptr || rgb565 == nullptr) {
        return;
    }
    const int x_end = (x2 < width_) ? x2 : width_;
    const int y_end = (y2 < height_) ? y2 : height_;
    if (x1 < 0 || y1 < 0 || x1 >= x_end || y1 >= y_end) {
        return;
    }
    const size_t row_bytes = static_cast<size_t>(x_end - x1) * sizeof(uint16_t);
    LockFrame();
    for (int y = y1; y < y_end; ++y) {
        memcpy(fb_ + static_cast<size_t>(y) * width_ + x1,
               rgb565 + static_cast<size_t>(y - y1) * (x_end - x1), row_bytes);
    }
    UnlockFrame();
}

void Co5300DisplayDevice::FlushFrame() {
    // 整帧完成：沿用既有逐行送显（PSRAM → 内部 SRAM 行缓冲 → draw_bitmap）。
    Refresh();
}

void Co5300DisplayDevice::SetBacklight(bool on) {
    backlight_on_ = on;
    const esp_err_t err = SetBrightnessImpl(on ? 0xFF : 0x00);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "set brightness failed (err=%d)", static_cast<int>(err));
    }
}

esp_err_t Co5300DisplayDevice::SetBrightnessImpl(uint8_t brightness) {
    if (panel_io_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    uint8_t data[1] = {brightness};
    int lcd_cmd = 0x51;
    lcd_cmd &= 0xff;
    lcd_cmd <<= 8;
    lcd_cmd |= (0x02ULL) << 24;  // LCD_OPCODE_WRITE_CMD
    return esp_lcd_panel_io_tx_param(panel_io_, lcd_cmd, &data, sizeof(data));
}

void Co5300DisplayDevice::SetBrightness(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    // 映射 0–100 → 0–255（CO5300 0x51 亮度寄存器），真调 AMOLED 背光（AC-5a）。
    const uint8_t v = static_cast<uint8_t>(static_cast<int>(percent) * 255 / 100);
    const esp_err_t err = SetBrightnessImpl(v);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "set brightness %d failed (err=%d)", percent, static_cast<int>(err));
    }
}

bool Co5300DisplayDevice::BacklightOn() const { return backlight_on_; }

void Co5300DisplayDevice::Render(int view_id) { (void)view_id; }

}  // namespace board_ws175c
