#include "app_events.h"

// 应用事件 base 的**唯一定义处**：esp_event_base_t 按指针比较，须为全局唯一常量。
// 具体应用事件 id 随对应服务（OTA / 配网 / 绑定 / 云端会话 / 音乐 / 睡觉 …）落地时在
// app_events.h 追加（REQ-31④：输入语义事件已归设备域 `framework::Board::EventId`，不在此处）。
ESP_EVENT_DEFINE_BASE(kAppEventBase);

// 应用事件名（REQ-41①）：框架 `EventName()` 不认识应用域 id（框架不引应用头），
// 这里提供应用侧自己的名字映射，供日志打印（不改变任何运行时行为）。
const char* ToString(AppEventId id) {
    switch (id) {
        // 配网出口事件已迁至框架级服务域（framework::kProvisionEventBase，REQ-47）：
        // 其名字映射见 framework::EventName / framework::ToString(ProvisionEventId)。
        case AppEventId::kBindOk:        return "kAppEventBase::kBindOk";
        case AppEventId::kCloudUp:       return "kAppEventBase::kCloudUp";
        case AppEventId::kCloudDown:     return "kAppEventBase::kCloudDown";
        case AppEventId::kCloudConnecting: return "kAppEventBase::kCloudConnecting";
        case AppEventId::kWakeFailed:    return "kAppEventBase::kWakeFailed";
        case AppEventId::kXiaozhiIdleTimeout: return "kAppEventBase::kXiaozhiIdleTimeout";
        case AppEventId::kBindStateSynced: return "kAppEventBase::kBindStateSynced";
        // 睡眠（sleep，20261021_sleep-mode）：进入 / 退出睡眠态的服务语义事件。
        case AppEventId::kSleepEnter:    return "kAppEventBase::kSleepEnter";
        case AppEventId::kSleepExit:     return "kAppEventBase::kSleepExit";
        case AppEventId::kEnterClock:    return "kAppEventBase::kEnterClock";
        case AppEventId::kDigitalHumanReleased: return "kAppEventBase::kDigitalHumanReleased";
        case AppEventId::kDigitalHumanPreload:  return "kAppEventBase::kDigitalHumanPreload";
        // 音乐播放（music-playback，20261111_music-wakeup）：进入 / 退出音乐播放态的服务语义事件。
        case AppEventId::kMusicEnter:    return "kAppEventBase::kMusicEnter";
        case AppEventId::kMusicExit:     return "kAppEventBase::kMusicExit";
        // 闹钟响铃（moecat-remind F-7）：进入 / 退出闹钟响铃态的服务语义事件。
        case AppEventId::kAlarmEnter:    return "kAppEventBase::kAlarmEnter";
        case AppEventId::kAlarmExit:     return "kAppEventBase::kAlarmExit";
        default:                         return "kAppEventBase::Unknown";
    }
}


