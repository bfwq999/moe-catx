#ifndef FRAMEWORK_DEVICE_DEVICE_BASE_H_
#define FRAMEWORK_DEVICE_DEVICE_BASE_H_

#include <esp_err.h>
#include "event_base.h"
#include "event_bus.h"
#include "event_types.h"

namespace framework {

// 抽象设备基类（REQ-3 / REQ-15 / REQ-31）。
//
// 设备管理器（Board）向下聚合各子设备；子设备负责：初始化、监测硬件信号、
// 把原始信号翻译成**自产的事件**并投递到总线（载荷随事件走）。
//
// 事件归属纪律：
//   - 子设备的事件**只表达硬件事实**（「充电器插入」「链路断开」「姿态抖动」…，REQ-15②）；
//   - 主板 Board（D0，输入路由的归属者）除硬件事实外还承载**板级输入归一后的语义事件**
//     （唤起 / 熄屏 / 关机 / 恢复出厂 —— `Board::EventId`，REQ-31②）；应用**服务**语义
//     （OTA / 配网 / 云端会话 / 音乐 / 睡觉 …）仍不得进框架，归主工程应用事件域；
//   - 设备层**不依赖任何状态类型**——框架内不存在状态枚举 / 设备上下文 / 状态机（REQ-15①）。
class Device {
public:
    virtual ~Device() = default;

    // 初始化设备（A1 BOOTING 阶段由 Board 依次调用）。
    virtual esp_err_t Init() = 0;

    // 周期性轮询 / 中断回调入口（监测硬件状态变化）。
    virtual void Poll() = 0;

    // 收到事件时的处理（可选，默认空）。
    virtual void OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
        (void)base;
        (void)id;
        (void)payload;
    }

    // 本设备产出事件的归属 base（REQ-14③：base 由框架统一发牌，见 event_bases.h）。
    // 产事件的设备覆写为对应 base；不产事件的设备（显示 / 灯 / 相机 / 编解码 …）无需覆写。
    virtual esp_event_base_t Base() const { return nullptr; }

protected:
    // 设备检测到硬件 / 输入信号后，翻译为**自产**硬件事实事件并投递到总线（带载荷）。
    // 仅供设备自身及其子类内部调用——设备事件由设备自己产生，
    // 框架不对外暴露「让外部构造设备事件」的工厂（REQ-10）。
    //
    // 总线为**全局唯一单例**（REQ-30）：设备直接经 EventBus::Instance() 投递，
    // 不再需要装配阶段注入总线出口（原注入链路已删除，见 REQ-30）。
    template <typename T>
    esp_err_t Emit(int32_t id, const T& payload) {
        // base 未定义的设备（不产事件的 Display / Codec / Led / Camera / Lamp）不得投递。
        if (Base() == nullptr) return ESP_FAIL;
        return PostPayload(EventBus::Instance(), Base(), id, payload);  // 含 trivially_copyable 编译期护栏
    }

    // 无载荷事件的投递重载。
    esp_err_t Emit(int32_t id) {
        if (Base() == nullptr) return ESP_FAIL;
        return EventBus::Instance().Post(Base(), id, nullptr, 0);
    }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_DEVICE_BASE_H_
