#include "music_state.h"

namespace framework {

const char* ToString(MusicState s) {
    switch (s) {
        case MusicState::kMusicIdle: return "MusicIdle";
        case MusicState::kMusicPlaying: return "MusicPlaying";
        case MusicState::kMusicPaused: return "MusicPaused";
        case MusicState::kMusicDucking: return "MusicDucking";
        default: return "Unknown";
    }
}

}  // namespace framework
