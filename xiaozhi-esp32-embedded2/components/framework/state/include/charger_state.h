#ifndef APP_STATE_CHARGER_STATE_H_
#define APP_STATE_CHARGER_STATE_H_

#include <cstdint>

namespace framework {

// ChargerState 充电状态机（仅两态，device-state-machine.md §2.4）。
// SOC 电量为连续量，阈值判定实时派生，不设状态。
enum class ChargerState : uint8_t {
    kChargerAbsent = 0,   // 未充电（默认）
    kChargerPresent,      // 充电中
};

const char* ToString(ChargerState s);

}  // namespace framework

#endif  // APP_STATE_CHARGER_STATE_H_
