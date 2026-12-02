#ifndef FRAMEWORK_DEVICE_BOARD_H_
#define FRAMEWORK_DEVICE_BOARD_H_

#include "device/device_base.h"
#include "device/devices.h"
#include "device/wake.h"   // D11 唤醒检测设备抽象（GetWake() 取用点，REQ-18）
#include "event_bases.h"

namespace framework {

// kFault 事件载荷：设备级故障。
struct FaultInfo {
    int32_t code = 0;  // 错误码（板级 / 驱动自定义）
};

// kUserText 事件载荷：应用 REPL 命令 say 的「用户说话文本」（UTF-8）。
// 固定缓冲 POD（值语义，多订阅者按字节拷贝；上限 1024 字节 ≈ 中文 250+ 字，覆盖手动输入）。
// 注：当前由小智应用经 board_qemu::ReplExtension（XiaozhiRepl）直接调用 app::App::SendUserText，
//     不再经本事件中转（应用命令归位，REQ：应用命令归位）；载荷结构保留作板级事件契约。
struct UserTextInfo {
    char text[1024] = {0};
};

// kHumanAction 事件载荷：应用 REPL 命令 human 的「数字人动作指令文本」（UTF-8，如「点头」/
// 「happy」/「off」）。固定缓冲 POD（值语义，同 UserTextInfo 纪律）。
// 注：当前由数字人应用经 board_qemu::ReplExtension（DigitalHumanRepl）直接调用
//     app::App::HandleHumanCommand，不再经本事件中转（应用命令归位）；载荷结构保留作板级事件契约。
struct HumanActionInfo {
    char name[64] = {0};
};

// 主板 Board（D0，根设备 / 设备管理器根；device-state-machine.md §13）。
//
// 事件归属（REQ-31）：Board 自持输入源（真机 GPIO / 触摸中断、QEMU 控制台 REPL），
// 在**板级实现内部**完成「物理信号 → 语义事件」的归一后**直接广播语义事件** ——
// 不再有「逻辑键被按下」这一硬件事实中间层（REQ-15② 的归一口径已由 REQ-31 取代）。
//
// 边界：
//   - 板级**不感知设备状态**（REQ-15①）：归一只看「哪个键 / 哪种手势 / 哪条控制台命令」；
//   - **与状态相关的方向判定**（如熄屏态下「唤起」应亮屏而非进入 AI 聊天）归主工程状态机
//     （`AppStateMachine::NextState` 读当前主状态判定）；
//   - 应用**服务**语义（OTA / 配网 / 云端会话 / 音乐 / 睡觉 …）仍不得进框架，归主工程
//     应用事件域（`main/include/app_events.h` 的 `kAppEventBase`）。
class Board : public Device {
public:
    // 事件 id（本设备 base = kBoardEventBase，base 内从 0 起）
    enum EventId {
        kFault = 0,         // 设备级故障（载荷 = FaultInfo）
        kVoiceListening,    // 唤起聆听（通话键 / 唤醒键；原 EV_VOICE_LISTENING）
        kScreenToggle,      // 熄屏 / 亮屏切换（原 EV_SCREEN_TOGGLE）
        kPowerOff,          // 关机意图（电源键长按）
        kFactoryReset,      // 恢复出厂意图
        kSkip,              // 跳过（配网 / 绑定界面跳过，离线降级退出停留态，REQ-41③）
        kConfirm,           // 确认（配网 / 绑定界面的确认键，REQ-41③）
        kEnterProvision = 7, // 手动重配网意图（双击电源键 / 控制台 prov 命令，REQ-45②）（无载荷）
        kUserText = 8,       // 应用 REPL 命令 say：用户说话文本（载荷 = UserTextInfo，UTF-8）
        kHumanAction = 9,    // 应用 REPL 命令 human：数字人动作指令（载荷 = HumanActionInfo，UTF-8）
        kUserAbort = 10,     // 控制台 abort 命令：主动退出当前会话/应用（回到钟表，REQ-22 修复）
    };

    // 初始化：实例化并依次初始化 D1–D10 子设备；设备级外设失效 → ReportFault()。
    virtual esp_err_t Init() = 0;
    virtual void Poll() = 0;

    esp_event_base_t Base() const override { return kBoardEventBase; }

    // 板级自述（板型名）。
    virtual const char* GetBoardType() const { return "unknown"; }

    virtual TouchDevice* GetTouch() { return nullptr; }
    virtual ImuDevice* GetImu() { return nullptr; }
    virtual PmuDevice* GetPmu() { return nullptr; }
    virtual DisplayDevice* GetDisplay() { return nullptr; }
    virtual CodecDevice* GetCodec() { return nullptr; }
    virtual NetworkDevice* GetNetwork() { return nullptr; }
    virtual RtcDevice* GetRtc() { return nullptr; }
    virtual LedDevice* GetLed() { return nullptr; }
    virtual CameraDevice* GetCamera() { return nullptr; }
    virtual LampDevice* GetLamp() { return nullptr; }
    // D11 唤醒检测设备取用点（REQ-18）：未提供该能力的板返回 nullptr（默认降级）。
    virtual WakeDevice* GetWake() { return nullptr; }

    // 装配（REQ-30）：不再需要 —— 总线为全局唯一单例，设备经 Device::Emit 直接取用，
    // 故原「Board 覆写装配方法、把总线出口下发给自身与全部聚合子设备」的环节已删除。

    // 设备级故障上报（板级在 Init / Poll 检测到外设失效时调用）。
    esp_err_t ReportFault(int32_t code) { return EmitFault(code); }

protected:
    // 板级输入归一后的**语义事件**投递（REQ-31②）：仅供板级实现内部调用 ——
    // 输入源（GPIO 中断 / 按键任务 / 控制台 REPL）在板内完成「物理信号 → 语义事件」归一后
    // 经此投递；外部（上层）只能触发板级输入源，不能代为投递按键语义。
    esp_err_t EmitInput(EventId id) { return Emit(static_cast<int32_t>(id)); }

    // 带载荷的语义事件投递重载（如 kUserText 携带用户说话文本，REQ-9）：载荷须可平凡拷贝
    // （多订阅者按值拷贝，避免指针共享生命周期无主；见 event_bus.h 的 PostPayload 护栏）。
    template <typename T>
    esp_err_t EmitInput(EventId id, const T& payload) {
        static_assert(std::is_trivially_copyable<T>::value,
                      "event payload must be trivially copyable (multi-subscriber value semantics)");
        return Emit(static_cast<int32_t>(id), payload);
    }

    // 故障检测内部调用：Board 内部产设备级故障事件并投递到总线。
    esp_err_t EmitFault(int32_t code) { return Emit(kFault, FaultInfo{code}); }
};

// 工厂：创建当前板型的 Board 实例。选中板型经 FRAMEWORK_DECLARE_BOARD 提供强定义；
// device/board.cc 提供弱兜底（未选中任何板型时返回 nullptr）。
Board* CreateBoard();

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_BOARD_H_
