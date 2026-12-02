// AFE 引擎片内栈同步装配载体（20261122_vadnet-bargein §6.1 / 20261122_music-afe-bargein）。
//
// 为什么存在：引擎 Init 的 create_from_config 在 vadnet/wakenet 生效时走预编译库
// model_create → get_spiffs_index → fopen——sdcard（MODEL_IN_SDCARD）模式下**按 base path
// 重开模型文件**，含 littlefs flash 读。而工程内两处引擎宿主任务的栈都在 PSRAM
// （xiaozhi 采集任务 40KB opus 开销、音乐采集任务同款），PSRAM 栈任务调用链禁读 flash
// （关 cache 期间 PSRAM 栈访问即 esp_task_stack_is_sane_cache_disabled 断言；两次真机复盘）。
//
// 机制：xTaskCreate（非 WithCaps）直建短命任务——FreeRTOS 保证任务栈只从**片内堆**分配，
// 不可能落 PSRAM（任务门面 kInternalFirst 会回退 PSRAM，不满足红线，故不用门面）；载体任务
// 同步执行 engine->Init 后 give 信号量自删，调用方 take 等待。可从任意栈域任务调用。

#pragma once

#include <cstdint>

#include "afe_audio_engine.h"

namespace app {

struct AfeEngineBootParams {
    int channels;             // 采集总通道数（mic + 参考）
    bool has_reference;       // 末通道是否为播放参考通道
    int frame_duration_ms;    // 上行帧长（ms，如 60）
    bool enable_wakenet;      // 是否装载 AFE 内置唤醒词（音乐态打断通路用）
};

// 同步装配：创建片内栈短命任务执行 engine->Init(...)，阻塞至完成或超时。
// 返回 Init 结果；载体任务创建失败（片内连续块不足）或超时返回 false——**不回退 PSRAM**
//（会复现关 cache 断言），由调用方本轮降级、后续自行重试。
bool AfeEngineBootSync(AfeAudioEngine* engine, const AfeEngineBootParams& params,
                       uint32_t timeout_ms);

}  // namespace app
