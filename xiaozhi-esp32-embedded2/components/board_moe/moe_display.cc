// MOE-CAT XD 板 D4 显示适配器实现（REQ-5 / REQ-6，每设备一个 .cc 的 REQ-23 纪律）。
//
// 通路：Init() 以板级配置建 SPI2 四线总线 + panel_io，按原始工程（MOE_CAT_XD_HARDWARE_TEST_V1
// 的 gc9b72_t210b10.c，已实机跑通）**保序**下发 GC9B72 上电初始化表，再分配 RGB565 帧缓冲
//（PSRAM，32 字节对齐）。本设备只提供显示绘制实现，不持有任何业务文案 —— 文本统一由
// framework 的矢量字体引擎（display_font.h）光栅化，具体显示内容由调用方经 DrawText 传入。
//
// 为什么不用 esp_lcd_panel_* 面板驱动：registry 无 GC9B72 面板驱动，且该屏的点亮依赖这份
// 从实机工程提取的 61 条初始化表（收尾 COLMOD=0x05），套其它控制器的默认表会点不亮。

#include "moe_devices.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_cache.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "config.h"

#include "display_font.h"

namespace board_moe {
namespace {

constexpr const char* kTag = "moe.display";

// 底色与字色（XRGB8888）。圆屏为深色底 + 浅色字。
constexpr uint32_t kBackdropXrgb = 0xFF181820;  // 近黑（圆屏黑边更自然）
constexpr uint32_t kInkXrgb = 0xFFFFFFFF;       // 白

// 矢量字体目标字号(px)；BlitText 经 SetFontSize 应用。
constexpr int kFontScale = 32;

// 分块送显行数：单块 16 行 × 360 × 2B = 11520B —— 既减少命令开销，又避免要求 SPI 驱动
// 为单笔整帧（253KB）传输分配内部 SRAM 私有 TX 缓冲而失败（同 1.75C 板纪律）。
constexpr int kBlockRows = 16;

// TE 同步等待上限：面板刷新周期约 16.7ms（60Hz），留一倍余量；超时说明 TE 信号缺失
// （面板未输出 / 接线异常），直接送显降级为无同步（AC-20 兜底：不阻塞、不报错刷屏）。
constexpr int kTeWaitTimeoutMs = 30;

// TE 缺失判定阈值（20261108）：连续这么多帧等待超时即判 TE 信号缺失（PCB 未接 / 面板未输出），
// 此后跳过等待，避免每帧白等满 kTeWaitTimeoutMs。TE 正常时脉冲周期 < 超时、每帧必命中，不会误判。
constexpr uint32_t kTeMissingThreshold = 8;
// TE 诊断日志周期：每多少帧打印一次命中/超时统计，供真机确认 GPIO8 TE 健康。
constexpr uint32_t kTeLogEveryFrames = 200;

// XRGB8888 → RGB565（仅取 RGB 分量，忽略 alpha）。
uint16_t Xrgb8888ToRgb565(uint32_t c) {
    const uint8_t r = (c >> 16) & 0xFF;
    const uint8_t g = (c >> 8) & 0xFF;
    const uint8_t b = c & 0xFF;
    return static_cast<uint16_t>(((static_cast<uint16_t>(r >> 3) << 11) |
                                  (static_cast<uint16_t>(g >> 2) << 5) |
                                  static_cast<uint16_t>(b >> 3)));
}

struct InitCmd {
    uint8_t cmd;
    uint8_t len;
    uint8_t delay_ms;
    uint8_t data[32];
};

// GC9B72（T210B10-C12-04）上电初始化表：61 条，**顺序与原始工程逐条一致**，
// 不得重排 / 套用其它控制器默认表。末尾 COLMOD(0x3A)=0x05 为最终像素格式（RGB565 字节序）。
constexpr InitCmd kGc9b72Init[] = {
    {0xFE, 0, 0, {0}}, {0xEF, 0, 0, {0}},
    {0x80, 1, 0, {0x19}}, {0x82, 1, 0, {0x09}}, {0x83, 1, 0, {0x03}},
    {0x88, 1, 0, {0x00}}, {0x89, 1, 0, {0x38}}, {0x8A, 1, 0, {0x40}},
    {0x8B, 1, 0, {0x0A}}, {0x8C, 1, 0, {0x00}}, {0x81, 1, 0, {0xFF}},
    {0x84, 1, 0, {0xFF}}, {0x85, 1, 0, {0xFF}}, {0x86, 1, 0, {0xFF}},
    {0x87, 1, 0, {0xFF}}, {0x8E, 1, 0, {0xFF}}, {0x8F, 1, 0, {0xFF}},
    {0x98, 1, 0, {0x3E}}, {0x99, 1, 0, {0x3E}}, {0x7D, 1, 0, {0x72}},
    {0x70, 10, 0, {0x02, 0x03, 0x03, 0x06, 0x03, 0x03, 0x09, 0x07, 0x09, 0x03}},
    {0x90, 4, 0, {0x06, 0x06, 0x01, 0x01}},
    {0x93, 3, 0, {0x02, 0xFF, 0x00}},
    {0xCB, 1, 0, {0x02}}, {0xFB, 2, 0, {0x00, 0x00}}, {0xF6, 1, 0, {0xC0}},
    {0x6C, 7, 0, {0x00, 0x00, 0x22, 0x00, 0xCC, 0x04, 0x58}},
    {0xAA, 2, 0, {0x0B, 0x00}}, {0xEC, 1, 0, {0x07}}, {0xF9, 1, 0, {0x40}},
    {0xEB, 2, 0, {0x01, 0x67}},
    {0x74, 6, 0, {0x01, 0x60, 0x00, 0x00, 0x00, 0x00}},
    {0xB5, 3, 0, {0x14, 0x14, 0x14}},
    {0x6E, 32, 0, {0x0B, 0x0B, 0x09, 0x09, 0x13, 0x13, 0x11, 0x11,
                   0x16, 0x15, 0x01, 0x04, 0x00, 0x0D, 0x1D, 0x00,
                   0x00, 0x1D, 0x0D, 0x00, 0x04, 0x08, 0x15, 0x16,
                   0x12, 0x12, 0x14, 0x14, 0x0A, 0x0A, 0x0C, 0x0C}},
    {0x60, 4, 0, {0x38, 0x1C, 0x13, 0x56}},
    {0x61, 4, 0, {0xF8, 0x0A, 0x13, 0x56}},
    {0x62, 4, 0, {0xF8, 0x0B, 0x13, 0x56}},
    {0x63, 4, 0, {0x38, 0x1C, 0x13, 0x56}},
    {0x64, 6, 0, {0x38, 0x20, 0x72, 0xF8, 0x13, 0x56}},
    {0x65, 6, 0, {0x78, 0x1A, 0x70, 0x0B, 0x56, 0x13}},
    {0x66, 6, 0, {0x38, 0x24, 0x72, 0xFC, 0x13, 0x56}},
    {0x68, 7, 0, {0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A}},
    {0x69, 7, 0, {0xB3, 0x08, 0x0E, 0x08, 0x0E, 0x0A, 0x0A}},
    {0x6A, 2, 0, {0x00, 0x00}},
    {0x3A, 1, 0, {0x05}}, {0x36, 1, 0, {0x00}},
    {0x7C, 2, 0, {0xB6, 0x29}}, {0xAC, 1, 0, {0x40}}, {0xC3, 1, 0, {0x1A}},
    {0xC4, 1, 0, {0x24}}, {0xC9, 1, 0, {0x2F}},
    {0xF0, 6, 0, {0x11, 0x17, 0x08, 0x06, 0x05, 0x38}},
    {0xF1, 6, 0, {0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F}},
    {0xF2, 6, 0, {0x11, 0x17, 0x08, 0x06, 0x05, 0x38}},
    {0xF3, 6, 0, {0x4D, 0x72, 0x72, 0x2D, 0x34, 0x8F}},
    {0xB4, 1, 0, {0x0A}}, {0x35, 1, 0, {0x00}},
    {0xFE, 0, 0, {0}}, {0xEE, 0, 0, {0}},
    {0x11, 0, 20, {0}}, {0x29, 0, 20, {0}},
};

}  // namespace

esp_err_t Gc9b72DisplayDevice::Init() {
    const int w = BOARD_DISPLAY_WIDTH;
    const int h = BOARD_DISPLAY_HEIGHT;
    width_ = w;
    height_ = h;

    // 先拉低「输出锁存」：背光灭，避免初始化过程中出现花屏闪一下。
    gpio_config_t bl_cfg = {};
    bl_cfg.pin_bit_mask = 1ULL << BOARD_PIN_LCD_BL;
    bl_cfg.mode = GPIO_MODE_OUTPUT;
    bl_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    bl_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    bl_cfg.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&bl_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "backlight gpio config failed (err=%d)", static_cast<int>(err));
        return err;
    }
    gpio_set_level(static_cast<gpio_num_t>(BOARD_PIN_LCD_BL), 0);

    // 背光 PWM（LEDC）：BOARD_PIN_LCD_BL(GPIO2) 经 MOSFET 驱动，用 LEDC 通道做百分比调光（AC-5b）。
    // 先配 LEDC 定时器/通道并把占空比置 0，保持背光灭直到 Init 末 SetBacklight(true) 复算。
    {
        ledc_timer_config_t ledc_timer = {};
        ledc_timer.speed_mode = LEDC_LOW_SPEED_MODE;
        ledc_timer.duty_resolution = LEDC_TIMER_8_BIT;  // 占空比 0..255
        ledc_timer.timer_num = LEDC_TIMER_0;
        ledc_timer.freq_hz = 1000;
        ledc_timer.clk_cfg = LEDC_AUTO_CLK;
        ledc_timer_config(&ledc_timer);
        ledc_channel_config_t ledc_ch = {};
        ledc_ch.gpio_num = BOARD_PIN_LCD_BL;
        ledc_ch.speed_mode = LEDC_LOW_SPEED_MODE;
        ledc_ch.channel = LEDC_CHANNEL_0;
        ledc_ch.intr_type = LEDC_INTR_DISABLE;
        ledc_ch.timer_sel = LEDC_TIMER_0;
        ledc_ch.duty = 0;
        ledc_ch.hpoint = 0;
        ledc_channel_config(&ledc_ch);
    }

    // SPI2 四线总线（GC9B72 走标准 4-Wire SPI，非 quad）。
    spi_bus_config_t buscfg = {};
    buscfg.sclk_io_num = BOARD_PIN_LCD_SCLK;
    buscfg.mosi_io_num = BOARD_PIN_LCD_MOSI;
    buscfg.miso_io_num = BOARD_PIN_LCD_MISO;
    buscfg.quadwp_io_num = GPIO_NUM_NC;
    buscfg.quadhd_io_num = GPIO_NUM_NC;
    // 与 1.75C 板同款纪律：data0..data3 与 mosi/miso/quadwp/quadhd 两套字段名都显式赋值，
    // 避免其一为 0 被驱动当成 GPIO0 配置（"GPIO 0 is conflict" 的来源）。
    buscfg.data0_io_num = BOARD_PIN_LCD_MOSI;
    buscfg.data1_io_num = BOARD_PIN_LCD_MISO;
    buscfg.data2_io_num = GPIO_NUM_NC;
    buscfg.data3_io_num = GPIO_NUM_NC;
    buscfg.data4_io_num = GPIO_NUM_NC;
    buscfg.data5_io_num = GPIO_NUM_NC;
    buscfg.data6_io_num = GPIO_NUM_NC;
    buscfg.data7_io_num = GPIO_NUM_NC;
    buscfg.max_transfer_sz = w * h * static_cast<int>(sizeof(uint16_t));
    err = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "spi_bus_initialize failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // 面板 IO（4-Wire SPI：DC 线区分命令 / 参数）。
    esp_lcd_panel_io_spi_config_t io_config = {};
    io_config.cs_gpio_num = static_cast<gpio_num_t>(BOARD_PIN_LCD_CS);
    io_config.dc_gpio_num = static_cast<gpio_num_t>(BOARD_PIN_LCD_DC);
    io_config.spi_mode = 0;
    io_config.pclk_hz = BOARD_DISPLAY_SPI_HZ;
    io_config.trans_queue_depth = 10;
    io_config.lcd_cmd_bits = 8;
    io_config.lcd_param_bits = 8;
    err = esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &panel_io_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "panel_io_spi failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // 复位：拉低 10ms → 拉高 120ms（与原始工程 gc9b72_t210b10_init 的时序一致）。
    gpio_config_t rst_cfg = {};
    rst_cfg.pin_bit_mask = 1ULL << BOARD_PIN_LCD_RST;
    rst_cfg.mode = GPIO_MODE_OUTPUT;
    rst_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    rst_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    rst_cfg.intr_type = GPIO_INTR_DISABLE;
    err = gpio_config(&rst_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "reset gpio config failed (err=%d)", static_cast<int>(err));
        return err;
    }
    gpio_set_level(static_cast<gpio_num_t>(BOARD_PIN_LCD_RST), 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(static_cast<gpio_num_t>(BOARD_PIN_LCD_RST), 1);
    vTaskDelay(pdMS_TO_TICKS(120));

    // 驱动前置（原始工程 preamble）：MADCTL + COLMOD(0x55)，随后由表中 0x3A=0x05 覆盖为最终值。
    const uint8_t madctl = 0x00;
    const uint8_t colmod_preamble = 0x55;
    err = esp_lcd_panel_io_tx_param(panel_io_, 0x36, &madctl, 1);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "tx 0x36 failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_io_tx_param(panel_io_, 0x3A, &colmod_preamble, 1);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "tx 0x3A preamble failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // 61 条初始化表：逐条保序下发，表内 delay 按条生效。
    for (size_t i = 0; i < sizeof(kGc9b72Init) / sizeof(kGc9b72Init[0]); ++i) {
        const InitCmd* p = &kGc9b72Init[i];
        err = esp_lcd_panel_io_tx_param(panel_io_, p->cmd, p->len ? p->data : nullptr, p->len);
        if (err != ESP_OK) {
            ESP_LOGE(kTag, "init cmd #%u (0x%02X) failed (err=%d)", static_cast<unsigned>(i),
                     p->cmd, static_cast<int>(err));
            return err;
        }
        if (p->delay_ms) {
            vTaskDelay(pdMS_TO_TICKS(p->delay_ms));
        }
    }

    // 收尾：MADCTL 复位朝向 + Display ON(0x29)，再开背光。
    err = esp_lcd_panel_io_tx_param(panel_io_, 0x36, &madctl, 1);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "tx 0x36 tail failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = esp_lcd_panel_io_tx_param(panel_io_, 0x29, nullptr, 0);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "display on failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // TE（Tearing Effect）同步（20261025_te-sync / AC-20）：整帧直写 GRAM 约 104ms/帧（@20MHz）
    // 远长于面板刷新周期（约 16.7ms），不与扫描同步时写入边界与扫描线相撞会在动画内容下呈现
    // 横向撕裂条带（静态文本相邻帧几乎相同故不可见）。TE 开启命令（0x35 0x00）已含在 61 条表
    // 内（面板一直在输出 TE 脉冲，此前固件从未监听）；此处重发一次为幂等显式锚点，表本体不变。
    const uint8_t te_on = 0x00;
    err = esp_lcd_panel_io_tx_param(panel_io_, 0x35, &te_on, 1);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "tx 0x35 (TE on) failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // LCD_TE（GPIO8）输入 + 边沿中断：ISR 释放二值信号量，PushFrame 送显前取用。
    // 注册失败仅告警降级（PushFrame 判 te_sem_ 为空即跳过等待），不阻断显示可用。
    te_sem_ = xSemaphoreCreateBinary();
    if (te_sem_ == nullptr) {
        ESP_LOGW(kTag, "TE 信号量创建失败，送显降级为无 TE 同步");
    } else {
        gpio_config_t te_cfg = {};
        te_cfg.pin_bit_mask = 1ULL << BOARD_PIN_LCD_TE;
        te_cfg.mode = GPIO_MODE_INPUT;
        te_cfg.pull_up_en = GPIO_PULLUP_ENABLE;  // 面板未驱动时保持高电平，避免悬空误触发
        te_cfg.intr_type = GPIO_INTR_ANYEDGE;
        esp_err_t te_err = gpio_config(&te_cfg);
        if (te_err == ESP_OK) {
            // ISR 服务可能已被其它组件安装（返回 INVALID_STATE 视为可用）。
            te_err = gpio_install_isr_service(0);
            if (te_err == ESP_OK || te_err == ESP_ERR_INVALID_STATE) {
                te_err = gpio_isr_handler_add(static_cast<gpio_num_t>(BOARD_PIN_LCD_TE),
                                              TeEdgeHandler, this);
            }
        }
        if (te_err != ESP_OK) {
            ESP_LOGW(kTag, "TE 中断注册失败（err=%d），送显降级为无 TE 同步",
                     static_cast<int>(te_err));
        }
    }

    // 帧缓冲（RGB565，置于 PSRAM；360*360*2 = 259200B，内部 SRAM 放不下）。
    // 须 32 字节（cache line）对齐，否则 esp_cache_msync 因地址 / 长度未对齐返回
    // ESP_ERR_INVALID_ARG、CPU 写入无法回写。
    const size_t fb_bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint16_t);
    fb_bytes_aligned_ = (fb_bytes + 31U) & ~31U;
    fb_ = static_cast<uint16_t*>(
        heap_caps_aligned_alloc(32, fb_bytes_aligned_, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (fb_ == nullptr) {
        ESP_LOGE(kTag, "framebuffer alloc failed (%u bytes); need CONFIG_SPIRAM=y",
                 static_cast<unsigned>(fb_bytes));
        return ESP_ERR_NO_MEM;
    }
    // 整帧送显中转缓冲（内部 SRAM，DMA 可直访）：Init 时一次性分配并常驻，
    // 避免每帧 heap_caps_aligned_alloc/free 11KB 内部 SRAM 造成碎片 / 偶发分配失败
    //（GPDMA 无法直访 cacheable PSRAM，必须经内部 SRAM 中转，同 1.75C 板纪律）。
    const size_t block_bytes = static_cast<size_t>(w) * kBlockRows * sizeof(uint16_t);
    refresh_block_cap_bytes_ = (block_bytes + 31U) & ~31U;
    refresh_block_ = static_cast<uint16_t*>(
        heap_caps_aligned_alloc(32, refresh_block_cap_bytes_, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if (refresh_block_ == nullptr) {
        ESP_LOGE(kTag, "refresh block alloc failed (%u bytes); need more internal SRAM",
                 static_cast<unsigned>(refresh_block_cap_bytes_));
        usable_ = false;
        return ESP_ERR_NO_MEM;
    }

    Clear();  // 先铺底色

    usable_ = true;
    SetBacklight(true);

    // 帧缓冲访问互斥（20261101，与 1.75C 板同款纪律）：递归互斥（同一任务内可重入：
    // Clear→BlitStrip→FlushFrame 路径不会自锁）。
    send_mutex_ = xSemaphoreCreateRecursiveMutex();
    if (send_mutex_ == nullptr) {
        ESP_LOGW(kTag, "帧缓冲互斥锁创建失败，送显将无并发保护（可能撕裂 / 卡死）");
    }

    ESP_LOGI(kTag, "display ready: %dx%d RGB565 @%dHz, fb %p (%uB)", w, h,
             static_cast<int>(BOARD_DISPLAY_SPI_HZ), fb_, static_cast<unsigned>(fb_bytes));
    return ESP_OK;
}

void Gc9b72DisplayDevice::Poll() {}

// 帧缓冲访问互斥（20261101，与 1.75C 板同款纪律）：
// 本板 panel_io 走 esp_lcd_new_panel_io_spi，其**事务池无锁**（假定「一个 panel_io 一个使用者」）；
// 时钟渲染任务与数字人渲染任务并发送显时会互相阻塞在 get_trans_result(portMAX_DELAY)
// → 双方一起卡死（真机 175C 现场：接管日志齐全但首帧永不提交、时钟渲染任务也不退出）。
// 这里把「写帧缓冲」与「读帧缓冲送显」串行化，并在占用期间对外暴露 PushInFlight=true，
// 让渲染方在写帧缓冲前主动避让（数字人 digital_human.cc:170、时钟 clock_app.cc:423 已有避让逻辑）。
bool Gc9b72DisplayDevice::LockFrame(TickType_t wait_ticks) {
    if (send_mutex_ != nullptr &&
        xSemaphoreTakeRecursive(send_mutex_, wait_ticks) != pdTRUE) {
        return false;   // 持锁方（esp_lcd 事务/TE 等待）异常滞留时不可无限等，交由调用方跳过本帧
    }
    send_locked_.store(true, std::memory_order_release);
    return true;
}

void Gc9b72DisplayDevice::UnlockFrame() {
    send_locked_.store(false, std::memory_order_release);
    if (send_mutex_ != nullptr) {
        xSemaphoreGiveRecursive(send_mutex_);
    }
}

void Gc9b72DisplayDevice::Clear() {
    if (!usable_ || fb_ == nullptr) {
        return;
    }
    const uint16_t bg = Xrgb8888ToRgb565(kBackdropXrgb);
    const size_t pixels = static_cast<size_t>(width_) * static_cast<size_t>(height_);
    if (!LockFrame()) {
        ESP_LOGW(kTag, "帧缓冲锁等待超时，跳过本次整屏清底");
        return;
    }
    for (size_t i = 0; i < pixels; ++i) {
        fb_[i] = bg;
    }
    UnlockFrame();
}

void Gc9b72DisplayDevice::DrawText(int x, int y, const char* text, uint32_t color) {
    BlitText(x, y, text, color);
}

void Gc9b72DisplayDevice::DrawTextCentered(const char* text, uint32_t color) {
    if (text == nullptr) {
        return;
    }
    const int text_w = measure_text_lvgl(text, 1);
    const int text_h = FontLineHeight();
    BlitText((width_ - text_w) / 2, (height_ - text_h) / 2, text, color);
}

void Gc9b72DisplayDevice::DrawTextCenteredAt(const char* text, int y, uint32_t color) {
    if (text == nullptr) {
        return;
    }
    const int text_w = measure_text_lvgl(text, 1);
    BlitText((width_ - text_w) / 2, y, text, color);
}

void Gc9b72DisplayDevice::BlitText(int origin_x, int origin_y, const char* text, uint32_t color) {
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

    // 矢量字体（display_font 引擎）光栅化，一套 TTF 运行时缩放到目标字号；
    // 缺字形 / 字体未加载时按占位宽度前进，不崩。
    // 20261101：写帧缓冲与送显互斥（同 BlitStrip，避免与在途送显并发读写）。
    SetFontSize(kFontScale);
    int pen_x = origin_x;
    const int baseline_y = origin_y + FontAscent();
    if (!LockFrame()) {
        ESP_LOGW(kTag, "帧缓冲锁等待超时，跳过本次文本绘制");
        return;
    }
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

esp_err_t Gc9b72DisplayDevice::PushPixels(int x1, int y1, int x2, int y2, const uint16_t* rgb565) {
    if (panel_io_ == nullptr || rgb565 == nullptr || x2 <= x1 || y2 <= y1) {
        return ESP_ERR_INVALID_ARG;
    }
    // 列地址 / 行地址（端点为**闭区间**，故末地址 -1），再写 GRAM。
    const uint8_t caset[4] = {static_cast<uint8_t>(x1 >> 8), static_cast<uint8_t>(x1 & 0xFF),
                              static_cast<uint8_t>((x2 - 1) >> 8), static_cast<uint8_t>((x2 - 1) & 0xFF)};
    const uint8_t raset[4] = {static_cast<uint8_t>(y1 >> 8), static_cast<uint8_t>(y1 & 0xFF),
                              static_cast<uint8_t>((y2 - 1) >> 8), static_cast<uint8_t>((y2 - 1) & 0xFF)};
    esp_err_t err = esp_lcd_panel_io_tx_param(panel_io_, 0x2A, caset, sizeof(caset));
    if (err != ESP_OK) {
        return err;
    }
    err = esp_lcd_panel_io_tx_param(panel_io_, 0x2B, raset, sizeof(raset));
    if (err != ESP_OK) {
        return err;
    }
    const size_t bytes = static_cast<size_t>(x2 - x1) * static_cast<size_t>(y2 - y1) * sizeof(uint16_t);
    return esp_lcd_panel_io_tx_color(panel_io_, 0x2C, rgb565, bytes);
}

void Gc9b72DisplayDevice::TeEdgeHandler(void* arg) {
    auto* self = static_cast<Gc9b72DisplayDevice*>(arg);
    if (self->te_sem_ != nullptr) {
        BaseType_t woken = pdFALSE;
        xSemaphoreGiveFromISR(self->te_sem_, &woken);
        if (woken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

void Gc9b72DisplayDevice::PushFrame() {
    // 唯一送显形态（AC-24）：整帧一次 TE 对齐 + 连续写完。本板单 GRAM 无双缓冲，局部/分片
    // 送显会把撕裂缝放大为满屏密集横条（20261101 实机血泪），故 FlushFrameRect 不覆写、数字人
    // 脏区送显经基类退化到此整帧路径。20261108 撤销外部第二轮误引入的 PushRegion 子矩形覆写。
    if (!usable_ || panel_io_ == nullptr || fb_ == nullptr) {
        return;
    }

    // 帧缓冲访问互斥（20261101）：读 fb_ + 送显全程持锁 —— 既避免与其它渲染任务并发写 fb_
    // （撕裂），也避免两个任务共用同一 panel_io 的事务池（esp_lcd_panel_io_spi 事务池无锁，
    // 假定「一个 panel_io 一个使用者」）互相卡死在 get_trans_result(portMAX_DELAY)。
    // 用 RAII 守卫：本函数有中途 return 的错误分支，手动 Lock/Unlock 容易漏解锁。
    struct FrameLock {
        Gc9b72DisplayDevice* self;
        bool locked;
        explicit FrameLock(Gc9b72DisplayDevice* dev) : self(dev), locked(self->LockFrame()) {}
        ~FrameLock() { if (locked) self->UnlockFrame(); }
    } frame_lock(this);
    if (!frame_lock.locked) {
        ESP_LOGW(kTag, "帧缓冲锁等待超时，跳过本次送显");
        return;
    }

    // TE 帧同步（AC-20）+ 自适应降级（20261108）：先排空陈旧信号，再等下一个帧起始边沿
    // （TE 每 ~16.7ms 一脉冲，正常数毫秒内到），使整帧写入起点对齐扫描起始。连续 kTeMissingThreshold
    // 次超时即判 TE 缺失（PCB 未接 / 面板未输出），此后跳过等待——避免每帧白等满 30ms（卡顿源之一）。
    if (te_sem_ != nullptr && !te_missing_) {
        while (xSemaphoreTake(te_sem_, 0) == pdTRUE) {
        }
        if (xSemaphoreTake(te_sem_, pdMS_TO_TICKS(kTeWaitTimeoutMs)) == pdTRUE) {
            ++te_ok_count_;
            te_consecutive_timeouts_ = 0;
        } else {
            ++te_timeout_count_;
            if (++te_consecutive_timeouts_ >= kTeMissingThreshold) {
                te_missing_ = true;
                ESP_LOGW(kTag, "TE 连续 %u 次超时，判定 TE 缺失，跳过同步等待（降级无 TE 送显）",
                         static_cast<unsigned>(kTeMissingThreshold));
            }
        }
    }
    // TE 健康诊断（周期日志）：真机据此确认 GPIO8 是否真有 TE 脉冲（命中递增=正常；超时递增/缺失=异常）。
    if ((++flush_count_ % kTeLogEveryFrames) == 0u) {
        ESP_LOGI(kTag, "TE 统计: 命中=%u 超时=%u 缺失=%d",
                 static_cast<unsigned>(te_ok_count_), static_cast<unsigned>(te_timeout_count_),
                 te_missing_ ? 1 : 0);
    }

    // PSRAM 帧缓冲经 D-cache：送显前须把 CPU 写入回写物理内存，否则 DMA 读到旧数据。整帧回写
    // （fb_ 已 32B 对齐、fb_bytes_aligned_ 取整 32B）；回写是纯内存操作，代价远小于 SPI 传输。
    esp_err_t sync = esp_cache_msync(fb_, fb_bytes_aligned_,
                                     ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_TYPE_DATA);
    if (sync != ESP_OK) {
        ESP_LOGW(kTag, "cache msync failed (err=%d)", static_cast<int>(sync));
    }

    // 中转缓冲（Init 时已分配的内部 SRAM 常驻块）：让 DMA 从不可 cache 的内部 RAM 取数
    //（同 1.75C 板纪律：直接让 GPDMA 读 cacheable PSRAM 在部分板上不稳定，且驱动会尝试分配
    // 内部 DRAM 私有 TX 缓冲而失败）。容量按整行×kBlockRows 分配。
    if (refresh_block_ == nullptr) {
        ESP_LOGE(kTag, "refresh block not allocated");
        return;
    }
    const int cols = width_;
    for (int y = 0; y < height_; y += kBlockRows) {
        const int rows = (y + kBlockRows <= height_) ? kBlockRows : (height_ - y);
        // RGB565 字节序修正（20261025 花屏根因）：GC9B72 SPI 线上要求**大端**（高字节在前），
        // 原厂实机工程经 lvgl_port swap_bytes=1 送达同序；本工程全链路（引擎/fb/文本）为小端，
        // 须在上线（tx_color）前逐像素交换。白 0xFFFF / 黑 0x0000 交换不变，故此前文本钟面
        // 未暴露；彩色画面逐像素颠倒即「文字清晰 + 背景彩噪」的根因。fb 保持小端（供
        // BlitText 以同域做 alpha 混合），仅此一处交换，勿在别处重复。
        for (int r = 0; r < rows; ++r) {
            const uint16_t* src = fb_ + static_cast<size_t>(y + r) * width_;
            uint16_t* dst = refresh_block_ + static_cast<size_t>(r) * cols;
            for (int i = 0; i < cols; ++i) {
                dst[i] = static_cast<uint16_t>(__builtin_bswap16(src[i]));
            }
        }
        const esp_err_t err = PushPixels(0, y, width_, y + rows, refresh_block_);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "push rows %d..%d failed (err=%d)", y, y + rows - 1, static_cast<int>(err));
            break;
        }
    }
}

void Gc9b72DisplayDevice::Refresh() {
    if (!usable_ || panel_io_ == nullptr || fb_ == nullptr) {
        return;
    }
    PushFrame();
}

void Gc9b72DisplayDevice::BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) {
    // EAF / 数字人渲染输出通道：帧缓冲本就是 RGB565，条带逐行直拷（只写像素、不送显）。
    if (!usable_ || fb_ == nullptr || rgb565 == nullptr) {
        return;
    }
    const int x_end = (x2 < width_) ? x2 : width_;
    const int y_end = (y2 < height_) ? y2 : height_;
    if (x1 < 0 || y1 < 0 || x1 >= x_end || y1 >= y_end) {
        return;
    }
    const size_t row_bytes = static_cast<size_t>(x_end - x1) * sizeof(uint16_t);
    if (!LockFrame()) {
        ESP_LOGW(kTag, "帧缓冲锁等待超时，跳过本次条带写入");
        return;
    }
    for (int y = y1; y < y_end; ++y) {
        memcpy(fb_ + static_cast<size_t>(y) * width_ + x1,
               rgb565 + static_cast<size_t>(y - y1) * (x_end - x1), row_bytes);
    }
    UnlockFrame();
}

void Gc9b72DisplayDevice::FlushFrame() {
    // 整帧送显：把 fb_（PSRAM）经内部 SRAM 常驻中转 block 推上面板（见 PushFrame）。
    PushFrame();
}

void* Gc9b72DisplayDevice::GetFramebuffer() {
    // 恒不暴露帧缓冲直取通道：本设备帧缓冲是 **RGB565**（360×360×2B），而当前唯一调用方
    // （main/digital_human 的 QEMU 渲染后端 dh_display_qemu.cc）按 32bpp XRGB8888 直写，
    // 一旦拿到本缓冲就会按 width*height*4 字节写 —— 超出实际缓冲一倍，必然踩坏相邻内存。
    // 故返回 nullptr 令其降级；数字人在真机 GC9B72 上的渲染通道归后续批次统一
    // （改走 DisplayDevice 的 BlitStrip / FlushFrame，见 specs/board-moe design 偏差记录）。
    return nullptr;
}

void Gc9b72DisplayDevice::SetBacklight(bool on) {
    backlight_on_ = on;
    // 经 LEDC PWM 复算占空比：亮=当前亮度百分比，灭=占空比 0（AC-5b）。
    const uint32_t duty = on ? (static_cast<uint32_t>(current_brightness_) * 255u / 100u) : 0u;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

void Gc9b72DisplayDevice::SetBrightness(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    current_brightness_ = percent;
    if (backlight_on_) {
        const uint32_t duty = static_cast<uint32_t>(percent) * 255u / 100u;
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    }
}

void Gc9b72DisplayDevice::Render(int view_id) { (void)view_id; }

}  // namespace board_moe
