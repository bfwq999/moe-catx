// 时钟主题更新消息的字段判定（clock-theme 20261027_rebuild-clock-theme，T-6）。
//
// 服务端沿用既有通用下发通道（消息类型恒定、靠 action 区分），本组件只认自己的动作名。
// 空串视同本组件的更新动作（兼容不带 action 的下发）；比较忽略大小写；不带空格变体由
// JSON 取值侧处理，本函数只判动作名本身。
//
// 零平台依赖、host 可直编（unittest.md U-9）。

#ifndef APP_CLOCK_CLOCK_THEME_FIELD_H_
#define APP_CLOCK_CLOCK_THEME_FIELD_H_

#include <stddef.h>

namespace app {
namespace clock {

// 本组件的更新动作名（与服务端 update_clock_theme 对齐）
constexpr const char* kClockThemeAction = "update_clock_theme";

// 忽略大小写的字符串比较（只处理 ASCII 字母）
inline bool ClockThemeEqIgnoreAsciiCase(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    size_t i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        char ca = a[i];
        char cb = b[i];
        if (ca >= 'A' && ca <= 'Z') {
            ca = static_cast<char>(ca - 'A' + 'a');
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = static_cast<char>(cb - 'A' + 'a');
        }
        if (ca != cb) {
            return false;
        }
        ++i;
    }
    return a[i] == '\0' && b[i] == '\0';
}

// 是否为本组件的更新动作：仅当**显式**等于约定动作名（忽略大小写）⇒ true。
//
// 关键兼容性：既有数字人主题下发把「空 action」也判为 update（xiaozhi_action_is_update），
// 若这里同样认领空串，两条通道会同时被触发。故本组件不认空串，历史下发语义保持不变。
inline bool ClockThemeActionIsUpdate(const char* action) {
    if (action == nullptr || action[0] == '\0') {
        return false;   // 空 action 归属既有数字人通道，不抢
    }
    return ClockThemeEqIgnoreAsciiCase(action, kClockThemeAction);
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_THEME_FIELD_H_
