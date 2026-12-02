// MOE-CAT XD 板 D5 音频适配器实现（REQ-7，每设备一个 .cc 的 REQ-23 纪律）。
//
// 真实通路（与 1.75C 板的占位实现不同）：
//   ES8311(0x18, DAC→NS4150B→扬声器) ← I2S DOUT42 / ES7210(0x40, ADC←麦克风) → I2S DIN14
//   控制面走 I2C(SDA40/SCL39)，数据面走 I2S(MCLK38/BCLK47/WS21)，16kHz / 16bit。
//   AMP_ENABLE(GPIO1) 高电平开功放；AUDIO_SELECT(GPIO44) 低电平选通 ESP 音频路由
//   （板上另有 AC6969D 蓝牙音频，故该选择线必须常置低，见产品规格书「AUDIO_SEL 音频切换」）。
//
// 驱动选型与原始工程 MOE_CAT_XD_HARDWARE_TEST_V1（已实机跑通）一致：
// espressif/esp_codec_dev + IDF i2s_std。

#include "moe_devices.h"
#include "mic_gain_gate.h"  // 静默增益恢复窗守卫（20261124_self-echo-loop AC-26，纯逻辑）

#include <cmath>
#include <cstdint>
#include <cstring>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "es7210_adc.h"
#include "es8311_codec.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_log.h"

#include "config.h"

namespace board_moe {
namespace {

constexpr const char* kTag = "moe.codec";

// 播放音量初值由 CodecDevice::kDefaultVolume(=60) 提供（「调节声音」MCP 工具可在运行时改写）。

inline gpio_num_t Pin(int gpio) { return static_cast<gpio_num_t>(gpio); }

// 启动期一次性 I2C 总线扫描（仅诊断）：帮助区分「总线整体断了」与「单个芯片没响应」。
// 扫 0x08~0x77 全部 7-bit 地址，打印在线设备；一个都没找到则提示引脚/上拉/供电问题。
// 注意：IDF v5.2+ 的 i2c_master_transmit 首个参数是设备句柄，故总线级探测改用 i2c_master_probe。
void ScanI2cBus(i2c_master_bus_handle_t bus) {
    char found[160] = {0};
    int n = 0;
    for (uint8_t addr = 0x08; addr <= 0x77; ++addr) {
        // i2c_master_probe 直接向总线发地址探测，从机应答即视为在线（NACK 立即返回）。
        if (i2c_master_probe(bus, addr, 10) == ESP_OK) {
            n += snprintf(found + n, sizeof(found) - n, " 0x%02X", addr);
        }
    }
    if (n == 0) {
        ESP_LOGW(kTag, "[I2C扫描] 总线上未发现任何设备（检查 SDA/SCL 引脚=%d/%d、2.2k 上拉、芯片供电）",
                 BOARD_PIN_I2C_SDA, BOARD_PIN_I2C_SCL);
    } else {
        ESP_LOGI(kTag, "[I2C扫描] 在线设备:%s", found);
    }
}

}  // namespace

void Es8311Es7210CodecDevice::EnablePa(bool on) {
    gpio_set_level(Pin(BOARD_PIN_AUDIO_PA), on ? 1 : 0);
}

esp_err_t Es8311Es7210CodecDevice::Init() {
    // ── 输出锁存先置安全电平：功放关、音频路由选通 ESP ──────────────────────
    gpio_config_t io_cfg = {};
    io_cfg.pin_bit_mask = (1ULL << BOARD_PIN_AUDIO_PA) | (1ULL << BOARD_PIN_AUDIO_SEL);
    io_cfg.mode = GPIO_MODE_OUTPUT;
    io_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    io_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_cfg.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&io_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "audio gpio config failed (err=%d)", static_cast<int>(err));
        return err;
    }
    EnablePa(false);
    gpio_set_level(Pin(BOARD_PIN_AUDIO_SEL), BOARD_AUDIO_SEL_ESP_LEVEL);

    // ── I2C 控制总线（板载 2.2k 上拉，故不启用内部上拉）────────────────────
    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port = I2C_NUM_0;
    bus_cfg.sda_io_num = Pin(BOARD_PIN_I2C_SDA);
    bus_cfg.scl_io_num = Pin(BOARD_PIN_I2C_SCL);
    bus_cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
    bus_cfg.flags.enable_internal_pullup = false;
    // 注意：IDF v6.0.2 的 i2c_master_bus_config_t 已无 clk_speed_hz（总线级速率字段被移除），
    // 速率改由每个从设备（i2c_device_config_t.scl_speed_hz）指定；此处经 esp_codec_dev 的
    // audio_codec_i2c_cfg_t.clock_speed_hz 下发（见下方 i2c_8311 / i2c_7210）。
    err = i2c_new_master_bus(&bus_cfg, &i2c_bus_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "i2c_new_master_bus failed (err=%d)", static_cast<int>(err));
        return err;
    }
    ScanI2cBus(i2c_bus_);  // 诊断：确认 ES8311(0x18)/ES7210(0x40)/QMI8658(0x6B) 是否在线

    // ── I2S 数据通道（TX→ES8311 / RX←ES7210，同一组时钟）───────────────────
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;  // 与原始工程一致：避免 TX 缓冲残留旧数据造成噪声
    err = i2s_new_channel(&chan_cfg, &tx_chan_, &rx_chan_);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "i2s_new_channel failed (err=%d)", static_cast<int>(err));
        return err;
    }
    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(BOARD_AUDIO_OUTPUT_SAMPLE_RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg =
            {
                .mclk = Pin(BOARD_PIN_I2S_MCLK),
                .bclk = Pin(BOARD_PIN_I2S_BCLK),
                .ws = Pin(BOARD_PIN_I2S_WS),
                .dout = Pin(BOARD_PIN_I2S_DOUT),
                .din = Pin(BOARD_PIN_I2S_DIN),
                .invert_flags =
                    {
                        .mclk_inv = false,
                        .bclk_inv = false,
                        .ws_inv = false,
                    },
            },
    };
    err = i2s_channel_init_std_mode(tx_chan_, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "i2s tx init failed (err=%d)", static_cast<int>(err));
        return err;
    }
    err = i2s_channel_init_std_mode(rx_chan_, &std_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "i2s rx init failed (err=%d)", static_cast<int>(err));
        return err;
    }

    // ── 控制面 / 数据面 ────────────────────────────────────────────────────
    // DAC(ES8311) 与 ADC(ES7210) 相互独立：任一侧芯片 I2C 无响应都应**降级而非致命**，
    // 否则 DAC 损坏会顺带拖死麦克风与本地唤醒（见 20261025 调试：ES8311 NACK 导致
    // in_dev_ 永远为 null、唤醒 detection 切换失败 err=262 / ESP_ERR_NOT_SUPPORTED）。
    const audio_codec_if_t* if_8311 = nullptr;
    {
        audio_codec_i2c_cfg_t i2c_8311 = {};
        i2c_8311.port = I2C_NUM_0;
        // esp_codec_dev 约定 addr 为含 R/W 位的 8-bit 地址（= 7bit << 1，见 es8311_codec.h
        // 的 ES8311_CODEC_DEFAULT_ADDR=0x30），其内部再 >>1 还原为 7bit 注册 I2C 设备；
        // config.h 的 BOARD_I2C_ADDR_ES8311 是裸 7bit 地址，故此处左移 1 位。
        i2c_8311.addr = BOARD_I2C_ADDR_ES8311 << 1;
        i2c_8311.bus_handle = i2c_bus_;
        i2c_8311.clock_speed_hz = BOARD_I2C_FREQ_HZ;
        const audio_codec_ctrl_if_t* ctrl_8311 = audio_codec_new_i2c_ctrl(&i2c_8311);
        if (ctrl_8311 != nullptr) {
            es8311_codec_cfg_t es8311_cfg = {};
            es8311_cfg.ctrl_if = ctrl_8311;
            es8311_cfg.gpio_if = audio_codec_new_gpio();
            es8311_cfg.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
            es8311_cfg.pa_pin = -1;  // PA 由本设备经 AMP_ENABLE(GPIO1) 直接控制，不交给 codec 层
            es8311_cfg.master_mode = false;
            es8311_cfg.use_mclk = true;
            if_8311 = es8311_codec_new(&es8311_cfg);
        }
        if (if_8311 == nullptr) {
            ESP_LOGW(kTag, "ES8311(0x%02X) 不可用（I2C 无响应？）→ DAC 降级，不影响麦克风/唤醒",
                     BOARD_I2C_ADDR_ES8311);
        }
    }

    const audio_codec_if_t* if_7210 = nullptr;
    {
        audio_codec_i2c_cfg_t i2c_7210 = {};
        i2c_7210.port = I2C_NUM_0;
        // 同上：esp_codec_dev 约定 8-bit 地址，由裸 7bit 左移 1 位（ES7210_CODEC_DEFAULT_ADDR=0x80）。
        i2c_7210.addr = BOARD_I2C_ADDR_ES7210 << 1;
        i2c_7210.bus_handle = i2c_bus_;
        i2c_7210.clock_speed_hz = BOARD_I2C_FREQ_HZ;
        const audio_codec_ctrl_if_t* ctrl_7210 = audio_codec_new_i2c_ctrl(&i2c_7210);
        if (ctrl_7210 != nullptr) {
            es7210_codec_cfg_t es7210_cfg = {};
            es7210_cfg.ctrl_if = ctrl_7210;
            es7210_cfg.master_mode = false;  // ESP32-S3 提供 MCLK/BCLK/WS，ES7210 为从
            // 原理图可见 MIC1/MIC2/MIC3 三路模拟麦克风，但整机实装数量未确认（产品规格书 §13）
            // —— 先只选 MIC1，实机确认阵列后再放开。
            es7210_cfg.mic_selected = ES7210_SEL_MIC1 | ES7210_SEL_MIC2;  // 两路都开，Read 自动选
            es7210_cfg.mclk_src = ES7210_MCLK_FROM_PAD;
            es7210_cfg.mclk_div = 0;  // 0 = 用驱动默认 MCLK/LRCK = 256
            if_7210 = es7210_codec_new(&es7210_cfg);
        }
        if (if_7210 == nullptr) {
            ESP_LOGW(kTag, "ES7210(0x%02X) 不可用（I2C 无响应？）→ 麦克风降级，唤醒将无输入",
                     BOARD_I2C_ADDR_ES7210);
        }
    }

    audio_codec_i2s_cfg_t i2s_data_cfg = {};
    i2s_data_cfg.port = I2S_NUM_0;
    i2s_data_cfg.rx_handle = rx_chan_;
    i2s_data_cfg.tx_handle = tx_chan_;
    const audio_codec_data_if_t* data_if = audio_codec_new_i2s_data(&i2s_data_cfg);
    if (data_if == nullptr) {
        ESP_LOGE(kTag, "i2s data if failed");
        return ESP_FAIL;
    }

    if (if_8311 != nullptr) {
        esp_codec_dev_cfg_t out_cfg = {};
        out_cfg.dev_type = ESP_CODEC_DEV_TYPE_OUT;
        out_cfg.codec_if = if_8311;
        out_cfg.data_if = data_if;
        out_dev_ = esp_codec_dev_new(&out_cfg);
        if (out_dev_ == nullptr) {
            ESP_LOGW(kTag, "esp_codec_dev_new(OUT) failed; 播放不可用");
        }
    }

    if (if_7210 != nullptr) {
        esp_codec_dev_cfg_t in_cfg = {};
        in_cfg.dev_type = ESP_CODEC_DEV_TYPE_IN;
        in_cfg.codec_if = if_7210;
        in_cfg.data_if = data_if;
        in_dev_ = esp_codec_dev_new(&in_cfg);
        if (in_dev_ == nullptr) {
            // 采集侧失败不阻断播放：整机仍可出声，仅无麦克风输入。
            ESP_LOGW(kTag, "esp_codec_dev_new(IN) failed; 麦克风不可用");
        }
    }

    if (out_dev_ == nullptr && in_dev_ == nullptr) {
        // 两侧都挂：可能是 I2C 总线本身（SDA/SCL 引脚、上拉、供电）问题，需排查硬件。
        ESP_LOGW(kTag, "音频编解码器全链路降级（DAC/ADC 均不可用）");
    }

    // 软件参考通道（AEC 回声消除，F-18）：环形缓冲预填零（静音参考，等价「无回声」）。
    {
        std::lock_guard<std::mutex> lock(ref_mutex_);
        ref_ring_.assign(static_cast<size_t>(kRefRingSamples), 0);
        ref_write_ = 0;
    }
    input_rate_ = BOARD_AUDIO_INPUT_SAMPLE_RATE;
    ESP_LOGI(kTag, "codec ready: ES8311(0x%02X) out%s / ES7210(0x%02X) in%s @%dHz 16bit, "
                   "PA=GPIO%d, SEL=GPIO%d(%d)",
             BOARD_I2C_ADDR_ES8311, out_dev_ != nullptr ? "" : "(降级)",
             BOARD_I2C_ADDR_ES7210, in_dev_ != nullptr ? "" : "(降级)",
             BOARD_AUDIO_OUTPUT_SAMPLE_RATE,
             BOARD_PIN_AUDIO_PA, BOARD_PIN_AUDIO_SEL, BOARD_AUDIO_SEL_ESP_LEVEL);
    return ESP_OK;
}

void Es8311Es7210CodecDevice::Poll() {}

void Es8311Es7210CodecDevice::SetMicMuted(bool muted) {
    mic_muted_ = muted;
    if (in_dev_ != nullptr) {
        esp_codec_dev_set_in_mute(in_dev_, muted);
    }
}

void Es8311Es7210CodecDevice::SetAudioMuted(bool muted) {
    audio_muted_ = muted;
    if (out_dev_ != nullptr) {
        esp_codec_dev_set_out_mute(out_dev_, muted);
    }
    // 静音 / 停止播放时关功放：避免 NS4150B 常开造成底噪与耗电（原始工程同样处理）。
    EnablePa(!muted);
}

void Es8311Es7210CodecDevice::ApplyVolume() {
    // 「调节声音」MCP 工具落点：把当前音量(0-100)写入 ES8311 输出音量寄存器。
    if (out_dev_ != nullptr) {
        esp_codec_dev_set_out_vol(out_dev_, volume());
    }
}

esp_err_t Es8311Es7210CodecDevice::StartOutput(framework::AudioFrameCallback cb, void* ctx) {
    (void)cb;
    (void)ctx;
    if (out_dev_ == nullptr) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    // 上层 AudioOutputTask 每写一块 PCM 前都会调一次 StartOutput（幂等约定），
    // 已打开时直接返回，避免每 60ms 重复下发音量 / 静音寄存器。
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (output_open_) {
        return ESP_OK;
    }
    esp_codec_dev_sample_info_t fs = {};
    fs.sample_rate = BOARD_AUDIO_OUTPUT_SAMPLE_RATE;
    fs.channel = kI2sChannels;
    fs.bits_per_sample = BOARD_AUDIO_BITS_PER_SAMPLE;
    esp_err_t err = esp_codec_dev_open(out_dev_, &fs);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "codec open(OUT) failed (err=%d)", static_cast<int>(err));
        return err;
    }
    output_open_ = true;
    esp_codec_dev_set_out_vol(out_dev_, volume());
    esp_codec_dev_set_out_mute(out_dev_, audio_muted_);
    EnablePa(!audio_muted_);
    return ESP_OK;
}

void Es8311Es7210CodecDevice::StopOutput() {
    if (out_dev_ == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (!output_open_) {
        return;
    }
    output_open_ = false;
    esp_codec_dev_set_out_mute(out_dev_, true);
    EnablePa(false);
    esp_codec_dev_close(out_dev_);
}

esp_err_t Es8311Es7210CodecDevice::StartInput(framework::AudioFrameCallback cb, void* ctx) {
    (void)cb;
    (void)ctx;
    if (in_dev_ == nullptr) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (input_users_ > 0) {
        ++input_users_;  // 已被另一方（唤醒 / 会话）打开：只计数，不重复 open
        return ESP_OK;
    }
    esp_codec_dev_sample_info_t fs = {};
    fs.sample_rate = BOARD_AUDIO_INPUT_SAMPLE_RATE;
    fs.channel = kI2sChannels;
    fs.bits_per_sample = BOARD_AUDIO_BITS_PER_SAMPLE;
    esp_err_t err = esp_codec_dev_open(in_dev_, &fs);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "codec open(IN) failed (err=%d)", static_cast<int>(err));
        return err;
    }
    input_users_ = 1;
    // 静默期档位统一取 kMicAnalogGainDb（30dB，2026-11-27 复盘由 37.5dB 顶格下调：
    // 当前硬件顶格下 MIC1 增益前已打满 ADC 量程，属模拟级削波，AEC 无法线性消除）。
    esp_codec_dev_set_in_gain(in_dev_, kMicAnalogGainDb);
    esp_codec_dev_set_in_mute(in_dev_, mic_muted_);
    return ESP_OK;
}

void Es8311Es7210CodecDevice::StopInput() {
    if (in_dev_ == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(state_mutex_);
    if (input_users_ <= 0) {
        return;
    }
    if (--input_users_ > 0) {
        return;  // 仍有其他使用方（如唤醒检测），保持输入打开
    }
    esp_codec_dev_close(in_dev_);
}

int Es8311Es7210CodecDevice::Read(int16_t* dest, int samples) {
    if (in_dev_ == nullptr || dest == nullptr || samples <= 0) {
        return -1;
    }
    // 交织帧契约（与 waveshare 板一致，F-18）：samples = 总样本数（mic 与参考交替），
    // 帧数 = samples / 2。I2S 读回 MIC1/MIC2 立体声（真实麦克风阵列），参考通道不在 I2S 里，
    // 由软件回环提供（Write 存入 ref_ring_ 的播放 PCM，按时延回溯取样）。
    const int frames = samples / 2;
    if (frames <= 0) {
        return -1;
    }
    // ── 模拟增益（20261128_speaking-half-duplex-wake 回退）──
    // 播报期上行已停（AC-170）、唤醒改走板级裸麦 wake（AC-172）：本 Read 在播报期由 wake
    // 独占，须维持常规增益以保障唤醒词检出——原「播报期降档 24dB 防回声饱和」的 ducking
    // 机制（AC-26 恢复窗 2000ms）不再参与本链路。ShouldRecoverMicGain 纯函数/常量/host 用例
    // 保留资产化（升级条件：若恢复全双工播报期上行则重新接入，回 SPEC 另立需求）。
    const int64_t now_us = esp_timer_get_time();
    {
        const float target = kMicAnalogGainDb;
        if (in_dev_ != nullptr && target != mic_gain_db_) {
            mic_gain_db_ = target;
            esp_codec_dev_set_in_gain(in_dev_, target);
            ESP_LOGI(kTag, "[MIC] 模拟增益 → %.1f dB（20261128 回退：常规增益，播报期不 duck）",
                     target);
        }
    }
    std::lock_guard<std::mutex> lock(rx_mutex_);
    const size_t stereo_samples = static_cast<size_t>(frames) * kI2sChannels;
    if (rx_stereo_.size() < stereo_samples) {
        rx_stereo_.resize(stereo_samples);
    }
    if (mic_hist_.size() < kMicHistCap) {
        mic_hist_.resize(kMicHistCap, 0);  // 校准用 mic 历史惰性初始化
    }
    esp_err_t err = esp_codec_dev_read(in_dev_, rx_stereo_.data(),
                                       static_cast<int>(stereo_samples * sizeof(int16_t)));
    if (err != ESP_OK) {
        return -1;
    }
    // 取软件参考（按 kRefDelaySamples 时延回溯）；缓冲不足或尚未写入时补零（静音参考 = 无回声）。
    std::vector<int16_t> ref(static_cast<size_t>(frames), 0);
    {
        std::lock_guard<std::mutex> rlock(ref_mutex_);
        if (!ref_ring_.empty()) {
            for (int i = 0; i < frames; ++i) {
                // 目标样本位置：写指针 − 时延 − 本帧剩余 + i（i 越大越接近当前）。
                const long long pos =
                    static_cast<long long>(ref_write_) - ref_delay_samples_ - frames + i;
                if (pos >= 0 && pos < static_cast<long long>(ref_write_)) {
                    ref[static_cast<size_t>(i)] =
                        ref_ring_[static_cast<size_t>(pos) % kRefRingSamples];
                }
            }
        }
    }
    for (int i = 0; i < frames; ++i) {
        const size_t base = static_cast<size_t>(i) * kI2sChannels;
        for (int ch = 0; ch < 2; ++ch) {
            const int v = rx_stereo_[base + ch];
            const int a = v < 0 ? -v : v;
            slot_energy_[ch] += a;
            if (a > slot_peak_[ch]) slot_peak_[ch] = a;
            if (a >= kClipLevel) ++slot_clipped_[ch];   // 削波统计：饱和通道不得被选为上行源
        }
        // 校准用原始 mic 历史（增益前、选中声道；20261122_echo-clipping）。
        mic_hist_[mic_hist_write_ % kMicHistCap] = rx_stereo_[base + mic_slot_];
        ++mic_hist_write_;
        int mic = static_cast<int>(rx_stereo_[base + mic_slot_]) * kDigitalGain;
        if (mic > 32767) mic = 32767;
        if (mic < -32768) mic = -32768;
        // 交织输出：[mic, 参考] —— ch0 = mic（WakeNet 降混取左声道），ch1 = 参考（AFE 消回声）。
        dest[static_cast<size_t>(i) * 2] = static_cast<int16_t>(mic);
        dest[static_cast<size_t>(i) * 2 + 1] = ref[static_cast<size_t>(i)];
    }
    // ── 参考时延自动校准触发（20261122_echo-clipping）──
    // 播放期（Write 活跃，有回声可对齐）每 kRefCalIntervalUs 校准一次；静默期跳过
    //（无回声时互相关无峰，校不准还会引入噪声）。
    if (now_us - last_cal_us_ >= kRefCalIntervalUs &&
        (now_us - last_write_us_.load(std::memory_order_relaxed)) < kMicDuckHoldUs) {
        last_cal_us_ = now_us;
        CalibrateRefDelay();
    }
    // 每 30s 打印 L/R 两路峰值 / 平均幅度 / 削波样本数（AC-27：热路径日志降频 5s→30s
    // + INFO→DEBUG，防采集任务被 UART 同步写拖死）；声道选择判据见下。
    // 统计窗按单声道帧数累计（samples 现为交织总样本数，帧数 = samples/2）。
    stat_samples_ += frames;
    if (stat_samples_ >= kStatWindowSamples) {
        const int64_t avg_l = slot_energy_[0] / stat_samples_;
        const int64_t avg_r = slot_energy_[1] / stat_samples_;
        // 削波率（千分比）：饱和通道的"能量最大"是失真产物，不能当作灵敏度证据。
        const int clip_l_permille =
            static_cast<int>(static_cast<int64_t>(slot_clipped_[0]) * 1000 / stat_samples_);
        const int clip_r_permille =
            static_cast<int>(static_cast<int64_t>(slot_clipped_[1]) * 1000 / stat_samples_);
        // mic_slot 状态随统计行打印（AC-27 三案区分埋点：静音复现时定位「切错声道」案）。
        ESP_LOGD(kTag,
                 "[MIC] 近30s(增益前) L(MIC1) 峰值=%d 均值=%lld 削波=%d‰ | "
                 "R(MIC2) 峰值=%d 均值=%lld 削波=%d‰ | 当前用%s(mic_slot=%d) ×%d",
                 slot_peak_[0], static_cast<long long>(avg_l), clip_l_permille, slot_peak_[1],
                 static_cast<long long>(avg_r), clip_r_permille, mic_slot_ == 0 ? "L" : "R",
                 mic_slot_, kDigitalGain);
        const int other = 1 - mic_slot_;
        const int clip_cur_permille = (mic_slot_ == 0) ? clip_l_permille : clip_r_permille;
        const int clip_other_permille = (mic_slot_ == 0) ? clip_r_permille : clip_l_permille;
        if (clip_cur_permille >= kMicClipSwitchPermille &&
            clip_other_permille * 4 < clip_cur_permille) {
            // 削波优先：当前声道严重饱和而另一路基本不削波 ⇒ 切换（修复「饱和信道自锁」）。
            mic_slot_ = other;
            ESP_LOGW(kTag, "[MIC] 切换到 %s 声道（当前声道削波 %d‰，另一路 %d‰）",
                     mic_slot_ == 0 ? "L" : "R", clip_cur_permille, clip_other_permille);
        } else if (slot_energy_[other] > slot_energy_[mic_slot_] * 2 &&
                   slot_peak_[other] > 1000 &&
                   clip_other_permille < kMicClipSwitchPermille) {
            // 能量判据：仅在另一路未饱和时生效（饱和路能量恒最大，不构成选择依据）。
            mic_slot_ = other;
            ESP_LOGW(kTag, "[MIC] 切换到 %s 声道（能量明显更高）", mic_slot_ == 0 ? "L" : "R");
        }
        slot_energy_[0] = slot_energy_[1] = 0;
        slot_peak_[0] = slot_peak_[1] = 0;
        slot_clipped_[0] = slot_clipped_[1] = 0;
        stat_samples_ = 0;
    }
    return samples;
}

int Es8311Es7210CodecDevice::Write(const int16_t* data, int samples) {
    if (out_dev_ == nullptr || data == nullptr || samples <= 0) {
        return -1;
    }
    // 软件参考回环（AEC，F-18）：无论是否真正下发，都推进写指针以维持时延对齐；
    // 静音时存 0（扬声器无声 = 无回声），否则存实际播放的 PCM。
    {
        std::lock_guard<std::mutex> rlock(ref_mutex_);
        if (ref_ring_.empty()) {
            ref_ring_.assign(static_cast<size_t>(kRefRingSamples), 0);
            ref_write_ = 0;
        }
        const bool silent = audio_muted_;
        for (int i = 0; i < samples; ++i) {
            ref_ring_[ref_write_ % kRefRingSamples] = silent ? 0 : data[i];
            ++ref_write_;
        }
    }
    if (audio_muted_) {
        return samples;  // 静音：直接吞掉，不下发也不开功放
    }
    if (!output_open_) {
        return -1;  // 未 StartOutput：I2S TX 未使能，写入会阻塞到超时
    }
    // 播放写入时间戳（播放期模拟增益 ducking / 校准触发的「播报中」判据；
    // 仅真实下发的写入才刷新，静音吞掉与未开输出不算）。
    // AC-25（20261123_bargein-echo-gate）：静默（超 kMicDuckHoldUs 未写）→ 活跃的转换
    // 瞬间刷新播放活跃起点 playback_start_us_，作校准改写冷却窗基准。
    const int64_t write_us = esp_timer_get_time();
    if (write_us - last_write_us_.load(std::memory_order_relaxed) >= kMicDuckHoldUs) {
        playback_start_us_.store(write_us, std::memory_order_relaxed);
    }
    last_write_us_.store(write_us, std::memory_order_relaxed);
    // 契约为单声道：复制到 L/R 两个 slot，ES8311 无论取哪一路都有声。
    std::lock_guard<std::mutex> lock(tx_mutex_);
    const size_t stereo_samples = static_cast<size_t>(samples) * kI2sChannels;
    if (tx_stereo_.size() < stereo_samples) {
        tx_stereo_.resize(stereo_samples);
    }
    for (int i = 0; i < samples; ++i) {
        for (int ch = 0; ch < kI2sChannels; ++ch) {
            tx_stereo_[static_cast<size_t>(i) * kI2sChannels + ch] = data[i];
        }
    }
    esp_err_t err = esp_codec_dev_write(out_dev_, tx_stereo_.data(),
                                        static_cast<int>(stereo_samples * sizeof(int16_t)));
    if (err != ESP_OK) {
        return -1;
    }
    return samples;
}

// ── 参考时延互相关校准（20261122_echo-clipping）─────────────────────────────
// 原理：mic[i] ≈ 回声（参考 PCM 在 t_i − D 时刻写入 DAC），故 mic 与参考在滞后 D 处
// 互相关出现峰值。对候选时延 d ∈ [Min, Max] 计算
//   corr(d) = Σ mic[i] × ref[ref_write_ − d − W + i]（与 Read 取参考的索引口径一致）
// 并按 |corr| / sqrt(E_mic × E_ref) 归一化；峰值 ≥ kRefCalAcceptCorr 才采纳（回声含
// 混响实测 0.3~0.8；真人说话与播放参考不相关，不会误校准）。EMA 平滑防单次估计抖动。
void Es8311Es7210CodecDevice::CalibrateRefDelay() {
    if (mic_hist_write_ < static_cast<size_t>(kRefCalWindowSamples) || ref_write_ == 0) {
        return;  // mic 历史 / 参考缓冲尚不足（启动初期）
    }
    std::lock_guard<std::mutex> lock(ref_mutex_);
    if (ref_ring_.empty() ||
        ref_write_ < static_cast<size_t>(kRefDelayMaxSamples) + kRefCalWindowSamples) {
        return;  // 参考缓冲不足以覆盖最大候选时延 + 相关窗口
    }
    // 取最近 W 个原始 mic 样本（环形历史 → 线性窗口）。
    int16_t mic_win[kRefCalWindowSamples];
    for (int i = 0; i < kRefCalWindowSamples; ++i) {
        mic_win[i] = mic_hist_[(mic_hist_write_ - kRefCalWindowSamples + i) % kMicHistCap];
    }
    int64_t e_mic = 0;
    for (int i = 0; i < kRefCalWindowSamples; ++i) {
        e_mic += static_cast<int64_t>(mic_win[i]) * mic_win[i];
    }
    if (e_mic == 0) {
        return;  // 纯静音：无回声可对齐
    }
    int best_delay = -1;
    double best_corr = 0.0;
    for (int d = kRefDelayMinSamples; d <= kRefDelayMaxSamples; d += kRefCalStepSamples) {
        int64_t dot = 0;
        int64_t e_ref = 0;
        for (int i = 0; i < kRefCalWindowSamples; ++i) {
            const size_t pos =
                (ref_write_ - static_cast<size_t>(d) - kRefCalWindowSamples + i) % kRefRingSamples;
            const int r = ref_ring_[pos];
            dot += static_cast<int64_t>(mic_win[i]) * r;
            e_ref += static_cast<int64_t>(r) * r;
        }
        if (e_ref == 0) {
            continue;  // 该时延段参考为静音：无峰
        }
        const double corr =
            std::abs(static_cast<double>(dot)) / std::sqrt(static_cast<double>(e_mic) * e_ref);
        if (corr > best_corr) {
            best_corr = corr;
            best_delay = d;
        }
    }
    // AC-165 对端（20261124_self-echo-loop）：无论是否采纳改写，先把本批次互相关峰值
    // 滚动更新出去（应用层 barge-in 第六道闸据此判回声残留——比幅值单判据稳定）。
    last_echo_corr_peak_.store(static_cast<float>(best_corr), std::memory_order_relaxed);
    if (best_delay >= 0 && best_corr >= kRefCalAcceptCorr) {
        // AC-25（20261123_bargein-echo-gate）守卫①：起播冷却窗内只观测不改写——
        // 起播初期 I2S 通路启停瞬态污染校准窗口，改写即重置 AEC 对齐、消回声残留
        // 涌出（真机实证：单次播报内校准值连续大幅改写 1969→1536→…→487 样本）。
        if (esp_timer_get_time() - playback_start_us_.load(std::memory_order_relaxed) <
            kRefCalStartupCooldownUs) {
            ESP_LOGD(kTag, "[REF] 起播冷却窗内观测：best=%d 样本（相关=%.2f），暂不改写",
                     best_delay, best_corr);
            return;
        }
        // EMA 平滑（1/4 旧值 + 3/4 新值）：既收敛够快（2~3 个周期到位），又抗单次抖动。
        int smoothed = (ref_delay_samples_ + best_delay * 3) / 4;
        // AC-25 守卫②：单次改写限幅——与现值差超 ±kRefCalRewriteMaxSamples 按限幅步进
        // 钳位，防校准窗口被突发污染导致对齐跳变（残留收敛交给后续校准周期渐进逼近）。
        const int delta = smoothed - ref_delay_samples_;
        const bool clamped =
            delta > kRefCalRewriteMaxSamples || delta < -kRefCalRewriteMaxSamples;
        if (delta > kRefCalRewriteMaxSamples) {
            smoothed = ref_delay_samples_ + kRefCalRewriteMaxSamples;
        } else if (delta < -kRefCalRewriteMaxSamples) {
            smoothed = ref_delay_samples_ - kRefCalRewriteMaxSamples;
        }
        ESP_LOGI(kTag, "[REF] 参考时延校准：%d → %d 样本（%.1f ms，相关=%.2f%s）",
                 ref_delay_samples_, smoothed,
                 static_cast<float>(smoothed) * 1000.0f / 16000.0f, best_corr,
                 clamped ? "，限幅" : "");
        ref_delay_samples_ = smoothed;
    }
}

}  // namespace board_moe
