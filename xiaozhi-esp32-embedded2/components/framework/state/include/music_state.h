#ifndef APP_STATE_MUSIC_STATE_H_
#define APP_STATE_MUSIC_STATE_H_

#include <cstdint>

namespace framework {

// MusicState 音乐叠加层（device-state-machine.md §2.5）。
// 与 A 层自由共存（边聊天边听歌），不抢占主状态。
enum class MusicState : uint8_t {
    kMusicIdle = 0,    // M0 未播放
    kMusicPlaying,     // M1 播放中
    kMusicPaused,      // M2 暂停
    kMusicDucking,     // M3 降音中（被更高优先级抢占）
};

const char* ToString(MusicState s);

}  // namespace framework

#endif  // APP_STATE_MUSIC_STATE_H_
