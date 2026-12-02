#ifndef APP_STATE_APP_STATES_H_
#define APP_STATE_APP_STATES_H_

#include "main_state.h"   // framework::MainState（经 REQUIRES framework 继承的 state/include）
#include <cstdint>

namespace app {

// 运行中二级状态（REQ-22② / REQ-23 / REQ-32）：
//   一级状态 = 框架定义的设备级态（framework::MainState，其中 kRunning = 运行中）；
//   二级状态 = 本文件这 7 个业务态，**仅在一级状态为 kRunning 时有效**，落于框架预留的
//   扩展区 [kUserStateBase, ...)，以 `constexpr framework::MainState` 常量表达，
//   与框架枚举成员**同一类型**，写法与枚举成员一致：可直接用于比较（ctx->main == app::kIdle）
//   与 switch case，无需在应用与框架间做转换。
//   一级状态派生：framework::PrimaryStateOf(ctx->main)（二级态上溯为 kRunning）。
constexpr framework::MainState kIdle =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 0);
constexpr framework::MainState kAiChatting =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 1);
constexpr framework::MainState kSleepMode =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 2);
constexpr framework::MainState kOtaUpgrading =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 3);
constexpr framework::MainState kAlarmRinging =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 4);
constexpr framework::MainState kFactoryReset =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 5);
// 钟表（REQ-32）：待机界面即钟表 —— 一级状态进入 kRunning 时**默认**落到此二级态
// （见 AppStateMachine::RunningEntryState()），由表盘应用（待按新实现重建）监听该态显示时间。
constexpr framework::MainState kClock =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 6);
// 音乐播放二级态（music-playback，20261111_music-wakeup / embedded2-api C-1）：运行一级态下的
// 二级业务态——点歌起播信令进入（kMusicEnter）、停止信令/断连退出（kMusicExit，落点 kClock）。
// 唤醒打断不经本态出口：WakeTargetState 运行态分支天然把本态判到 kAiChatting（零修改）。
constexpr framework::MainState kMusicPlaying =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 7);
// 番茄钟运行二级态（moecat-remind 第 5 轮 / DEC-12d）：运行一级态下的独立全屏 app 状态
//（类似 kClock）——self.pomodoro.start 下发进入（kPomodoroEnter）、stop/第 rounds 轮完成
// 退出（kPomodoroExit 恢复抢占前状态）；屏显倒计时/阶段/轮次（AC-45）。
constexpr framework::MainState kPomodoro =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kUserStateBase) + 8);

// 业务态名称（先判业务态，再回落框架基态名）；用于日志与调试。
const char* ToString(framework::MainState s);

}  // namespace app

#endif  // APP_STATE_APP_STATES_H_
