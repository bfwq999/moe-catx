// MOE-CAT XD 板 D1 触摸适配器实现（REQ-23：每个设备一个 .cc；
// 20261025_touch-wake / REQ-14 / AC-22）。
//
// 原生电容触摸板 TC1/TC2/TC3（GPIO9/10/11）：ESP32-S3 原生触摸传感器驱动
//（esp_driver_touch_sens，S3 = touch V2）。任一通道「按下→释放」= 一次点击屏幕手势；
// 检测为自持任务驱动（活动/释放中断回调 → 任务通知），不经 Board::Poll。
// 任一初始化步骤失败仅告警降级（无点击投递），不阻断其它通路。

#include "moe_devices.h"

#include "config.h"  // BOARD_PIN_TC1~TC3（引脚常量单一写死层）
#include "esp_log.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：moe_touch 经 Launch，kInternalFirst 原值平移）

namespace board_moe {

namespace {

constexpr const char* kTag = "moe-touch";

// 触摸通道号 = GPIO 号（S3 touch V2：通道 9/10/11 对应 GPIO9/10/11，见
// touch_sensor_get_channel_info 的 chan_gpio 口径）；取值以 config.h 常量为准。
constexpr int kChanIds[NativeTouchDevice::kChanCount] = {
    BOARD_PIN_TC1,
    BOARD_PIN_TC2,
    BOARD_PIN_TC3,
};

}  // namespace

esp_err_t NativeTouchDevice::Init() {
    // 控制器：默认基础配置 + 一组采样配置（V2 示例默认口径：500 次充放、0.5V/2.2V 限幅）。
    touch_sensor_sample_config_t sample_cfg =
        TOUCH_SENSOR_V2_DEFAULT_SAMPLE_CONFIG(500, TOUCH_VOLT_LIM_L_0V5, TOUCH_VOLT_LIM_H_2V2);
    touch_sensor_config_t sens_cfg = TOUCH_SENSOR_DEFAULT_BASIC_CONFIG(1, &sample_cfg);
    esp_err_t err = touch_sensor_new_controller(&sens_cfg, &sens_);
    if (err != ESP_OK) {
        // 降级口径：触摸不可用仅告警，不阻断显示/音频/网络/唤醒（F-8 正文）。
        ESP_LOGW(kTag, "touch controller create failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }

    // 三通道（TC1~TC3）：活动阈值先给估算值，初始扫描后按基准标定。
    // 先零初始化再赋值（字段多于所需，避免 -Werror=missing-field-initializers）。
    touch_channel_config_t chan_cfg = {};
    chan_cfg.active_thresh[0] = 2000;
    chan_cfg.charge_speed = TOUCH_CHARGE_SPEED_7;
    chan_cfg.init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT;
    for (int i = 0; i < kChanCount; i++) {
        err = touch_sensor_new_channel(sens_, kChanIds[i], &chan_cfg, &chans_[i]);
        if (err != ESP_OK) {
            ESP_LOGW(kTag, "touch ch%d create failed (err=%d)，触摸降级不可用", kChanIds[i], (int)err);
            return ESP_OK;
        }
        touch_chan_info_t info = {};
        touch_sensor_get_channel_info(chans_[i], &info);
        ESP_LOGI(kTag, "touch ch%d on GPIO%d", kChanIds[i], info.chan_gpio);
    }

    // 默认滤波（基准 IIR + 平滑 + 去抖，驱动默认宏）。
    touch_sensor_filter_config_t filter_cfg = TOUCH_SENSOR_DEFAULT_FILTER_CONFIG();
    err = touch_sensor_config_filter(sens_, &filter_cfg);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "touch filter config failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }

    // 初始扫描：基准数据就绪前读数无效；扫描数次后按基准 × 比率重配活动阈值
    //（IDF touch_sens 示例口径，kThreshBmRatio = 1.5%）。
    err = touch_sensor_enable(sens_);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "touch enable failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }
    for (int i = 0; i < kInitScanTimes; i++) {
        touch_sensor_trigger_oneshot_scanning(sens_, 2000);
    }
    touch_sensor_disable(sens_);
    for (int i = 0; i < kChanCount; i++) {
        uint32_t benchmark[1] = {};
        touch_channel_read_data(chans_[i], TOUCH_CHAN_DATA_TYPE_BENCHMARK, benchmark);
        touch_channel_config_t tuned = {};
        tuned.active_thresh[0] = static_cast<uint32_t>(benchmark[0] * kThreshBmRatio);
        tuned.charge_speed = TOUCH_CHARGE_SPEED_7;
        tuned.init_charge_volt = TOUCH_INIT_CHARGE_VOLT_DEFAULT;
        touch_sensor_reconfig_channel(chans_[i], &tuned);
    }

    // 回调注册（ISR 上下文）→ 自持检测任务。
    // 注：先零初始化再赋值——结构体字段多于所需，指定初始化器会触发
    // -Werror=missing-field-initializers（工程告警即错误口径）。
    touch_event_callbacks_t cbs = {};
    cbs.on_active = NativeTouchDevice::OnActiveCb;
    cbs.on_inactive = NativeTouchDevice::OnInactiveCb;
    err = touch_sensor_register_callbacks(sens_, &cbs, this);
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "touch callbacks register failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }
    // moe_touch 经统一门面 Launch（kInternalFirst），原值平移（3072/优先级4/不绑核，F-9）
    framework::task::TaskSpec moe_touch_spec{"moe_touch", 3072, 4, -1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(moe_touch_spec, NativeTouchDevice::TouchTask, this, &task_)) {
        // 创建失败不得静默（L4 纪律）：告警降级，触摸不可用但不阻断。
        task_ = nullptr;
        ESP_LOGW(kTag, "touch task create failed，触摸降级不可用");
        return ESP_OK;
    }

    // 使能 + 起连续扫描，检测常驻。
    err = touch_sensor_enable(sens_);
    if (err == ESP_OK) {
        err = touch_sensor_start_continuous_scanning(sens_);
    }
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "touch start scanning failed (err=%d)，触摸降级不可用", (int)err);
        return ESP_OK;
    }
    ESP_LOGI(kTag, "native touch ready (TC1/TC2/TC3 = GPIO%d/%d/%d)", kChanIds[0], kChanIds[1], kChanIds[2]);
    return ESP_OK;
}

bool NativeTouchDevice::OnActiveCb(touch_sensor_handle_t sens, const touch_active_event_data_t* ev, void* ctx) {
    (void)sens;
    (void)ev;
    auto* self = static_cast<NativeTouchDevice*>(ctx);
    BaseType_t hpw = pdFALSE;
    if (self != nullptr && self->task_ != nullptr) {
        // ISR 仅维护「当前是否被触摸」状态并唤醒检测任务；边沿判定放到任务内，
        // 避免把 active/inactive 两种事件混在同一通知计数通道按严格交替消费
        //（连续扫描下可能多 active / 漏 inactive，导致漏计或第二个等待永久阻塞）。
        self->pressed_ = true;
        vTaskNotifyGiveFromISR(self->task_, &hpw);
    }
    return hpw == pdTRUE;
}

bool NativeTouchDevice::OnInactiveCb(touch_sensor_handle_t sens, const touch_inactive_event_data_t* ev, void* ctx) {
    (void)sens;
    (void)ev;
    auto* self = static_cast<NativeTouchDevice*>(ctx);
    BaseType_t hpw = pdFALSE;
    if (self != nullptr && self->task_ != nullptr) {
        self->pressed_ = false;  // 当前态清零（释放），唤醒任务重新评估边沿
        vTaskNotifyGiveFromISR(self->task_, &hpw);
    }
    return hpw == pdTRUE;
}

void NativeTouchDevice::TouchTask(void* arg) {
    auto* self = static_cast<NativeTouchDevice*>(arg);
    for (;;) {
        // 等任意触摸状态变化通知（活动/释放中断 → 任务通知）。
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        // 不依赖事件类型交替：仅取当前硬件态与上次快照比较得出边沿。连续扫描下
        // active/inactive 事件可能密集堆叠，按态比较可免疫多事件/漏事件错配——
        // 既不会把额外 active 误判为释放（漏计），也不会因漏掉 inactive 而永久阻塞。
        if (self->pressed_ && !self->prev_pressed_) {
            // 按压沿：登记一次点击（三击判定在 RegisterClick，单点/双击不触发）。
            self->prev_pressed_ = true;
            ESP_LOGI(kTag, "press edge");  // 调试埋点：按压沿
            self->RegisterClick();
        } else if (!self->pressed_ && self->prev_pressed_) {
            // 释放沿：仅解除武装、防连发，不登记点击。
            self->prev_pressed_ = false;
            ESP_LOGI(kTag, "release edge");  // 调试埋点：释放沿
        }
    }
}

void NativeTouchDevice::RegisterClick() {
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

}  // namespace board_moe
