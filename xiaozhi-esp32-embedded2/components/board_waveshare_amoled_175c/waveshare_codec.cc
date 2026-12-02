// Waveshare 1.75C 板 D5 音频适配器实现（REQ-23：每设备一个 .cc）。
//
// 真实通路：ES8311(0x18, DAC→扬声器) ← I2S DOUT8 / ES7210(0x40, ADC←麦克风) → I2S DIN10
//   控制面走 I2C(SDA15/SCL14)，数据面走 I2S(MCLK16/BCLK9/WS45)，16kHz / 16bit。
//   AMP_ENABLE(GPIO46) 高电平开功放。本板无 AUDIO_SELECT 路由切换（直接 ESP 音频路由）。
//
// 驱动选型与 MOE 板同构：espressif/esp_codec_dev + IDF i2s_std（两板同芯片、同地址）。

#include "waveshare_devices.h"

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

namespace board_ws175c {
namespace {

constexpr const char* kTag = "ws175c.codec";

inline gpio_num_t Pin(int gpio) { return static_cast<gpio_num_t>(gpio); }

}  // namespace

esp_err_t Es8311Es7210CodecDevice::Init() {
    if (i2c_bus_ == nullptr) {
        ESP_LOGE(kTag, "shared i2c bus is not configured");
        return ESP_ERR_INVALID_STATE;
    }

    // ── 功放控制 GPIO ───────────────────────────────────────────────────────────
    gpio_config_t io_cfg = {};
    io_cfg.pin_bit_mask = (1ULL << BOARD_PIN_AUDIO_PA);
    io_cfg.mode = GPIO_MODE_OUTPUT;
    io_cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    io_cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_cfg.intr_type = GPIO_INTR_DISABLE;
    esp_err_t err = gpio_config(&io_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "audio pa gpio config failed (err=%d)", static_cast<int>(err));
        return err;
    }
    EnablePa(false);

    // ── I2S 数据通道（TX→ES8311 / RX←ES7210，同一组时钟）──────────────────────
    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.auto_clear = true;  // 与 MOE 板一致：避免 TX 缓冲残留旧数据造成噪声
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

    // ── 控制面 / 数据面 ────────────────────────────────────────────────────────
    audio_codec_i2c_cfg_t i2c_8311 = {};
    i2c_8311.port = I2C_NUM_0;
    // esp_codec_dev 约定 addr 为含 R/W 位的 8-bit 地址（= 7bit << 1，见 es8311_codec.h
    // 的 ES8311_CODEC_DEFAULT_ADDR=0x30），内部再 >>1 还原；config.h 的 BOARD_I2C_ADDR_ES8311
    // 是裸 7bit，故此处左移 1 位，否则实际通信地址错位导致寄存器全部 NACK。
    i2c_8311.addr = BOARD_I2C_ADDR_ES8311 << 1;
    i2c_8311.bus_handle = i2c_bus_;
    const audio_codec_ctrl_if_t* ctrl_8311 = audio_codec_new_i2c_ctrl(&i2c_8311);
    if (ctrl_8311 == nullptr) {
        ESP_LOGE(kTag, "es8311 ctrl if failed");
        return ESP_FAIL;
    }

    es8311_codec_cfg_t es8311_cfg = {};
    es8311_cfg.ctrl_if = ctrl_8311;
    es8311_cfg.gpio_if = audio_codec_new_gpio();
    es8311_cfg.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
    es8311_cfg.pa_pin = -1;  // PA 由本设备经 AMP_ENABLE(GPIO46) 直接控制，不交给 codec 层
    es8311_cfg.master_mode = false;
    es8311_cfg.use_mclk = true;
    const audio_codec_if_t* if_8311 = es8311_codec_new(&es8311_cfg);
    if (if_8311 == nullptr) {
        ESP_LOGE(kTag, "es8311_codec_new failed");
        return ESP_FAIL;
    }

    audio_codec_i2c_cfg_t i2c_7210 = {};
    i2c_7210.port = I2C_NUM_0;
    // 同上：esp_codec_dev 约定 8-bit 地址（ES7210_CODEC_DEFAULT_ADDR=0x80），由裸 7bit 左移 1 位。
    i2c_7210.addr = BOARD_I2C_ADDR_ES7210 << 1;
    i2c_7210.bus_handle = i2c_bus_;
    const audio_codec_ctrl_if_t* ctrl_7210 = audio_codec_new_i2c_ctrl(&i2c_7210);
    if (ctrl_7210 == nullptr) {
        ESP_LOGE(kTag, "es7210 ctrl if failed");
        return ESP_FAIL;
    }

    es7210_codec_cfg_t es7210_cfg = {};
    es7210_cfg.ctrl_if = ctrl_7210;
    es7210_cfg.master_mode = false;  // ESP32-S3 提供 MCLK/BCLK/WS，ES7210 为从
    // F-18/T-22：开满 4 路 MIC 采集，使 I2S 能取到「麦克风通道 + 播放参考通道」两路数据。
    // 与老项目同款 1.75C 板（BoxAudioCodec，AUDIO_INPUT_REFERENCE=true）接法一致：
    //   ES7210 采 4 路 → I2S 按 channel=4 配 TDM → channel_mask 只取通道 0（麦克风）与
    //   通道 1（播放参考）→ 交织喂给 esp-sr AFE（input_format="MR"）做 AEC 回声消除。
    // 无参考通道需求时按单路 MIC 走（保持既有单声道行为，AC-103）。
    es7210_cfg.mic_selected = BOARD_AUDIO_INPUT_REFERENCE
        ? (ES7210_SEL_MIC1 | ES7210_SEL_MIC2 | ES7210_SEL_MIC3 | ES7210_SEL_MIC4)
        : ES7210_SEL_MIC1;
    es7210_cfg.mclk_src = ES7210_MCLK_FROM_PAD;
    es7210_cfg.mclk_div = 0;  // 0 = 用驱动默认 MCLK/LRCK = 256
    const audio_codec_if_t* if_7210 = es7210_codec_new(&es7210_cfg);
    if (if_7210 == nullptr) {
        ESP_LOGE(kTag, "es7210_codec_new failed");
        return ESP_FAIL;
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

    esp_codec_dev_cfg_t out_cfg = {};
    out_cfg.dev_type = ESP_CODEC_DEV_TYPE_OUT;
    out_cfg.codec_if = if_8311;
    out_cfg.data_if = data_if;
    out_dev_ = esp_codec_dev_new(&out_cfg);
    if (out_dev_ == nullptr) {
        ESP_LOGE(kTag, "esp_codec_dev_new(OUT) failed");
        return ESP_FAIL;
    }

    esp_codec_dev_cfg_t in_cfg = {};
    in_cfg.dev_type = ESP_CODEC_DEV_TYPE_IN;
    in_cfg.codec_if = if_7210;
    in_cfg.data_if = data_if;
    in_dev_ = esp_codec_dev_new(&in_cfg);
    if (in_dev_ == nullptr) {
        // 采集侧失败不阻断播放：整机仍可出声，仅无麦克风输入。
        ESP_LOGW(kTag, "esp_codec_dev_new(IN) failed; mic unavailable");
    }

    input_rate_ = BOARD_AUDIO_INPUT_SAMPLE_RATE;
    ESP_LOGI(kTag, "codec ready: ES8311(0x%02X) out / ES7210(0x%02X) in @%dHz 16bit, PA=GPIO%d",
             BOARD_I2C_ADDR_ES8311, BOARD_I2C_ADDR_ES7210, BOARD_AUDIO_OUTPUT_SAMPLE_RATE,
             BOARD_PIN_AUDIO_PA);
    return ESP_OK;
}

void Es8311Es7210CodecDevice::Poll() {}

void Es8311Es7210CodecDevice::EnablePa(bool on) {
    gpio_set_level(Pin(BOARD_PIN_AUDIO_PA), on ? 1 : 0);
}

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
    // 静音 / 停止播放时关功放：避免底噪与耗电。
    EnablePa(!muted);
}

void Es8311Es7210CodecDevice::ApplyVolume() {
    if (out_dev_ != nullptr) {
        esp_codec_dev_set_out_vol(out_dev_, volume());
    }
}

esp_err_t Es8311Es7210CodecDevice::StartInput(framework::AudioFrameCallback cb, void* ctx) {
    (void)cb;
    (void)ctx;
    if (in_dev_ == nullptr) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_codec_dev_sample_info_t fs = {};
    fs.sample_rate = BOARD_AUDIO_INPUT_SAMPLE_RATE;
    fs.bits_per_sample = BOARD_AUDIO_BITS_PER_SAMPLE;
    // F-18/T-22：参考通道模式下按 4 路 TDM 采样、但只取通道 0（麦克风）与通道 1（播放参考），
    // 与老项目同款 1.75C 板（BoxAudioCodec）一致；无参考通道时保持单路采集语义不变。
    const bool has_ref = input_reference();
    fs.channel = has_ref ? 4 : 1;
    fs.channel_mask = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0);
    if (has_ref) {
        fs.channel_mask |= ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1);
    }
    esp_err_t err = esp_codec_dev_open(in_dev_, &fs);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "codec open(IN) failed (err=%d)", static_cast<int>(err));
        return err;
    }
    esp_codec_dev_set_in_gain(in_dev_, 30);  // 中等增益，实机再按麦克风阵列调
    esp_codec_dev_set_in_mute(in_dev_, mic_muted_);
    ESP_LOGI(kTag, "codec open(IN)：%dHz/%dbit 通道=%d mask=0x%x 参考=%d",
             (int)fs.sample_rate, (int)fs.bits_per_sample, (int)fs.channel,
             (unsigned)fs.channel_mask, has_ref ? 1 : 0);
    return ESP_OK;
}

void Es8311Es7210CodecDevice::StopInput() {
    if (in_dev_ == nullptr) {
        return;
    }
    esp_codec_dev_close(in_dev_);
}

esp_err_t Es8311Es7210CodecDevice::StartOutput(framework::AudioFrameCallback cb, void* ctx) {
    (void)cb;
    (void)ctx;
    if (out_dev_ == nullptr) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    esp_codec_dev_sample_info_t fs = {};
    fs.sample_rate = BOARD_AUDIO_OUTPUT_SAMPLE_RATE;
    fs.channel = 2;
    fs.bits_per_sample = BOARD_AUDIO_BITS_PER_SAMPLE;
    esp_err_t err = esp_codec_dev_open(out_dev_, &fs);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "codec open(OUT) failed (err=%d)", static_cast<int>(err));
        return err;
    }
    esp_codec_dev_set_out_vol(out_dev_, volume());
    esp_codec_dev_set_out_mute(out_dev_, audio_muted_);
    EnablePa(!audio_muted_);
    return ESP_OK;
}

void Es8311Es7210CodecDevice::StopOutput() {
    if (out_dev_ == nullptr) {
        return;
    }
    esp_codec_dev_set_out_mute(out_dev_, true);
    EnablePa(false);
    esp_codec_dev_close(out_dev_);
}

int Es8311Es7210CodecDevice::Read(int16_t* dest, int samples) {
    if (in_dev_ == nullptr || dest == nullptr || samples <= 0) {
        return -1;
    }
    esp_err_t err = esp_codec_dev_read(in_dev_, dest, static_cast<size_t>(samples) * sizeof(int16_t));
    if (err != ESP_OK) {
        return -1;
    }
    return samples;
}

int Es8311Es7210CodecDevice::Write(const int16_t* data, int samples) {
    if (out_dev_ == nullptr || data == nullptr || samples <= 0) {
        return -1;
    }
    if (audio_muted_) {
        return samples;  // 静音：直接吞掉，不下发也不开功放
    }
    esp_err_t err = esp_codec_dev_write(out_dev_, const_cast<int16_t*>(data),
                                        static_cast<size_t>(samples) * sizeof(int16_t));
    if (err != ESP_OK) {
        return -1;
    }
    return samples;
}

}  // namespace board_ws175c
