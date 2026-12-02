#include "wifi_state.h"

namespace framework {

const char* ToString(WifiState s) {
    switch (s) {
        case WifiState::kWifiDown: return "WifiDown";
        case WifiState::kWifiConnecting: return "WifiConnecting";
        case WifiState::kWifiUp: return "WifiUp";
        default: return "Unknown";
    }
}

}  // namespace framework
