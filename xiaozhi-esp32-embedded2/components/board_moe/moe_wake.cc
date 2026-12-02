// MOE-CAT XD 板 D11 唤醒检测适配器实现（REQ-1 / REQ-3 / REQ-6 / REQ-18）。
//
// 本文件属**板级组件** components/board_moe/，只报「检测到唤醒词」这一硬件事实，
// 不感知设备状态、不做任何业务响应（REQ-2）。
//
// 检测链路（20261118_wakenet-switch：单 WakeNet 检测器，MultiNet 称呼链已移除）：Init() 从
// assets 统一模型根加载出厂默认词模型；StartDetection() 打开板级 codec 输入并起采集任务，把
// 降混单声道 16k PCM 喂入 EspWakeWord；命中经 EmitWakeWord() 上报（词值随热装载模型变化）。
// 无模型 / 无麦克风时优雅降级（IsAvailable=false、Start/StopDetection 为空操作、不产事件）。

#include "moe_devices.h"

#include <cstring>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：moe_wake 经 Launch，kPsramOnly 原值平移）

namespace board_moe {

namespace {

constexpr char kTag[] = "MoeWake";

// 启停临界区 RAII 卫（AC-28）：StartDetection/StopDetection 全程持同一把递归互斥锁，
// 保证 running_ 翻转与 task_ 写入/回收对外原子，消除播报期高频启停的句柄撕裂。
class StateLock {
public:
    explicit StateLock(SemaphoreHandle_t mutex) : mutex_(mutex) {
        if (mutex_ != nullptr) xSemaphoreTakeRecursive(mutex_, portMAX_DELAY);
    }
    ~StateLock() {
        if (mutex_ != nullptr) xSemaphoreGiveRecursive(mutex_);
    }
    StateLock(const StateLock&) = delete;
    StateLock& operator=(const StateLock&) = delete;

private:
    SemaphoreHandle_t mutex_;
};

// 等待采集任务挂起，设超时上界（AC-28：句柄失效后不无限等）。
// 返回 true 表示已挂起，false 表示超时（此时仍须按契约回收任务）。
bool WaitSuspended(TaskHandle_t task, TickType_t timeout_ticks) {
    if (task == nullptr) {
        return false;  // 双保险：句柄为空直接判超时，不喂给 eTaskGetState
    }
    const TickType_t deadline = xTaskGetTickCount() + timeout_ticks;
    while (eTaskGetState(task) != eSuspended) {
        if (static_cast<int32_t>(xTaskGetTickCount() - deadline) >= 0) {
            return false;
        }
        vTaskDelay(1);
    }
    return true;
}

}  // namespace

void MoeWakeDevice::CaptureTask(void* arg) {
    auto* self = static_cast<MoeWakeDevice*>(arg);
    self->RunCapture();
    xSemaphoreGive(self->task_exited_);  // 通知 StopDetection：本任务已不再触碰 codec / 缓冲
    // 栈在 PSRAM（xTaskCreateWithCaps），不能自删；挂起等 StopDetection 以 vTaskDeleteWithCaps 回收。
    vTaskSuspend(nullptr);
}

esp_err_t MoeWakeDevice::Init() {
    task_exited_ = xSemaphoreCreateBinary();
    state_mutex_ = xSemaphoreCreateRecursiveMutex();  // 启停互斥（AC-28）
    if (state_mutex_ == nullptr) {
        ESP_LOGE(kTag, "启停互斥锁创建失败，唤醒检测降级为不可用");
        return ESP_ERR_NO_MEM;
    }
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

void MoeWakeDevice::Poll() {
    // 采集在独立任务内进行，无需轮询。
}

esp_err_t MoeWakeDevice::StartDetection() {
    StateLock lock(state_mutex_);  // AC-28：启停全临界区互斥

    if (!detector_.IsAvailable()) {
        return ESP_OK;  // 能力不可用 ⇒ 空操作且不报错（AC-3）
    }
    if (running_) {
        // 采集任务仍在跑：上次命中后 EspWakeWord 已自停（running=false），此处须重新武装，
        // 否则状态机未经 StopDetection 直接再次打开检测时唤醒只能触发一次。
        detector_.Start();
        return ESP_OK;
    }
    if (codec_ == nullptr || task_exited_ == nullptr) {
        ESP_LOGW(kTag, "codec 未注入，无法采集，唤醒检测降级");
        return ESP_OK;
    }

    // 打开 codec 输入（忽略回调参数，采集由本任务主动 Read 驱动）。
    // codec 侧对输入做引用计数：与小智会话共享同一路麦克风，互不关闭对方。
    esp_err_t err = codec_->StartInput(nullptr, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(kTag, "打开音频输入失败 (err=%d)", static_cast<int>(err));
        return err;
    }

    detector_.Start();
    running_ = true;
    // 交织帧缓冲（[mic, ref] 交替，F-18）：Read 契约为交织总样本数，降混后取 mic 喂 WakeNet。
    stereo_buf_.resize(static_cast<size_t>(kCaptureChunk) * 2);
    mono_buf_.resize(static_cast<size_t>(kCaptureChunk));
    xSemaphoreTake(task_exited_, 0);  // 清掉可能残留的退出信号
    // 栈放 PSRAM：8KB 内部 RAM 很紧张（实测挤掉 OTA 任务的 16KB 栈 ⇒「创建 OTA 任务失败」）。
    // 本任务只做 I2S 读 + WakeNet 运算，不碰 flash，PSRAM 栈安全。
    // moe_wake 经统一门面 Launch（kPsramOnly：PSRAM 优先、不回退片内，保留既有语义，F-9）
    framework::task::TaskSpec moe_wake_spec{"moe_wake", kTaskStackBytes, 5, -1,
        framework::task::TaskDomain::kPsramOnly, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(moe_wake_spec, &MoeWakeDevice::CaptureTask, this, &task_)) {
        ESP_LOGE(kTag, "采集任务创建失败");
        running_ = false;  // 回滚：本临界区内复原，对外无「标志开、句柄空」窗口
        detector_.Stop();
        codec_->StopInput();
        return ESP_FAIL;
    }
    // running_ 置位在 Launch 之前（采集任务启动循环须见 true）；AC-28 不变量由同一临界区
    // 保证：启停全程持 state_mutex_，Launch 失败时在本临界区内回滚 running_/detector_/input，
    // 对外不会观察到「标志已开、句柄为空」的稳态窗口。
    ESP_LOGI(kTag, "唤醒采集已启动");
    return ESP_OK;
}

esp_err_t MoeWakeDevice::StopDetection() {
    StateLock lock(state_mutex_);  // AC-28：启停全临界区互斥

    if (!running_) {
        return ESP_OK;
    }
    running_ = false;
    detector_.Stop();
    // 先等采集任务退出（单次 Read 为 20ms 帧，正常远小于超时），再关输入、释放缓冲，
    // 避免任务仍在 Read / Feed 时缓冲被释放（use-after-free）。
    const bool exited = (xSemaphoreTake(task_exited_, pdMS_TO_TICKS(1000)) == pdTRUE);
    if (!exited) {
        ESP_LOGW(kTag, "采集任务退出超时");
    }
    // AC-28：eTaskGetState / DeleteWithCaps 前必判 task_ 非空——并发启停或 Launch 失败路径下
    // task_ 可能为空/悬垂，裸传即 configASSERT(pxTCB) 复位（2026-11-28 真机崩溃根因）。
    if (task_ != nullptr) {
        // Give 之后到真正挂起之间有极短窗口；等待设上界，防句柄失效后无限等（AC-28）。
        if (!WaitSuspended(task_, pdMS_TO_TICKS(100))) {
            ESP_LOGW(kTag, "采集任务挂起等待超时，仍按门面回收");
        }
        // 跨任务删除必须走门面 DeleteWithCaps：内部严格「先 UnregisterTask 再
        // vTaskDeleteWithCaps」。此前直接 vTaskDeleteWithCaps 会残留悬垂句柄，
        // TaskMon 下一轮采样到已释放的 moe_wake TCB 即 LoadProhibited
        // （2026-11-06 真机 Guru Meditation：detection=off 后崩溃复盘根因）。
        // AC-28 超时分支同样回收，不得只置空而遗留活任务（防下次 Start 覆盖句柄）。
        framework::task::DeleteWithCaps(task_);  // 回收 TCB 与 PSRAM 栈
        task_ = nullptr;
    }
    if (codec_ != nullptr) {
        codec_->StopInput();
    }
    stereo_buf_.clear();
    mono_buf_.clear();
    return ESP_OK;
}

void MoeWakeDevice::RunCapture() {
    detector_.OnWakeWordDetected([this](const std::string& word) {
        ESP_LOGI(kTag, "检测到唤醒词: %s", word.c_str());
        EmitWakeWord(word.c_str());
    });
    int peak = 0;
    int frames = 0;
    while (running_) {
        // 交织帧契约（与 waveshare_wake 同构，F-18）：Read 返回 [mic, ref] 交织（总样本数），
        // 取 ch0（mic）降混后喂 WakeNet —— 参考通道仅供 AFE 消回声，不参与唤醒。
        const int n = codec_->Read(stereo_buf_.data(), static_cast<int>(stereo_buf_.size()));
        if (n <= 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        const int chunk = n / 2;
        for (int i = 0; i < chunk; ++i) {
            mono_buf_[static_cast<size_t>(i)] = stereo_buf_[static_cast<size_t>(i) * 2];
        }
        for (int i = 0; i < chunk; ++i) {
            const int a = mono_buf_[i] < 0 ? -static_cast<int>(mono_buf_[i]) : mono_buf_[i];
            if (a > peak) peak = a;
        }
        // 诊断：约每 5 秒打印一次麦克风峰值，便于区分「没声音进来」与「模型没命中」。
        if (++frames >= 250) {
            ESP_LOGI(kTag, "麦克风近 5s 峰值=%d", peak);
            peak = 0;
            frames = 0;
        }
        detector_.Feed(mono_buf_.data(), static_cast<size_t>(chunk));
    }
}

esp_err_t MoeWakeDevice::SetWakeWordModel(const char* model_name, bool force_reload) {
    // 非法名直接拒绝（防穿越，双保险）；热装载切换（承 wake F-7；force_reload 透传
    // ——单槽覆盖下载后槽名不变内容已换，须强制重扫）：成功 ESP_OK（锚点「唤醒词模型
    // 切换」）；本地缺失 ⇒ ESP_ERR_NOT_FOUND（检测器已回退默认词装载，保持可用）。
    if (model_name == nullptr || model_name[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    return detector_.SetModel(kModelPath, model_name, force_reload) ? ESP_OK
                                                                    : ESP_ERR_NOT_FOUND;
}

}  // namespace board_moe
