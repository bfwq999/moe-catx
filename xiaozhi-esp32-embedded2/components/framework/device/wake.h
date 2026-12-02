#ifndef FRAMEWORK_DEVICE_WAKE_H_
#define FRAMEWORK_DEVICE_WAKE_H_

#include <cstring>

#include "device/device_base.h"
#include "event_bases.h"

namespace framework {

// 唤醒词检测设备（D11，REQ-2 / REQ-3 / REQ-18）。
//
// 职责边界：只回答「有没有检测到唤醒词」这一**硬件事实** ——
//   - 不感知设备状态、不做任何业务响应（不反馈、不上报、不改状态）；
//   - 不引主工程头、不含板型代码（本头须保持板级无关）；
// 业务语义与响应全部上提到应用层（归一在 App，响应在 XiaozhiApp::StartChat），两侧只经事件耦合。
struct WakeWordInfo {
    char word[16];   // 唤醒词标识（'\0' 结尾）；定长 char 数组以保证可平凡拷贝（总线载荷护栏）
};

class WakeDevice : public Device {
public:
    enum EventId {
        kWakeWordDetected = 0,   // 检测到唤醒词（载荷 = WakeWordInfo）
    };

    // 本设备是否具备**本地语音唤醒**能力（无麦克风 / 无模型 / 初始化失败 ⇒ false，REQ-3）。
    virtual bool IsAvailable() const { return false; }

    // 按需开启 / 关闭检测（REQ-5）；不具备能力时须为空操作且返回 ESP_OK（不报错、不崩）。
    virtual esp_err_t StartDetection() { return ESP_OK; }
    virtual esp_err_t StopDetection() { return ESP_OK; }

    // 热装载指定唤醒词模型（20261118_wakenet-switch，wake F-7 / AC-30~33）：model_name
    // 为 esp-sr WakeNet 模型名（固定槽口径下 = kWakeActiveSlotName）。语义（板级 override 口径）：
    //   本地在位 ⇒ 热装载切换（成功 ESP_OK，锚点日志随串口留证）；
    //   本地缺失 / 装载失败 ⇒ ESP_ERR_NOT_FOUND（保持当前或回退默认词，不崩）；
    //   非法模型名 ⇒ 拒绝（ESP_ERR_INVALID_ARG）。
    // force_reload=true 跳过同名幂等强制重装载（单槽覆盖设计：槽名恒定、内容可换，
    // 下载覆盖后必须重扫，见 wake_net.h 单槽口径注释）。
    // 不具备该能力的板（未实现 override）⇒ 缺省 ESP_ERR_NOT_SUPPORTED（同 StartDetection
    // 降级口径，不报错不崩）。下载/校验编排归应用侧（真源 wake api §6），本接口只装载。
    // 原 SetWakeCommand（20261116_role-prompt MultiNet 称呼命令词）随其链路废止删除。
    virtual esp_err_t SetWakeWordModel(const char* model_name,
                                       bool force_reload = false) {
        (void)model_name;
        (void)force_reload;
        return ESP_ERR_NOT_SUPPORTED;
    }

    esp_event_base_t Base() const override { return kWakeEventBase; }

protected:
    // 检测命中时由板级实现调用（只报硬件事实，业务响应由应用层承担）。
    esp_err_t EmitWakeWord(const char* word) {
        WakeWordInfo info{};
        if (word != nullptr) {
            std::strncpy(info.word, word, sizeof(info.word) - 1);
        }
        return Emit(kWakeWordDetected, info);
    }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_WAKE_H_
