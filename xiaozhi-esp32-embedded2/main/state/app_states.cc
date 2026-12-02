#include "app_states.h"

#include "main_state.h"  // framework::ToString

namespace app {

const char* ToString(framework::MainState s) {
    switch (static_cast<int32_t>(s)) {
        case static_cast<int32_t>(kIdle): return "Idle";
        case static_cast<int32_t>(kAiChatting): return "AiChatting";
        case static_cast<int32_t>(kSleepMode): return "SleepMode";
        case static_cast<int32_t>(kOtaUpgrading): return "OtaUpgrading";
        case static_cast<int32_t>(kAlarmRinging): return "AlarmRinging";
        case static_cast<int32_t>(kFactoryReset): return "FactoryReset";
        case static_cast<int32_t>(kClock): return "Clock";
        case static_cast<int32_t>(kMusicPlaying): return "MusicPlaying";
        default: return framework::ToString(s);
    }
}

}  // namespace app
