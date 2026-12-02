// Waveshare 1.75C 板 D1 触摸适配器实现（REQ-23：每个设备一个 .cc；
// 20261025_touch-wake / REQ-10 / AC-15）。
//
// CST9217（I2C 从机地址固定 0x5A，驱动组件内置宏）：挂 PMU 建立的 I2C 主总线
//（SDA15/SCL14），RST=GPIO2 / INT=GPIO11，坐标变换（swap/mirror）取 config.h 常量
//（与参考工程 xiaozhi-esp32-embedded 1.75 板实机验证同值）。读取机制与参考工程同款：
// 自持任务 20ms 轮询（esp_lcd_touch_read_data + get_coordinates），按压沿判定点击。
// 任一初始化步骤失败仅告警降级（无点击投递、ReadTouch 恒 false），不阻断其它通路。

#include "waveshare_devices.h"

#include "esp_err.h"
#include "esp_lcd_touch_cst9217.h"
#include "esp_log.h"

#include "config.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：ws_touch 经 Launch，kInternalFirst 原值平移）

namespace board_ws175c {

namespace {

constexpr const char* kTag = "ws175c.touch";

// 轮询周期：参考工程 AlarmTouchSwipeTask 同款 20ms（50Hz，点击判定延迟可接受）。
constexpr TickType_t kPollPeriodMs = 20;

}  // namespace

esp_err_t Cst9217TouchDevice::Init() {
    // PMU 先于触摸初始化（装配次序契约），I2C 总线由 PMU 建立并经板级注入共享；缺失 → 告警降级。
    i2c_master_bus_handle_t bus = i2c_bus_;
    if (bus == nullptr) {
        ESP_LOGW(kTag, "i2c bus not ready，触摸降级不可用");
        return ESP_OK;
    }

    // 触摸 I2C panel IO：字段取 ESP_LCD_TOUCH_IO_I2C_CST9217_CONFIG() 宏口径
    //（0x5A 内置地址 / control_phase_bytes=1 / 8bit 命令 / 禁控制相位），400kHz 与总线
    // 其它从设备一致。先零初始化再赋值——宏为不完整指定初始化器，直接用会触发
    // -Werror=missing-field-initializers（工程告警即错误口径）。
    esp_lcd_panel_io_i2c_config_t io_cfg = {};
    io_cfg.dev_addr = ESP_LCD_TOUCH_IO_I2C_CST9217_ADDRESS;
    io_cfg.control_phase_bytes = 1;
    io_cfg.lcd_cmd_bits = 8;
    io_cfg.flags.disable_control_phase = 1;
    io_cfg.scl_speed_hz = 400 * 1000;
    esp_err_t err = esp_lcd_new_panel_io_i2c(bus, &io_cfg, &tp_io_);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "touch panel_io create failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }

    // CST9217 触摸设备：x_max/y_max 取显示分辨率（参考工程口径 -1），RST/INT 与坐标
    // 变换取板级常量（单一写死层），复位/中断均为低有效。先零初始化再赋值
    //（结构体尾部回调/数据字段不使用，避免 -Werror=missing-field-initializers）。
    esp_lcd_touch_config_t tp_cfg = {};
    tp_cfg.x_max = BOARD_DISPLAY_WIDTH - 1;
    tp_cfg.y_max = BOARD_DISPLAY_HEIGHT - 1;
    tp_cfg.rst_gpio_num = static_cast<gpio_num_t>(BOARD_PIN_TOUCH_RST);
    tp_cfg.int_gpio_num = static_cast<gpio_num_t>(BOARD_PIN_TOUCH_INT);
    tp_cfg.levels.reset = 0;
    tp_cfg.levels.interrupt = 0;
    tp_cfg.flags.swap_xy = BOARD_TOUCH_SWAP_XY;
    tp_cfg.flags.mirror_x = BOARD_TOUCH_MIRROR_X;
    tp_cfg.flags.mirror_y = BOARD_TOUCH_MIRROR_Y;
    err = esp_lcd_touch_new_i2c_cst9217(tp_io_, &tp_cfg, &touch_);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "cst9217 create failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }

    // 自持检测任务（创建失败不得静默——L4 纪律：告警降级，触摸不可用但不阻断）。
    // ws_touch 经统一门面 Launch（kInternalFirst），原值平移（4096/优先级4/不绑核，F-9）
    framework::task::TaskSpec ws_touch_spec{"ws_touch", 4096, 4, -1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(ws_touch_spec, Cst9217TouchDevice::TouchTask, this, &task_)) {
        task_ = nullptr;
        ESP_LOGW(kTag, "touch task create failed，触摸降级不可用");
        return ESP_OK;
    }
    ESP_LOGI(kTag, "cst9217 ready (rst=GPIO%d int=GPIO%d)", BOARD_PIN_TOUCH_RST, BOARD_PIN_TOUCH_INT);
    return ESP_OK;
}

bool Cst9217TouchDevice::ReadTouch(int* x, int* y) {
    if (touch_ == nullptr) return false;  // 降级态：恒无触摸
    // 空初始化列表（全字段零值）：`= {0}` 只显式初始化首个成员，
    // 会触发 -Werror=missing-field-initializers。
    esp_lcd_touch_point_data_t pt[1] = {};
    uint8_t cnt = 1;
    esp_lcd_touch_read_data(touch_);
    if (esp_lcd_touch_get_data(touch_, pt, &cnt, 1) == ESP_OK && cnt > 0) {
        if (x) *x = pt[0].x;
        if (y) *y = pt[0].y;
        return true;
    }
    return false;
}

void Cst9217TouchDevice::RegisterClick() {
    // 三击判定（20261025_touch-triple）：相邻点击间隔超窗口则重置计数；累计 3 次才触发。
    int64_t now = esp_timer_get_time();
    if (last_click_us_ != 0 && (now - last_click_us_) > kTripleClickWindowUs) {
        ESP_LOGI(kTag, "click window expired (%.0fms > %lldms)，计数重置",
                 (double)(now - last_click_us_) / 1000.0, (long long)(kTripleClickWindowUs / 1000));
        click_count_ = 0;
    }
    last_click_us_ = now;
    if (++click_count_ >= 3) {
        click_count_ = 0;  // 三击达成：触发并复位，防重复连发
        ESP_LOGI(kTag, "triple-click fired -> emit kVoiceListening");
        if (on_click_) {
            on_click_();  // 任务上下文，板级归一后经 EventBus 投递
        }
    } else {
        ESP_LOGI(kTag, "click %d/3 登记", (int)click_count_);
    }
}

void Cst9217TouchDevice::TouchTask(void* arg) {
    auto* self = static_cast<Cst9217TouchDevice*>(arg);
    // 空初始化列表（全字段零值）：理由同上，避免 missing-field-initializers。
    esp_lcd_touch_point_data_t pt[1] = {};
    uint8_t cnt = 1;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(kPollPeriodMs));
        if (self->touch_ == nullptr) continue;
        cnt = 1;
        esp_lcd_touch_read_data(self->touch_);
        if (esp_lcd_touch_get_data(self->touch_, pt, &cnt, 1) == ESP_OK && cnt > 0) {
            // 按压沿：无触→有触 = 一次点击（长按/拖动不重复触发，释放后再武装）。
            if (!self->pressed_) {
                self->pressed_ = true;
                ESP_LOGI(kTag, "press edge (x=%u y=%u)", (unsigned)pt[0].x, (unsigned)pt[0].y);  // 调试埋点
                // 按压沿出口（moecat-home T21/T22）：触摸硬件事实先行回调，板级归一为
                // 互动语义事件 kWsInteractTouch（main 上报 device_event）；三击唤醒判定不受影响。
                if (self->on_press_) {
                    self->on_press_();
                }
                self->RegisterClick();  // 三击判定（单点/双击不触发，防误碰）
            }
        } else {
            if (self->pressed_) {
                ESP_LOGI(kTag, "release edge");  // 调试埋点：释放沿
            }
            self->pressed_ = false;
        }
    }
}

}  // namespace board_ws175c
