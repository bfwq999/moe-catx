// Waveshare ESP32-S3-Touch-AMOLED-1.75C 板级聚合（REQ-9 / REQ-12 / REQ-15 / REQ-23）。
//
// 本文件属**板级组件** components/board_waveshare_amoled_175c/（REQ-12：每板一独立组件）。
// 只落「板级聚合 + 逻辑键码 keymap」：**设备适配器的实现按设备拆分**到
// waveshare_touch.cc / waveshare_pmu.cc / waveshare_display.cc / waveshare_codec.cc /
// waveshare_network.cc（REQ-23：每个设备一个 .cc），本文件不承载任何设备实现。
// CO5300 QSPI / ES8311+ES7210 I2S / AXP2101 PMIC / TCA9554 扩展 / CST9217 触摸
// 的驱动调用为后续增量。
//
// 输入职责（REQ-31）：板级自持输入源（GPIO 中断 / 按键任务 / 触摸驱动），在**板级实现内部**
// 完成「物理信号 → **语义事件**」的归一后直接广播（`framework::Board::EventId`），
// 不再有「逻辑键被按下」这一硬件事实中间层；板级**不感知设备状态** ——
// 「同一语义在不同状态下的方向」（如熄屏态唤起应亮屏）由主工程状态机判定。
//
// 对应 embedded：main/boards/waveshare/esp32-s3-touch-amoled-1.75/esp32-s3-touch-amoled-1.75.cc
//      （WifiBoard 子类 WaveshareEsp32s3TouchAMOLED1inch75）

#include "device/board.h"
#include "device/device_manager.h"

#include "device/board_declare.h"
#include "config.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "waveshare_devices.h"

namespace {

// ── 板级 keymap（REQ-31②③）──────────────────────────────────────────────────
// 板级只回答「哪个物理键、单击还是长按」，**不回答**「此刻该切到哪个状态」。
// 本板约定：BOOT 单击 → 唤起聆听（其"亮屏 or 唤起"的状态相关方向由主工程状态机判定）；
//           BOOT 长按 → 恢复出厂；PWR 短按 → 熄屏 / 亮屏切换（见 config.h 注释）。
int32_t ButtonEventToEvent(int gpio, bool long_press) {
    if (gpio == BOARD_PIN_BOOT_BUTTON) {
        return long_press ? framework::Board::kFactoryReset : framework::Board::kVoiceListening;
    }
    if (gpio == BOARD_PIN_POWER_BUTTON) {
        // PWR 长按 = 跳过（配网 / 绑定界面跳过，REQ-41③）；短按 = 熄屏 / 亮屏切换。
        return long_press ? framework::Board::kSkip : framework::Board::kScreenToggle;
    }
    return -1;
}

}  // namespace

namespace framework {

// Waveshare 1.75C 板（D0 根设备）：聚合 D1 触摸 / D3 PMU / D4 显示 / D5 音频 / D6 网络。
class WaveshareAmoled175cBoard : public Board {
public:
    const char* GetBoardType() const override { return BOARD_TYPE_NAME; }

    esp_err_t Init() override {
        // GPIO3 also controls the SYS_OUT rail; keep its active-high default while retaining input for PWR.
        gpio_config_t power_button_cfg = {};
        power_button_cfg.pin_bit_mask = 1ULL << BOARD_PIN_POWER_BUTTON;
        power_button_cfg.mode = GPIO_MODE_INPUT;
        power_button_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
        power_button_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
        power_button_cfg.intr_type = GPIO_INTR_DISABLE;
        esp_err_t err = gpio_config(&power_button_cfg);
        if (err != ESP_OK) {
            return err;
        }

        // 必须先给 AXP2101 上电：屏幕（CO5300 AMOLED）与外设由 PMIC 电源轨供电，
        // 若显示面板在供电前初始化，QSPI 初始化命令会全白发、屏保持默认态 → 黑屏。
        // 参考实现 xiaozhi-esp32-embedded 1.75C 板的顺序即 InitializeAxp2101 早于
        // InitializeSpi（其 .cc 第 367-368 行）。
        err = pmu_.Init();
        if (err != ESP_OK) {
            return err;
        }
        err = display_.Init();
        if (err != ESP_OK) {
            return err;
        }
        codec_.SetI2cBus(pmu_.I2cBus());
        codec_.Init();
        // D1 触摸（20261025_touch-wake）：共享 PMU 的 I2C 总线；点击屏幕手势在板内归一为
        // 唤起聆听（与 BOOT 单击同向），方向判定归主工程状态机；创建失败仅降级不阻断。
        touch_.SetI2cBus(pmu_.I2cBus());
        touch_.SetOnClick([this]() { EmitInput(Board::kVoiceListening); });
        // 按压沿归一（moecat-home T21/T22）：触摸互动硬件事实 → 互动语义事件（板内归一纪律，
        // docs/board-dev.md §3），经 kBoardEventBase 投递，main/xiaozhi 订阅上报 device_event。
        // id 契约见 waveshare_devices.h 的 kWsInteract*（与 device_report_policy.h 对齐）。
        touch_.SetOnPress([this]() {
            EmitInput(static_cast<Board::EventId>(board_ws175c::kWsInteractTouch));
        });
        touch_.Init();
        network_.Init();
        wake_.SetCodec(&codec_);  // 注入采集来源，供唤醒检测取帧
        wake_.Init();   // D11 唤醒检测（无模型时降级：IsAvailable=false）
        return ESP_OK;
    }

    void Poll() override {
        // 事件源优先：PMU（充电/SOC）→ 触摸 → 网络；显示/音频为消费者。
        pmu_.Poll();
        touch_.Poll();
        network_.Poll();
        display_.Poll();
        codec_.Poll();
        wake_.Poll();
    }

    DisplayDevice* GetDisplay() override { return &display_; }
    CodecDevice* GetCodec() override { return &codec_; }
    PmuDevice* GetPmu() override { return &pmu_; }
    TouchDevice* GetTouch() override { return &touch_; }
    NetworkDevice* GetNetwork() override { return &network_; }
    WakeDevice* GetWake() override { return &wake_; }

    // 板级输入入口（REQ-31②③）：物理键事件 → 语义事件 → 板级内部直接投递。
    // 真实实现在 GPIO 中断 / 按键任务中调用（esp_timer 判长按后区分 long_press）。
    esp_err_t OnButtonEvent(int gpio, bool long_press) {
        const int32_t ev = ButtonEventToEvent(gpio, long_press);
        if (ev < 0) return ESP_FAIL;
        return EmitInput(static_cast<Board::EventId>(ev));
    }

private:
    board_ws175c::Cst9217TouchDevice touch_;
    board_ws175c::Axp2101PmuDevice pmu_;
    board_ws175c::Co5300DisplayDevice display_;
    board_ws175c::Es8311Es7210CodecDevice codec_;
    board_ws175c::WifiNetworkDevice network_;
    board_ws175c::WaveshareWakeDevice wake_;
};

}  // namespace framework

// 导出唯一的 framework::CreateBoard() 强定义（链接期单例，REQ-9 / REQ-12）。
FRAMEWORK_DECLARE_BOARD(framework::WaveshareAmoled175cBoard);
