// Waveshare 1.75C 板 D11 唤醒检测适配器实现（REQ-1 / REQ-3 / REQ-6 / REQ-18）。
//
// 本文件属**板级组件** components/board_waveshare_amoled_175c/，只报「检测到唤醒词」
// 这一硬件事实，不感知设备状态、不做任何业务响应（REQ-2）。
//
// 检测链路：Init() 从 assets 分区加载 WakeNet 模型；StartDetection() 打开板级 codec 输入并
// 起采集任务，把单声道 16k PCM 喂入 EspWakeWord；命中经 EmitWakeWord() 上报。无模型 / 无
// 麦克风时优雅降级（IsAvailable=false、Start/StopDetection 为空操作、不产事件）。

#include "waveshare_devices.h"

#include <cstring>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：ws175c_wake 经 Launch，kInternalFirst 原值平移）

namespace board_ws175c {

namespace {

constexpr char kTag[] = "Ws175cWake";

}  // namespace

void WaveshareWakeDevice::CaptureTask(void* arg) {
    static_cast<WaveshareWakeDevice*>(arg)->RunCapture();
    // 退出前注销总账句柄，避免 TaskMon 采样悬垂 TCB（2026-11-05 真机复盘）。
    framework::task::UnregisterTask(xTaskGetCurrentTaskHandle());
    vTaskDelete(nullptr);
}

esp_err_t WaveshareWakeDevice::Init() {
    // WakeNet 主唤醒（AC-30 出厂装载）：统一模型根目录中首个 WN 前缀模型 = 出厂默认词
    //「你好小智」（wn9l_nihaoxiaozhi_tts3 出厂预置）。
    //〔mn6 PSRAM 余量门随 MultiNet 移除废止（20261118_wakenet-switch）——wn9 单模型 PSRAM
    // 占用远低，L2 8M 基线 OOM 根因消除；加载/采集链口径不变。〕
    if (!detector_.Initialize(kModelPath)) {
        ESP_LOGW(kTag, "本地语音唤醒模型不可用，唤醒检测降级（IsAvailable=false）");
        return ESP_OK;  // 降级：能力缺失不视为失败（REQ-3）
    }
    ESP_LOGI(kTag, "本地语音唤醒已就绪（模型路径 %s）", kModelPath);
    return ESP_OK;
}

void WaveshareWakeDevice::Poll() {
    // 采集在独立任务内进行，无需轮询。
}

esp_err_t WaveshareWakeDevice::StartDetection() {
    if (!detector_.IsAvailable()) {
        return ESP_OK;  // 能力不可用 ⇒ 空操作且不报错（AC-3）
    }
    if (running_) {
        return ESP_OK;
    }
    if (codec_ == nullptr) {
        ESP_LOGW(kTag, "codec 未注入，无法采集，唤醒检测降级");
        return ESP_OK;
    }

    // 打开 codec 输入（忽略回调参数，采集由本任务主动 Read 驱动）。
    esp_err_t err = codec_->StartInput(nullptr, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "打开音频输入失败 (err=%d)", static_cast<int>(err));
        return err;
    }

    detector_.Start();
    running_ = true;
    stereo_buf_.resize(static_cast<size_t>(kCaptureChunk) * 2);
    mono_buf_.resize(static_cast<size_t>(kCaptureChunk));
    // ws175c_wake 经统一门面 Launch（kInternalFirst），原值平移（4096/优先级5/不绑核，F-9）
    framework::task::TaskSpec ws175c_wake_spec{"ws175c_wake", 4096, 5, -1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(ws175c_wake_spec, &WaveshareWakeDevice::CaptureTask, this, &task_)) {
        ESP_LOGE(kTag, "采集任务创建失败");
        running_ = false;
        detector_.Stop();
        codec_->StopInput();
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t WaveshareWakeDevice::StopDetection() {
    if (!running_) {
        return ESP_OK;
    }
    running_ = false;
    if (codec_ != nullptr) {
        codec_->StopInput();
    }
    detector_.Stop();
    // 任务会在读到 running_=false 后自行退出并 vTaskDelete；此处释放缓冲。
    stereo_buf_.clear();
    mono_buf_.clear();
    task_ = nullptr;
    return ESP_OK;
}

void WaveshareWakeDevice::RunCapture() {
    detector_.OnWakeWordDetected([this](const std::string& word) {
        ESP_LOGI(kTag, "检测到唤醒词: %s", word.c_str());
        EmitWakeWord(word.c_str());
    });
    while (running_) {
        const int n = (codec_ != nullptr)
                          ? codec_->Read(stereo_buf_.data(),
                                         static_cast<int>(stereo_buf_.size()))
                          : 0;
        if (n <= 0) {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }
        // 立体声降混：取左声道（ES7210 单麦克风通常落在左声道）。
        const int frames = n / 2;
        for (int i = 0; i < frames; ++i) {
            mono_buf_[i] = stereo_buf_[static_cast<size_t>(i) * 2];
        }
        detector_.Feed(mono_buf_.data(), static_cast<size_t>(frames));
    }
}

esp_err_t WaveshareWakeDevice::SetWakeWordModel(const char* model_name,
                                                bool force_reload) {
    // 非法名直接拒绝（防穿越，双保险）；热装载切换（承 wake F-7；force_reload 透传
    // ——单槽覆盖下载后强制重扫）：成功 ESP_OK（锚点「唤醒词模型切换」）；本地缺失 ⇒
    // ESP_ERR_NOT_FOUND（检测器已回退默认词装载，保持可用）。
    if (model_name == nullptr || model_name[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    return detector_.SetModel(kModelPath, model_name, force_reload) ? ESP_OK
                                                                    : ESP_ERR_NOT_FOUND;
}

}  // namespace board_ws175c
