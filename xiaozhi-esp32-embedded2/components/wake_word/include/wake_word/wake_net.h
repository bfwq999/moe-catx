// 共享唤醒词检测器（板级无关，依赖 esp-sr）。
//
// 只做「加载 WakeNet 模型 + 喂入单声道 16k PCM + 命中回调」这一纯算法工作，不感知设备状态、
// 不碰任何板级代码；命中后由调用方（板级 WakeDevice）转译为硬件事实事件（EmitWakeWord）。
//
// 模型来源（20261118_wakenet-switch）：统一模型根目录（assets `/assets/wake_word`），
// esp-sr MODEL_IN_SDCARD 目录模式加载；Initialize 按双下载槽顺序尝试（_MODEL_INFO_
// 在位者 = 上次完整下载的活跃模型，见下方槽常量注释），都无效回退首个 WN 前缀模型
//（出厂默认词）；SetModel(model_root, model_name) 热装载切换（销毁句柄 → deinit 复位
// 扫描单例 → 重扫 → 按名装载；失败回退默认词）。默认词模型由烧录侧出厂预置（永不
// 覆盖），下载的新模型由应用侧 WakeModelUpdate 写入双槽并翻槽。
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "esp_wn_iface.h"
#include "esp_wn_models.h"
#include "model_path.h"

// ── 唤醒词双下载槽口径（2026-11-22，对齐数字人 xiaozhi/0|1 双槽模式）────────────
// 服务端下发的唤醒词模型写入两个预置槽之一（备槽覆盖下载，活动槽不动），esp-sr
// 模型名 = 目录名，槽名即装载名。与 dh 的差异：翻槽指针不用 NVS——「槽内
// _MODEL_INFO_ 是否在位」即活动指针（有效槽 = 完整下载的模型），flash 自描述、
// 任意时刻崩溃一致；装载成功后降级旧槽（删其 _MODEL_INFO_）⇒ 稳态恰一槽有效。
// 出厂默认词目录永不改写，恒作回退。main 侧 WakeModelUpdate 与本组件共用这些
// 常量（单一真源，防两侧字面量漂移）。
inline constexpr const char* kWakeSlot0Name = "wn9_slot0";                      // 下载槽 0
inline constexpr const char* kWakeSlot1Name = "wn9_slot1";                      // 下载槽 1
inline constexpr const char* kWakeDefaultModelName = "wn9l_nihaoxiaozhi_tts3";  // 出厂默认词（永不覆盖）

class EspWakeWord {
public:
    EspWakeWord() = default;
    ~EspWakeWord();

    // 从 assets 路径加载 WakeNet 模型：按双槽顺序尝试 kWakeSlot0Name → kWakeSlot1Name
    //（_MODEL_INFO_ 在位的槽 = 上次完整下载的活跃模型），都无效回退目录首个 WN 前缀
    // 模型（出厂默认词）；无模型 / 加载失败 ⇒ 返回 false（能力不可用，不崩）。
    bool Initialize(const char* model_path);

    // 热装载切换到指定模型（20261118_wakenet-switch AC-31/AC-32）：同名幂等成功
    //（force_reload=true 时跳过幂等强制重装载——防御性保留，双槽口径下切槽本就换名）；
    // 本地缺失/装载失败 ⇒ 回退重装载出厂默认词（按 kWakeDefaultModelName 精确匹配，
    // 找不到再退首个 WN）并返回 false（不崩）。
    // model_root 为统一模型根目录（与 Initialize 同路径）。
    bool SetModel(const char* model_root, const char* model_name,
                  bool force_reload = false);

    // 喂入一帧单声道 16k 16bit PCM；内部按模型 chunksize 累积并 detect，命中即回调。
    void Feed(const int16_t* data, size_t count);

    void OnWakeWordDetected(std::function<void(const std::string&)> cb) { wake_cb_ = std::move(cb); }

    void Start() { running_ = true; }
    void Stop();

    bool IsAvailable() const { return wakenet_data_ != nullptr; }
    int SampleRate() const;
    const std::string& GetLastDetectedWakeWord() const { return last_wake_word_; }
    // 当前装载的模型名（test-only 只读；UT 断言热装载锚点，不改运行行为）。
    const std::string& CurrentModelName() const { return current_model_name_; }

private:
    // 从模型根创建句柄：exact_name 非空 ⇒ 按名精确匹配；nullptr ⇒ 目录首个 WN 前缀（默认词）。
    // 成功记 current_model_name_ 并打装载锚点；失败时内部状态清理为「不可用」。
    bool CreateFromRoot(const char* model_root, const char* exact_name);
    // 销毁当前 wn 句柄（不动扫描列表）。
    void CleanupHandle();
    // sdcard 模式扫描列表补齐影子 model_data（esp-sr 2.4.7 deinit 非对称缺陷规避，见 .cc）。
    static void PadSdcardListForDeinit(srmodel_list_t* models);
    // sdcard 扫描形态（model_data 为 NULL）下，把 <model_root>/<模型名>/ 目录下全部常规
    // 文件读进内存、按 mmap 形态补齐 model_data（esp-sr 2.4.7 sdcard 扫描只登记名字，
    // wakenet create() 拿不到数据即崩，见 .cc）。失败时内部清理回 sdcard 原始形态。
    bool MaterializeSdcardModelData(srmodel_list_t* models, const char* model_root);
    // 释放物化文件内容/文件名的持久缓冲（须在 esp_srmodel_deinit 之后调用）。
    void ReleaseOwnedModelBufs();
    // 模型扫描列表 deinit 单点：补齐/校验列表形状后调 esp_srmodel_deinit；形状不可恢复
    // 则放弃清理防崩；并随单点释放 owned 物化缓冲（析构与 SetModel 两处调用）。
    void SafeDeinitModels();

    const esp_wn_iface_t* wakenet_iface_ = nullptr;
    model_iface_data_t* wakenet_data_ = nullptr;
    srmodel_list_t* wakenet_model_ = nullptr;
    bool owns_models_ = false;
    uint8_t* model_buf_ = nullptr;   // srmodel_load 的持久缓冲（打包二进制模式），须随实例释放
    // sdcard 目录物化模式下的持久缓冲（文件内容 + 文件名字符串，成对登记）；
    // srmodel_mmap_deinit 只释放三数组与 srmodel_data_t，不释放它们指向的内容，须随实例释放
    std::vector<void*> owned_model_bufs_;
    std::string current_model_name_;
    std::atomic<bool> running_{false};
    std::function<void(const std::string&)> wake_cb_;
    std::string last_wake_word_;
    std::vector<int16_t> input_buffer_;
    std::mutex mutex_;
};
