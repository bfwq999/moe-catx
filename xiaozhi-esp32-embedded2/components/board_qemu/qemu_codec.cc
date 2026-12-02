// QEMU 板 D5 音频适配器实现（REQ-23：每个设备一个 .cc；D16：接入系统声音）。
//
// 参考原 embedded 的 QemuAudioCodec：通过 MMIO 虚拟音频设备（占用 I2S0 外设槽
// 0x6000F000）将 16kHz/16bit/mono PCM 直接转发到宿主 PC 声卡（QEMU 音频子系统
// ALSA / PulseAudio / WAV），无需 UART 桥接脚本。寄存器布局与 QEMU 侧
// esp32s3_qemu_audio.h 完全同步。

#include "qemu_devices.h"
#include "codec_pcm.h"   // board_qemu::ClampPcm / VolumeToScale（写路径限幅/缩放纯函数，AC-11 单测）

#include <cstring>

#include <esp_log.h>

namespace board_qemu {

using framework::AudioFrameCallback;  // 回调类型定义于 framework 命名空间（device/codec.h）

// MMIO 寄存器（与 QEMU esp32s3_qemu_audio.h 同步）。
#define QEMU_AUDIO_BASE 0x6000F000
#define QEMU_AUDIO_REG_DATA 0x00        // w: push 2 样本到 play FIFO; r: pop 2 样本从 rec FIFO
#define QEMU_AUDIO_REG_CTRL 0x04        // b0=play_en b1=rec_en b2=reset b3=ref_en
#define QEMU_AUDIO_REG_PLAY_FREE 0x08   // RO: play ring 空闲空间（32-bit 字）
#define QEMU_AUDIO_REG_REC_AVAIL 0x0C   // RO: rec ring 可用（32-bit 字；ref_en 时=帧数）
#define QEMU_AUDIO_REG_SIGNATURE 0x10   // RO: 0x51415544 ("QAUd")
#define QEMU_AUDIO_SIGNATURE 0x51415544
#define QEMU_AUDIO_CTRL_REC_EN (1u << 1)
#define QEMU_AUDIO_CTRL_REF_EN (1u << 3)  // AEC 参考通道开关（F-9 · 20261116_qemu-afe）
#define QEMU_AUDIO_SAMPLES_PER_WORD 2    // 每次 DATA 访问移动两个 16-bit 样本（一个 32-bit 字）

namespace {
constexpr char kTag[] = "qemu-codec";
// 外设总线非缓存，普通 volatile 指针即可（与原 embedded 一致）。
inline volatile uint32_t* reg32(uint32_t offset) {
    return reinterpret_cast<volatile uint32_t*>(QEMU_AUDIO_BASE + offset);
}
}  // namespace

esp_err_t QemuCodecDevice::Init() {
    EnsureDetected();  // 签名 + ref_en 协商（幂等；日志在此打印一次）
    ApplyVolume();  // 用当前默认音量(=kDefaultVolume)初始化缩放系数
    return ESP_OK;
}

// 设备探测（惰性一次性，call_once 并发安全）：签名判定 present_，present_ 时写 CTRL
// b3 (ref_en) 读回校验协商参考通道能力（F-9 · 20261116_qemu-afe）。
// 写后读回探测（AC-14）：旧 QEMU 二进制的 CTRL 掩码不含 b3 ⇒ 读回无 ref_en ⇒
// ref_capable_=false 走 mono 半双工（优雅退化，不崩溃不自激）；新 QEMU 读回一致 ⇒
// true 走交织。ref_en 置位后保持（rec 流格式恒与读方交织口径一致，StopInput 不清）。
void QemuCodecDevice::EnsureDetected() const {
    std::call_once(detect_once_, [this]() {
        const uint32_t sig = *reg32(QEMU_AUDIO_REG_SIGNATURE);
        auto* self = const_cast<QemuCodecDevice*>(this);
        if (sig != QEMU_AUDIO_SIGNATURE) {
            // 未在 patched QEMU 下运行：设备不存在，音频静默，不阻塞启动。
            ESP_LOGW(kTag, "QEMU 音频设备未就绪 @0x%08X (sig=0x%08X)；音频将为静音"
                           "（是否在 patched QEMU 下运行？）",
                     static_cast<unsigned>(QEMU_AUDIO_BASE), static_cast<unsigned>(sig));
            self->present_ = false;
            self->ref_capable_ = false;
            return;
        }
        self->present_ = true;
        // ref_en 协商：置 b3 → 读回校验（旧 QEMU 掩掉 b3 ⇒ 退化 mono）。
        uint32_t ctrl = *reg32(QEMU_AUDIO_REG_CTRL);
        ctrl |= QEMU_AUDIO_CTRL_REF_EN;
        *reg32(QEMU_AUDIO_REG_CTRL) = ctrl;
        self->ref_capable_ = ((*reg32(QEMU_AUDIO_REG_CTRL) & QEMU_AUDIO_CTRL_REF_EN) != 0);
        ESP_LOGI(kTag, "QEMU 音频设备就绪 @0x%08X (16kHz/16bit/%s)，接入系统声音",
                 static_cast<unsigned>(QEMU_AUDIO_BASE),
                 self->ref_capable_ ? "mono+AEC参考(交织)" : "mono");
    });
}

void QemuCodecDevice::Poll() {}

void QemuCodecDevice::SetMicMuted(bool muted) { mic_muted_ = muted; }
void QemuCodecDevice::SetAudioMuted(bool muted) { audio_muted_ = muted; }
bool QemuCodecDevice::MicMuted() const { return mic_muted_; }
bool QemuCodecDevice::AudioMuted() const { return audio_muted_; }

void QemuCodecDevice::ApplyVolume() {
    // 虚拟音频无硬件音量寄存器：把当前音量(0-100)换算为写入样本缩放系数，
    // Write() 据此缩放下行 PCM，使宿主侧（PA/WAV）可闻音量变化。
    out_volume_scale_ = VolumeToScale(volume());
}

esp_err_t QemuCodecDevice::StartInput(AudioFrameCallback cb, void* ctx) {
    (void)cb;
    (void)ctx;
    EnsureDetected();
    if (!present_) return ESP_ERR_NOT_SUPPORTED;
    uint32_t ctrl = *reg32(QEMU_AUDIO_REG_CTRL);
    ctrl |= QEMU_AUDIO_CTRL_REC_EN;  // rec_en
    // ref_en 保持置位（协商在 EnsureDetected 已定）：rec 流格式必须恒与读方口径
    // （交织帧）一致，会话启停不改变流格式（StopInput 不清 ref_en）。
    ctrl |= QEMU_AUDIO_CTRL_REF_EN;
    *reg32(QEMU_AUDIO_REG_CTRL) = ctrl;
    return ESP_OK;
}

void QemuCodecDevice::StopInput() {
    uint32_t ctrl = *reg32(QEMU_AUDIO_REG_CTRL);
    ctrl &= ~QEMU_AUDIO_CTRL_REC_EN;  // 清 rec_en；ref_en 保持（流格式恒定，见 StartInput）
    *reg32(QEMU_AUDIO_REG_CTRL) = ctrl;
}

// AEC 参考通道能力（F-9 · 20261116_qemu-afe）：getter 内惰性探测（call_once），
// 音频任务早于板级 Init 取用也正确；能力为设备属性、不随会话启停变化（与 moE/
// waveshare 板「常开」语义一致）。qemu_wake 不读音频，交织仅影响 AFE/上行读路径。
bool QemuCodecDevice::input_reference() const {
    EnsureDetected();
    return present_ && ref_capable_;
}

int QemuCodecDevice::input_channels() const {
    EnsureDetected();
    return (present_ && ref_capable_) ? 2 : 1;
}

esp_err_t QemuCodecDevice::StartOutput(AudioFrameCallback cb, void* ctx) {
    (void)cb;
    (void)ctx;
    if (!present_) return ESP_ERR_NOT_SUPPORTED;
    uint32_t ctrl = *reg32(QEMU_AUDIO_REG_CTRL);
    ctrl |= (1u << 0);  // play_en
    *reg32(QEMU_AUDIO_REG_CTRL) = ctrl;
    return ESP_OK;
}

void QemuCodecDevice::StopOutput() {
    uint32_t ctrl = *reg32(QEMU_AUDIO_REG_CTRL);
    ctrl &= ~(1u << 0);  // 清 play_en
    *reg32(QEMU_AUDIO_REG_CTRL) = ctrl;
}

int QemuCodecDevice::Read(int16_t* dest, int samples) {
    if (samples <= 0) return 0;
    EnsureDetected();
    if (!present_) {
        // 无虚拟设备：返回静音，调用方永不阻塞。
        std::memset(dest, 0, static_cast<size_t>(samples) * sizeof(int16_t));
        return 0;
    }

    // 宿主按真实采样时钟推送麦克风 PCM；QEMU 音频子系统在真实采样时钟上 pacing，
    // 仅返回 REC FIFO 中实际存在的样本（不足则短读，不补零假装输入存在）。
    // 交织契约（F-9 · 20261116_qemu-afe，ref_en 生效时）：samples=总交织样本数
    // （帧数=samples/2），每个 32-bit 字 = 1 帧，低 16 位=mic、高 16 位=ref —— 与
    // waveshare（ES7210 ch0/ch1）/ moE（软件回环）跨板 Read 契约统一；同一读取循环
    // 对 mono（旧 QEMU）/交织两种流格式天然同形（字内两样本序即帧序）。
    size_t got = 0;
    const size_t want = static_cast<size_t>(samples);
    while (got < want) {
        const uint32_t avail = *reg32(QEMU_AUDIO_REG_REC_AVAIL);  // 32-bit 字
        if (avail == 0) break;  // 当前无更多可读取样本
        uint32_t words = avail;
        const uint32_t words_needed = (want - got + 1) / QEMU_AUDIO_SAMPLES_PER_WORD;
        if (words > words_needed) words = words_needed;
        for (uint32_t i = 0; i < words && got < want; ++i) {
            const uint32_t w = *reg32(QEMU_AUDIO_REG_DATA);
            const int16_t s0 = static_cast<int16_t>(w & 0xffff);
            const int16_t s1 = static_cast<int16_t>((w >> 16) & 0xffff);
            dest[got++] = s0;
            if (got < want) dest[got++] = s1;
        }
    }
    // 不足部分填零，保证缓冲区良定义；但返回计数反映真实到达样本数。
    if (got < want) {
        std::memset(dest + got, 0, (want - got) * sizeof(int16_t));
    }
    return static_cast<int>(got);
}

int QemuCodecDevice::Write(const int16_t* data, int samples) {
    if (samples <= 0) return 0;
    if (!present_) return 0;  // 无虚拟设备：丢弃

    // 宿主按真实采样时钟拉取播放数据；ring 满时只写入可容纳部分，剩余由调用方稍后重试。
    size_t put = 0;
    const size_t total = static_cast<size_t>(samples);
    while (put < total) {
        const uint32_t free_words = *reg32(QEMU_AUDIO_REG_PLAY_FREE);  // 32-bit 字
        if (free_words == 0) break;
        const int16_t s0 = data[put++];
        const int16_t s1 = (put < total) ? data[put++] : static_cast<int16_t>(0);
        // 应用音量缩放（按当前 out_volume_scale_）后截断到 int16 范围（ClampPcm，纯函数便于单测）。
        const int v0 = ClampPcm(static_cast<int>(static_cast<float>(s0) * out_volume_scale_));
        const int v1 = ClampPcm(static_cast<int>(static_cast<float>(s1) * out_volume_scale_));
        const uint32_t w = static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(v0))) |
                           (static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(v1))) << 16);
        *reg32(QEMU_AUDIO_REG_DATA) = w;
    }
    return static_cast<int>(put);
}

}  // namespace board_qemu
