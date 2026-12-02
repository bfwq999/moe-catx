#ifndef FRAMEWORK_DEVICE_CODEC_H_
#define FRAMEWORK_DEVICE_CODEC_H_

#include <cstddef>
#include <cstdint>

#include "device/device_base.h"

namespace framework {

// 音频采集回调（函数指针 + ctx，**不用 std::function**：与板级 REPL trampoline 同风格，
// 避免框架头引入 <functional> 与异常 / RTTI 开销）。
using AudioFrameCallback = void (*)(const int16_t* samples, size_t count, void* ctx);

// D5 音频编解码器 Codec（device-state-machine.md §13）。
// 麦克风 / 扬声器静音为**属性非事件**（mic_muted / audio_muted），故本设备不定义事件。
class CodecDevice : public Device {
public:
    // 音量默认值（0-100）。板级若未显式设置，沿用此默认；NVS 持久化的音量在运行时经
    // SetVolume 覆盖（见 main/xiaozhi 的音量恢复逻辑）。
    static constexpr int kDefaultVolume = 60;

    virtual void SetMicMuted(bool muted) { (void)muted; }
    virtual void SetAudioMuted(bool muted) { (void)muted; }

    // ── 音量控制（「调节声音」MCP 工具落点）──
    // 取值 0-100，越界自动夹紧；写入后调用板级 ApplyVolume() 落硬件。
    int volume() const { return volume_; }
    void SetVolume(int volume) {
        if (volume < 0) volume = 0;
        if (volume > 100) volume = 100;
        volume_ = volume;
        ApplyVolume();
    }
    // 板级音量落点（写硬件寄存器 / 缩放系数等）；默认空实现（无真实音频的板级不报错）。
    virtual void ApplyVolume() {}

    // ── 采集侧接口（REQ-1：物理层取音频帧的基础）──
    // 播放 / 解码属表现层专项，不在本次扩展范围；不支持采集时默认给 0 / 不支持的返回值。
    virtual int InputSampleRate() const { return 0; }   // 0 = 不支持采集
    virtual esp_err_t StartInput(AudioFrameCallback cb, void* ctx) {
        (void)cb;
        (void)ctx;
        return ESP_ERR_NOT_SUPPORTED;
    }
    virtual void StopInput() {}

    // ── 采集侧 AEC 能力自报（20261114_full-duplex-voice · F-18 / T-22）──
    // input_reference()：采集的**末通道**是否为播放回环参考信号（true → 可做 AEC 回声消除）。
    //   默认 false：无参考通道的板维持半双工（播放期抑制上行），语义不变（AC-103）。
    // input_channels()：采集总通道数（mic + 参考）。默认 1（单声道）。
    //   注意：本接口自报的是**交织帧的通道数**——Read() 取回的是各通道交错的 PCM，
    //   故按本通道数折算样本量（上层喂 AFE 时据此组 "MR" 格式）。
    virtual bool input_reference() const { return false; }
    virtual int input_channels() const { return 1; }

    // ── AEC 回声相关诊断（20261124_self-echo-loop · AC-165 第六道闸跨层信号）──
    // 「最近上行批次 mic × 播放参考归一化互相关峰值」查询（板级复用参考时延校准的
    // 既有互相关计算，按采集批次滚动更新）。应用层 barge-in 第六道闸据此判回声残留
    // （回声与参考高度相关，真人语音不相关）。默认实现返回 0——无板级信号（非 AEC
    // 板 / 无参考 / 未校准）时第六道闸放行，既有五道门语义不变。
    virtual float LastEchoCorrPeak() const { return 0.0f; }

    // ── 播放侧接口（REQ-18 / T18：下行 tts 音频播放；表现层专项）──
    // 本期框架默认实现为空接收（QEMU 无真实音频，design §8.8）；真实播放随板级适配器重载。
    virtual esp_err_t StartOutput(AudioFrameCallback cb, void* ctx) {
        (void)cb;
        (void)ctx;
        return ESP_ERR_NOT_SUPPORTED;
    }
    virtual void StopOutput() {}

    // ── 同步采集 / 播放（D16：由 codec 实现；真实硬件走 I2S/CODEC，QEMU 走 MMIO 虚拟音频设备）──
    // 返回实际读 / 写的样本数；不支持时返回负数（默认实现返回 -1）。
    virtual int Read(int16_t* dest, int samples) {
        (void)dest;
        (void)samples;
        return -1;
    }
    virtual int Write(const int16_t* data, int samples) {
        (void)data;
        (void)samples;
        return -1;
    }

private:
    int volume_ = kDefaultVolume;  // 当前音量（0-100），经 SetVolume 维护
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_CODEC_H_
