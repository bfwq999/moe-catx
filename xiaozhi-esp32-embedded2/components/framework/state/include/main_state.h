#ifndef APP_STATE_MAIN_STATE_H_
#define APP_STATE_MAIN_STATE_H_

#include <cstdint>

namespace framework {

// A 层主状态机（device-state-machine.md §2.2），采用**两级模型**（REQ-23）：
//   一级（设备级，由本枚举定义）：kPowerOff / kBooting / kRunning / kProvisioning /
//     kScreenOff / kDeviceBindingMode / kLowPower / kFault —— 设备「当前在干什么」的粗粒度互斥态。
//   二级（运行子状态，由应用定义）：**仅在一级为 kRunning 时有效**，落于扩展区
//     [kUserStateBase, ...)，由应用以 constexpr framework::MainState 常量表达
//     （见 main/state/include/app_states.h），框架不感知其业务语义。
//
// 底层类型取 int32_t：二级状态落于 [kUserStateBase, ...) 扩展区，uint8_t 无法容纳。
enum class MainState : int32_t {
    kPowerOff = 0,         // A0 关机
    kBooting,              // A1 启动中（含网络连接）
    kRunning,              // 运行中（一级状态；其二级状态见 kUserStateBase 扩展区）
    kProvisioning,         // A2 配网模式
    kScreenOff,            // A8 熄屏待机
    kDeviceBindingMode,    // A12 绑定模式
    kLowPower,             // A13 低电量保护
    kFault,                // AF 系统异常

    // 运行中（kRunning）二级状态扩展区起点：
    // 应用以本值为基址定义二级状态（值须 >= kUserStateBase）；框架不感知其语义。
    kUserStateBase = 0x100,
};

// 是否为一级状态（设备级基态，由框架定义）。
constexpr bool IsFrameworkState(MainState s) {
    return static_cast<int32_t>(s) < static_cast<int32_t>(MainState::kUserStateBase);
}

// 是否为 kRunning 的二级状态（运行子状态，落于扩展区）。
constexpr bool IsRunningSubState(MainState s) {
    return static_cast<int32_t>(s) >= static_cast<int32_t>(MainState::kUserStateBase);
}

// 取一级状态：二级状态上溯为其一级状态 kRunning，一级状态原样返回。
// 用法：const MainState primary = PrimaryStateOf(ctx->main);
constexpr MainState PrimaryStateOf(MainState s) {
    return IsRunningSubState(s) ? MainState::kRunning : s;
}

const char* ToString(MainState s);

}  // namespace framework

#endif  // APP_STATE_MAIN_STATE_H_
