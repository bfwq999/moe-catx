// music_signal.h — music_playback 信令解析纯逻辑（music-playback T-7/T-5，
// embedded2-api C-2 + data-model.md §1 信令字段表）。
//
// 可测性设计优先（AGENTS 单元测试规范）：本单元**零 ESP 依赖**（仅 C++ 标准库 + cJSON，
// 两者 host 均可直接编译），信令解析判定全部收敛于此，music_playback_app 只做装配与
// 事件投递、不承载解析逻辑；host 单测见 test/music_playback/test_music_playback_signal.cc。
//
// 契约口径（data-model §1，旧平铺 JSON、随既有文本通道下行）：
//   起播：{ "state": "start", "track": "<曲目呈现名>", "session_id": "..." } —— state/track 必填；
//   停止：{ "state": "stop",  "reason": "finished|interrupted|replaced|error" } —— state/reason 必填。
//   session_id 由通道层持有（信封/连接绑定），设备侧解析不重复校验（通道归属，非本单元职责）。
//
// 错误·失败语义（C-2）：字段缺失 / JSON 畸形 / state 未知 → valid=false，消费层**安全忽略**
// （记日志、不迁移、不崩溃）；stop 的 reason 超出四枚举 → 仍判 stop（reason 落 kUnknown，
// 停止恒为退出驱动，不因未知 reason 拒识——前向兼容的最小合理实现）。

#ifndef APP_MUSIC_PLAYBACK_MUSIC_SIGNAL_H_
#define APP_MUSIC_PLAYBACK_MUSIC_SIGNAL_H_

#include <cstdint>
#include <string>

#include "cJSON.h"

namespace app {

// 本组件信令类型键（C-2：组件自持，订阅键与解析键同源单点；与睡眠音乐 "music" 类型互不命中）。
constexpr char kMusicPlaybackType[] = "music_playback";

// 信令动作（start → 投递 kMusicEnter / stop → 投递 kMusicExit 的唯一驱动依据）。
enum class MusicSignalAction : int32_t {
    kNone = 0,   // 无动作（未解析或解析失败）
    kStart,      // 起播（state=start）
    kStop,       // 停止（state=stop）
};

// 停止原因四枚举（data-model §1 reason 字段，冻结取值）。
enum class MusicStopReason : int32_t {
    kNone = 0,       // 未携带（stop 缺 reason 时整体无效，不会以此值出现于 valid 产物）
    kFinished,       // finished：曲目播完
    kInterrupted,    // interrupted：打断或唤醒
    kReplaced,       // replaced：替换点歌
    kError,          // error：起播失败清理
    kUnknown,        // 越界值（前向兼容：仍按停止处理，reason 未知）
};

// 信令解析产物（纯数据，host 可测）。valid=false = 安全忽略（C-2 错误语义）。
struct MusicSignal {
    bool valid = false;                              // false：字段缺失 / 畸形 / state 未知
    MusicSignalAction action = MusicSignalAction::kNone;
    std::string track;                               // start：曲目呈现名（UTF-8 原样）
    MusicStopReason reason = MusicStopReason::kNone;  // stop：停止原因映射
};

// 停止原因字符串 → 枚举映射（data-model §1 四枚举逐字对齐；越界值 → kUnknown）。
inline MusicStopReason ParseMusicStopReason(const std::string& reason) {
    if (reason == "finished") return MusicStopReason::kFinished;
    if (reason == "interrupted") return MusicStopReason::kInterrupted;
    if (reason == "replaced") return MusicStopReason::kReplaced;
    if (reason == "error") return MusicStopReason::kError;
    return MusicStopReason::kUnknown;
}

// 解析 music_playback 下行信令（旧平铺 JSON，data-model §1）：
//   start：须含 state="start" 且 track 非空（曲目呈现名原样保留）；
//   stop ：须含 state="stop" 且 reason 字段存在（缺失即无效；取值越界 → kUnknown）；
//   其余（畸形 JSON / 缺 state / state 未知 / 空载荷）→ valid=false，安全忽略。
inline MusicSignal ParseMusicSignal(const std::string& payload) {
    MusicSignal out;
    cJSON* root = cJSON_Parse(payload.c_str());
    if (root == nullptr) {
        return out;  // 畸形 JSON：无效（安全忽略）
    }
    const cJSON* state_item = cJSON_GetObjectItemCaseSensitive(root, "state");
    if (!cJSON_IsString(state_item) || state_item->valuestring == nullptr) {
        cJSON_Delete(root);
        return out;  // 缺 state（必填）：无效
    }
    const std::string state = state_item->valuestring;
    if (state == "start") {
        const cJSON* track_item = cJSON_GetObjectItemCaseSensitive(root, "track");
        if (!cJSON_IsString(track_item) || track_item->valuestring == nullptr ||
            track_item->valuestring[0] == '\0') {
            cJSON_Delete(root);
            return out;  // 缺 track / 空串（必填）：无效
        }
        out.valid = true;
        out.action = MusicSignalAction::kStart;
        out.track = track_item->valuestring;
    } else if (state == "stop") {
        const cJSON* reason_item = cJSON_GetObjectItemCaseSensitive(root, "reason");
        if (!cJSON_IsString(reason_item) || reason_item->valuestring == nullptr) {
            cJSON_Delete(root);
            return out;  // 缺 reason（必填）：无效
        }
        out.valid = true;
        out.action = MusicSignalAction::kStop;
        out.reason = ParseMusicStopReason(reason_item->valuestring);
    } else {
        // 未知 state：无效（安全忽略，记日志职责在消费层）。
    }
    cJSON_Delete(root);
    return out;
}

}  // namespace app

#endif  // APP_MUSIC_PLAYBACK_MUSIC_SIGNAL_H_
