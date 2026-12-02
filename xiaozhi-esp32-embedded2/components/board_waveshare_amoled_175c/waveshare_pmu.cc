// Waveshare 1.75C 板 D3 PMU 适配器实现（REQ-23：每个设备一个 .cc）。
//
// 扩展点：Poll() 内读充电/SOC → EmitChargerIn() / EmitChargerOut() / EmitBatt(BatteryInfo)
// （设备内部自产投递）。
//
// 关键：屏幕（CO5300 AMOLED）与外设的供电来自 AXP2101 电源轨，必须显式配置 PMIC，
// 否则上电默认态下外设轨无电 → 屏不亮。且 QSPI 写命令不回读 ACK，屏没电时
// esp_lcd_panel_init() 照样成功返回，表现为"黑屏也不报错"。配置照搬参考实现
// xiaozhi-esp32-embedded 1.75C 板的 Pmic（已验证可用）：仅使能 DC1=3.3V 与
// ALDO1=3.3V，关闭其余 DC/LDO，并设定充放电参数。

#include "waveshare_devices.h"

#include <cstdint>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "config.h"

namespace board_ws175c {

namespace {

constexpr const char* kTag = "ws175c.pmu";
constexpr int kWriteAttempts = 3;

// ── AXP2101 采集寄存器（moecat-home T21 取证，注释留出处）─────────────────────
// 参考实现（旧工程只读取证，未改动）：xiaozhi-esp32-embedded/main/boards/common/axp2101.cc
//   - GetBatteryLevel()  = ReadReg(0xA4)          —— 电池电量百分比（0-100 整数）
//   - IsCharging()       = ((ReadReg(0x01) & 0b01100000) >> 5) == 1
//       0x01 = PWR 输入状态寄存器，bit[6:5] 为电池电流方向：0b01=充电、0b10=放电。
// 与 AXP2101 数据手册（X-Powers）寄存器表一致：
//   - 0xA4 Battery Percentage（高 8 位，整数百分比）
//   - 0x01 PWR Input Status（BIT_CHARGING 等，bit[6:5] 当前充电/放电方向）
// 电压毫伏（BatteryInfo.mv）参考实现未读取、无换算取证 → 不臆造，恒填 0（=本次未采集）。
constexpr uint8_t kRegBatteryPercent = 0xA4;
constexpr uint8_t kRegPwrInputStatus = 0x01;
constexpr uint8_t kChargeDirectionMask = 0b01100000;
constexpr uint8_t kChargeDirectionShift = 5;
constexpr uint8_t kChargeDirectionCharging = 0b01;  // bit[6:5]=01：充电中

// AXP2101 单字节寄存器写。
esp_err_t AxpWriteReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t val) {
    uint8_t buf[2] = {reg, val};
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= kWriteAttempts; ++attempt) {
        err = i2c_master_transmit(dev, buf, sizeof(buf), -1);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        if (err != ESP_ERR_INVALID_RESPONSE && err != ESP_ERR_TIMEOUT) {
            return err;
        }
        if (attempt < kWriteAttempts) {
            ESP_LOGW(kTag, "axp2101 write reg 0x%02X attempt %d/%d failed (err=%d), retrying",
                     reg, attempt, kWriteAttempts, static_cast<int>(err));
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    return err;
}

// AXP2101 单字节寄存器读（写寄存器地址 + 回读 1 字节）。
esp_err_t AxpReadReg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t* val) {
    return i2c_master_transmit_receive(dev, &reg, 1, val, 1, -1);
}

}  // namespace

esp_err_t Axp2101PmuDevice::Init() {
    // 屏幕（CO5300 AMOLED）与外设由 AXP2101 电源轨供电：必须显式配置 PMIC，
    // 否则上电默认态下外设轨无电 → 屏不亮（且 QSPI 写命令不回读 ACK，故不报错）。
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = static_cast<gpio_num_t>(BOARD_PIN_I2C_SDA);
    bus_cfg.scl_io_num = static_cast<gpio_num_t>(BOARD_PIN_I2C_SCL);
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t bus = nullptr;
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &bus);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "i2c bus init failed (err=%d)", static_cast<int>(err));
        return err;
    }
    i2c_bus_ = bus;  // 保存总线句柄（触摸适配器经 I2cBus() 共享，20261025_touch-wake）

    i2c_device_config_t dev_cfg = {};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = BOARD_I2C_ADDR_AXP2101;
    dev_cfg.scl_speed_hz = 400000;
    err = i2c_master_bus_add_device(bus, &dev_cfg, &axp_dev_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "axp2101 add device failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // 照搬参考实现 1.75C 板的 Pmic 配置（已验证可用）。
    struct RegisterWrite {
        uint8_t reg;
        uint8_t value;
    };
    const RegisterWrite writes[] = {
        {0x22, 0b110},  // PWRON > OFFLEVEL 作为关机源
        {0x27, 0x10},   // 长按 4s 关机
        {0x80, 0x01},   // 仅使能 DC1，关闭其余 DC
        {0x90, 0x00},   // 关闭全部 ALDO
        {0x91, 0x00},   // 关闭全部 DLDO
        {0x82, static_cast<uint8_t>((3300 - 1500) / 100)},  // DC1 = 3.3V
        {0x92, static_cast<uint8_t>((3300 - 500) / 100)},   // ALDO1 = 3.3V
        {0x90, 0x01},   // 使能 ALDO1（麦克风等）
        {0x64, 0x02},   // 充电电压 4.1V
        {0x61, 0x02},   // 预充电电流 50mA
        {0x62, 0x08},   // 充电电流
        {0x63, 0x01},   // 终止充电电流 25mA
    };
    for (const RegisterWrite& write : writes) {
        err = AxpWriteReg(axp_dev_, write.reg, write.value);
        if (err != ESP_OK) {
            ESP_LOGE(kTag, "axp2101 write reg 0x%02X failed (err=%d)",
                     write.reg, static_cast<int>(err));
            return err;
        }
    }

    ESP_LOGI(kTag, "axp2101 configured: DC1/ALDO1=3.3V, screen power on");

    // 自持采集任务（moecat-home T21）：本工程 Board::Poll 无生产调度点（触摸 / 唤醒检测
    // 同为自持任务先例），PMU 采集在此自驱。创建失败不得静默（L4 纪律）：告警降级——
    // 采集不可用但配置链路不受影响，Poll() 仍可被任何调用方手动驱动。
    if (xTaskCreate(Axp2101PmuDevice::PollTask, "ws_pmu", 4096, this, 3, &poll_task_) != pdPASS) {
        poll_task_ = nullptr;
        ESP_LOGW(kTag, "pmu poll task create failed，自动采集降级（Poll() 手动驱动仍可用）");
    }
    return ESP_OK;
}

void Axp2101PmuDevice::Poll() {
    // 节流闸（embedded2-api §1.5）：距上次成功读取不足一个采样周期直接返回——
    // 无论本函数由自持任务还是 Board::Poll 驱动，I2C 读取频率都被钳在采样节拍上。
    const int64_t now_us = esp_timer_get_time();
    if (last_poll_us_ != 0 &&
        (now_us - last_poll_us_) < static_cast<int64_t>(BOARD_PMU_POLL_PERIOD_MS) * 1000) {
        return;
    }

    // 读 SOC（0xA4，0-100 整数）与充电方向（0x01 bit[6:5]）。任一读失败 → 保留上次
    // 有效值、留一条可观察日志、不投递（AC-29 失败语义）；last_poll_us_ 不前移，
    // 让下一次 Poll 尽快重试。
    uint8_t raw_soc = 0;
    uint8_t status = 0;
    if (AxpReadReg(axp_dev_, kRegBatteryPercent, &raw_soc) != ESP_OK) {
        ESP_LOGW(kTag, "axp2101 读电量寄存器 0x%02X 失败，保留上次值不投递",
                 kRegBatteryPercent);
        return;
    }
    if (AxpReadReg(axp_dev_, kRegPwrInputStatus, &status) != ESP_OK) {
        ESP_LOGW(kTag, "axp2101 读状态寄存器 0x%02X 失败，保留上次值不投递",
                 kRegPwrInputStatus);
        return;
    }
    last_poll_us_ = now_us;

    const bool charging =
        ((status & kChargeDirectionMask) >> kChargeDirectionShift) == kChargeDirectionCharging;
    // SOC 越界钳制 [0,100]（AC-29：寄存器本身 0-100，防御性钳上界防异常值）。
    int soc = raw_soc;
    if (soc > 100) soc = 100;

    const bool first_sample = !has_sample_;
    has_sample_ = true;

    // 充电翻转（§1.1）：EmitChargerIn / EmitChargerOut（无载荷事件，main 侧归一为
    // 「最新电量 + 新充电态」样本）。
    if (charging != charging_) {
        charging_ = charging;
        if (charging) {
            EmitChargerIn();
        } else {
            EmitChargerOut();
        }
    }

    // SOC 变化判定（§1.1/AC-29）：与上次**已投递**值差 ≥1% 才 EmitBatt；
    // 首个有效样本必投递一次（main 侧「首次取得有效值即上报」的触发源）。
    const int delta = soc - static_cast<int>(soc_);
    if (first_sample || delta >= BOARD_PMU_SOC_REPORT_THRESHOLD ||
        delta <= -BOARD_PMU_SOC_REPORT_THRESHOLD) {
        soc_ = static_cast<uint8_t>(soc);
        BatteryInfo info{};
        info.soc = soc_;
        info.mv = 0;  // 电压未采集（无换算取证，不臆造寄存器），0 = 本次未采集
        info.charging = charging_;
        EmitBatt(info);
    }
}

void Axp2101PmuDevice::PollTask(void* arg) {
    auto* self = static_cast<Axp2101PmuDevice*>(arg);
    for (;;) {
        self->Poll();  // 先采一轮（首个有效样本尽早可得，main 侧首报不再等一个周期）
        vTaskDelay(pdMS_TO_TICKS(BOARD_PMU_POLL_PERIOD_MS));
    }
}

bool Axp2101PmuDevice::IsCharging() { return charging_; }

uint8_t Axp2101PmuDevice::GetSoc() { return soc_; }

void Axp2101PmuDevice::SetCharging(bool charging) { charging_ = charging; }

void Axp2101PmuDevice::SetSoc(uint8_t soc) { soc_ = soc; }

}  // namespace board_ws175c
