// moe_rgb.cc — D10 灯具（WS2812 灯链）适配器实现（20261106_split-device-settings 批 B3）。
//
// 驱动范式复用原工程 led_strip（RMT）：led_strip_new_rmt_device + set_pixel/refresh，
// 颜色顺序 GRB（LED_STRIP_COLOR_COMPONENT_FMT_GRB）、WS2812 型号、10MHz RMT 分辨率。
// 只执行不决策：仲裁在应用侧氛围灯状态对象（ambient_light_light.h，DEC-5）；
// Init 失败仅告警降级（SetRgb 恒 false＝不支持），不阻断启动（AC-5②③）。
// WS2812 无独立亮度通道：亮度即 RGB 分量整体幅值（分量越大越亮，data-model.md 取值口径）。

#include <esp_log.h>
#include <esp_err.h>

#include "config.h"
#include "moe_devices.h"

static const char* const kTag = "RgbLed";

namespace board_moe {

esp_err_t RgbLedDevice::Init() {
    led_strip_config_t strip_config = {};
    strip_config.strip_gpio_num = BOARD_PIN_RGB_DIN;
    strip_config.max_leds = BOARD_RGB_LED_COUNT;
    strip_config.color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB;
    strip_config.led_model = LED_MODEL_WS2812;

    led_strip_rmt_config_t rmt_config = {};
    rmt_config.resolution_hz = 10 * 1000 * 1000;  // 10MHz（原工程同款）

    const esp_err_t err = led_strip_new_rmt_device(&strip_config, &rmt_config, &strip_);
    if (err != ESP_OK) {
        // 驱动初始化失败：降级不阻断（数值链路照常，SetRgb 返回不支持、可观察一次失败，AC-5③）。
        ESP_LOGE(kTag, "WS2812 RMT init failed (gpio=%d): %s（降级：SetRgb 返回不支持）",
                 BOARD_PIN_RGB_DIN, esp_err_to_name(err));
        strip_ = nullptr;
        ready_ = false;
        return err;
    }
    ready_ = true;
    led_strip_clear(strip_);  // 上电默认灭（默认色 (0,0,0)，未写入时灯保持灭，CHK-4）
    ESP_LOGI(kTag, "WS2812 ready (gpio=%d, leds=%d, GRB)", BOARD_PIN_RGB_DIN, BOARD_RGB_LED_COUNT);
    return ESP_OK;
}

bool RgbLedDevice::SetRgb(int32_t r, int32_t g, int32_t b) {
    if (!ready_ || strip_ == nullptr) {
        return false;  // 无灯板 / 未就绪 ⇒ 不支持（framework 默认语义，AC-5②降级）
    }
    // 整条灯链同色点亮：遍历 0..BOARD_RGB_LED_COUNT-1 逐颗 set_pixel 后统一 refresh
    // （灯链长度已由 BOARD_RGB_LED_COUNT 声明，本函数不再写死单颗）。
    esp_err_t err = ESP_OK;
    for (int i = 0; i < BOARD_RGB_LED_COUNT; ++i) {
        err = led_strip_set_pixel(strip_, i, r, g, b);
        if (err != ESP_OK) {
            break;  // 任一颗写入失败即中止，避免半写入灯链
        }
    }
    if (err == ESP_OK) {
        err = led_strip_refresh(strip_);  // RMT 写出物理帧
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "SetRgb(%d,%d,%d) failed: %s", (int)r, (int)g, (int)b, esp_err_to_name(err));
        return false;
    }
    return true;
}

}  // namespace board_moe
