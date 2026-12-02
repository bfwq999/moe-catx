#include "charger_state.h"

namespace framework {

const char* ToString(ChargerState s) {
    switch (s) {
        case ChargerState::kChargerAbsent: return "ChargerAbsent";
        case ChargerState::kChargerPresent: return "ChargerPresent";
        default: return "Unknown";
    }
}

}  // namespace framework
