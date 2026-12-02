#ifndef APP_STATE_DEVICE_CONTEXT_H_
#define APP_STATE_DEVICE_CONTEXT_H_

#include "main_state.h"
#include "wifi_state.h"
#include "charger_state.h"
#include "music_state.h"
#include <cstdint>

namespace framework {

// 设备全局上下文（单一状态真源，device-state-machine.md §6）。
// 框架只承载「设备此刻是什么」的设备信息；业务相关字段由应用经
// `struct app::DeviceCtx : framework::DeviceCtx`（与基类同名、分处两命名空间，REQ-35）派生追加
// （见 main/state/include/app_device_context.h）。
struct DeviceCtx {
    MainState main = MainState::kBooting;     // A 层当前主状态

    ChargerState charger = ChargerState::kChargerAbsent;  // 充电状态（两态）
    uint8_t soc = 100;                        // 电量百分比（连续量，EV_BATT 更新）

    bool bt_connected = false;                // 蓝牙已连接（独立开关，不参与仲裁）
    bool mic_muted = false;                   // 麦克风静音（属性非事件）
    bool dnd = false;                         // 勿扰模式
    bool child_lock = false;                   // 儿童锁
    bool audio_muted = false;                 // 扬声器静音

    WifiState wifi = WifiState::kWifiDown;    // W 轴真源（网络模组设备事实，REQ-24）
    MusicState music = MusicState::kMusicIdle;// 音乐叠加层当前态

    int64_t state_enter_ms = 0;               // A 层进入时间（超时）
};

}  // namespace framework

#endif  // APP_STATE_DEVICE_CONTEXT_H_
