// QEMU 板 D11 唤醒检测适配器实现（specs/specs/qemu F-10 · 20261117_qemu-wake 真检测）。
//
// 本文件属**板级组件** components/board_qemu/，只报「检测到唤醒词」这一硬件事实，
// 不感知设备状态、不做任何业务响应（wake REQ-2）。
//
// 检测链路（AC-16~20 + AC-24）：Init() 从 assets 统一模型根 /assets/wake_word 加载出厂默认词
// 模型；StartDetection() 打开 QemuCodecDevice 输入并起板级采集任务（framework::task::Launch，
// 原值平移 waveshare 口径）；任务循环 Read → mono 直取（参考通道未生效）或 DecodeMicCh0
// 取 ch0 降混（ref_en 交织 [mic, ref]）→ 喂入检测器；命中经 EmitWakeWord() 上报（词值来自
// 检测器，随热装载模型变化）。无模型 / 非 patched QEMU（Read 静音）时优雅降级（不产事件、
// 不崩）。SetWakeWordModel 热装载承 wake F-7（缺失 ESP_ERR_NOT_FOUND 回退默认词）。
// 〔MultiNet 双检测器/称呼命令词/PSRAM 门随 20261118_wakenet-switch 移除，见 F-10 变更记录。〕

#include "qemu_devices.h"

#include <cstring>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "task_launcher.h"  // 统一任务创建门面（qemu_wake 经 Launch，waveshare 原值平移）

#include "wake_downmix.h"  // DecodeMicCh0（交织取 ch0 降混，host 单测锁定）

namespace board_qemu {

namespace {

constexpr char kTag[] = "QemuWake";

}  // namespace

void QemuWakeDevice::CaptureTask(void* arg) {
    static_cast<QemuWakeDevice*>(arg)->RunCapture();
    // 退出前注销总账句柄，避免 TaskMon 采样悬垂 TCB（2026-11-05 真机复盘，check_task_caps 规则 6）。
    framework::task::UnregisterTask(xTaskGetCurrentTaskHandle());
    vTaskDelete(nullptr);
}

esp_err_t QemuWakeDevice::Init() {
    // 【临时验证·关断】跳过 wakenet 模型加载（2026-11-22 用户裁定）：wakenet9l 模型从
    // assets littlefs（QEMU 模拟 flash）读取 + 物化进内存 + MC Quantized 量化表构建，
    // 在 ASan/O0 TCG 下被放大 3~7 倍，是启动期卡顿主要来源之一；且出厂装载后又会被
    // WakeModelDl 回退链重复加载一遍（双倍）。本改动验证「关闭加载后启动是否提速」。
    // 回退方式：恢复下方 detector_.Initialize(kModelPath) 调用即可。
    // 副作用：IsAvailable=false ⇒ detect 本就不跑（StartDetection 已无条件关断）、
    // SetWakeWordModel 降级；REPL wake 语义命令不受影响（不依赖 detector）。
    ESP_LOGW(kTag, "【临时关断】wakenet 模型加载已跳过（QEMU 启动提速验证，detect 本就关断）");
    return ESP_OK;
    // WakeNet 主唤醒（AC-16 / AC-30 出厂装载）：统一模型根目录中首个 WN 前缀模型 = 出厂默认词
    //「你好小智」（wn9l_nihaoxiaozhi_tts3 出厂预置）；就绪 ⇒ IsAvailable=true（锚点随串口留证）；
    // 缺失/损坏 ⇒ false 且不崩（「wake model not found」warn，降级不 abort）。
    //〔mn6 PSRAM 余量门随 MultiNet 移除废止——wn9 单模型 PSRAM 占用远低，L2 8M OOM 根因消除。〕
    if (!detector_.Initialize(kModelPath)) {
        ESP_LOGW(kTag, "本地语音唤醒模型不可用，唤醒检测降级（IsAvailable=false）");
        return ESP_OK;  // 降级：能力缺失不视为失败
    }
    ESP_LOGI(kTag, "本地语音唤醒已就绪（模型路径 %s）", kModelPath);
    return ESP_OK;
}

void QemuWakeDevice::Poll() {
    // 采集在独立任务内进行，无需轮询。
}

esp_err_t QemuWakeDevice::StartDetection() {
    if (!detector_.IsAvailable()) {
        return ESP_OK;  // 能力不可用 ⇒ 空操作且不报错（AC-19）
    }
    // qemu 仿真边界关断（F-CHA-06）：esp-sr 2.4.7 预编译库的 wakenet9l detect（dl_tie728
    // SIMD 汇编）在本 fork qemu 下确定性 IllegalInstruction（同 PC 0x420b2e82 复现；栈用量仅
    // 336B 排除溢出、qemu 已实现 ee.* 系排除 ISA 全缺——与 AGENTS「esp-sr UT 特有崩溃与真机
    // 无关」同类仿真限制）。模型加载/装载/采集链/事件出口代码全部保留（静态面与真机同源），
    // 仅 detect 计算步不启动；REPL wake 语义命令（AC-4）继续承载 qemu 板唤醒链路验证。
    // 升级条件：真机验收轮 / qemu 底座补齐 esp-sr 指令仿真（跨仓需求回流）。
    ESP_LOGW(kTag, "qemu 仿真不支持 esp-sr detect 计算（SIMD 边界），本地唤醒检测不启动"
                   "（REPL wake 语义命令可用；真机板不受影响）");
    return ESP_OK;
    if (running_) {
        return ESP_OK;  // 重复开启幂等（AC-19）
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
    // Read 缓冲按交织容量分配（mono 模式 Read 返回数减半，同样够用）；mono 缓冲 20ms 帧。
    capture_buf_.resize(static_cast<size_t>(kCaptureChunk) * 2);
    mono_buf_.resize(static_cast<size_t>(kCaptureChunk));
    // qemu_wake 经统一门面 Launch（kInternalFirst），原值平移 waveshare（4096/优先级5/不绑核）
    // ——栈深 4096 改 8192（L2 实证：WakeNet detect 深层调用把 4KB 栈打穿，返回地址冲毁致
    // IllegalInstruction 重启循环；moe 口径同此教训「WakeNet detect 栈开销大，4KB 有溢出风险」
    // 用 8192，qemu_wake 为 qemu 板常开监听 detect，须对齐 moe 栈深）。
    framework::task::TaskSpec qemu_wake_spec{"qemu_wake", 8192, 5, -1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(qemu_wake_spec, &QemuWakeDevice::CaptureTask, this, &task_)) {
        ESP_LOGE(kTag, "采集任务创建失败");
        running_ = false;
        detector_.Stop();
        codec_->StopInput();
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t QemuWakeDevice::StopDetection() {
    if (!running_) {
        return ESP_OK;
    }
    running_ = false;
    if (codec_ != nullptr) {
        codec_->StopInput();
    }
    detector_.Stop();
    // 任务会在读到 running_=false 后自行退出并 vTaskDelete；此处释放缓冲（AC-19 不悬垂）。
    capture_buf_.clear();
    mono_buf_.clear();
    task_ = nullptr;
    return ESP_OK;
}

void QemuWakeDevice::RunCapture() {
    // WakeNet 命中：报「检测到唤醒词」+ 检测器词值（AC-18 正例日志锚点）。
    detector_.OnWakeWordDetected([this](const std::string& word) {
        ESP_LOGI(kTag, "检测到唤醒词: %s", word.c_str());
        EmitWakeWord(word.c_str());
    });
    while (running_) {
        if (codec_ == nullptr) {
            vTaskDelay(pdMS_TO_TICKS(2));
            continue;
        }
        // input_reference()：true=ref_en 交织 [mic, ref]（samples=总交织样本数，帧数=samples/2，
        // F-9 契约）；false=mono（样本流即单声道）。
        const bool ref = codec_->input_reference();
        const int n = codec_->Read(capture_buf_.data(), kCaptureChunk * (ref ? 2 : 1));
        if (n <= 0) {
            vTaskDelay(pdMS_TO_TICKS(2));  // 读空快速让出，不阻塞（AC-17）
            continue;
        }
        size_t frames = 0;
        if (ref) {
            // 交织：取每帧 ch0（mic，低 16 位）降混（DecodeMicCh0，host 单测锁定）。
            frames = DecodeMicCh0(capture_buf_.data(), static_cast<size_t>(n), mono_buf_.data());
        } else {
            // mono：样本直取（无交织）。
            frames = static_cast<size_t>(n);
            std::memcpy(mono_buf_.data(), capture_buf_.data(),
                        static_cast<size_t>(n) * sizeof(int16_t));
        }
        if (frames == 0) {
            continue;
        }
        // 降混 mono 喂唯一检测器（MultiNet 喂点随移除废止）。
        detector_.Feed(mono_buf_.data(), frames);
    }
}

esp_err_t QemuWakeDevice::SetWakeWordModel(const char* model_name, bool force_reload) {
    // 非法名直接拒绝（防穿越，AC-24；下载侧另有同名门控，双保险）。
    if (model_name == nullptr || model_name[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    // 【临时验证·关断】跳过热装载（2026-11-22）：同 Init() 的临时关断——避免 WakeModelDl
    // 回退链在启动期二次触发 wakenet9l 完整加载（MC Quantized）。返回 NOT_FOUND 保持
    // 调用方「回退默认词」日志语义（不崩）。回退方式：恢复 detector_.SetModel 调用。
    return ESP_ERR_NOT_FOUND;
    // 热装载切换（承 wake F-7；force_reload 透传——单槽覆盖下载后强制重扫）：成功
    // ESP_OK（锚点「唤醒词模型切换」）；本地缺失 ⇒ ESP_ERR_NOT_FOUND（检测器已回退
    // 默认词装载，保持可用）；不崩。
    return detector_.SetModel(kModelPath, model_name, force_reload) ? ESP_OK
                                                                    : ESP_ERR_NOT_FOUND;
}

}  // namespace board_qemu
