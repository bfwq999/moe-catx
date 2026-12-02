// 星期映射与视口偏移（clock-theme 20261027_rebuild-clock-theme，T-3）。
//
// 口径见 plan/data-model.md §2 与 plan/plan.md §1.4：
//   · 底板下标 0 = 周一 … 6 = 周日；未校时一律取默认底板（周一）；
//   · 底图按 360 基准导出，面板不等于基准时**只做居中平移、不做缩放**。
//
// 零平台依赖，host 可直接编译断言（unittest.md U-4/U-12）。

#ifndef APP_CLOCK_CLOCK_VIEWPORT_H_
#define APP_CLOCK_CLOCK_VIEWPORT_H_

#include <stdint.h>

namespace app {
namespace clock {

constexpr int kDefaultDesignSize = 360;
// 时间可信门槛：低于该秒数的系统时间视为尚未校时（1970 前后）。
constexpr int64_t kMinValidTime = 100000;

// 本地星期 → 底板下标。tm_wday：0=周日 … 6=周六 ⇒ 映射为 0=周一 … 6=周日。
inline int DayIndexFromWday(int tm_wday) {
    const int w = ((tm_wday % 7) + 7) % 7;
    return (w + 6) % 7;
}

// 是否已校时（低于门槛即未校时）
inline bool TimeSynced(int64_t now_sec) {
    return now_sec >= kMinValidTime;
}

// 取当日底板下标：未校时取 0（默认底板，AC-3）
inline int DayIndex(int tm_wday, int64_t now_sec) {
    if (!TimeSynced(now_sec)) {
        return 0;
    }
    return DayIndexFromWday(tm_wday);
}

// 居中偏移：面板边长 >= 设计基准时取 (panel - design) / 2；面板更小则裁切居中（返回负值，
// 由调用方按负值做源坐标平移）。缩放恒为 1（不拉伸，AC-1）。
inline int ViewportOffset(int panel, int design) {
    if (design <= 0) {
        return 0;
    }
    return (panel - design) / 2;
}

// 视口边长：面板小于基准时只取基准的一部分（居中裁切），否则取基准全长。
inline int ViewportSpan(int panel, int design) {
    if (design <= 0 || panel <= 0) {
        return 0;
    }
    return (panel < design) ? panel : design;
}

// ── 圆形有效区（AC-19 / D-CHA-01）─────────────────────────────────────────
// 表盘为圆形面板：设计基准内接圆即圆形有效区，圆心对齐面板中心、内容应填满该内接圆；
// 圆外（四角）由物理圆屏裁切（或面板 letterbox 留边，圆外不可见）。
// 360×360 基准下内接圆 = 中心 (180,180)、半径 180。
struct CircleEffective {
    int cx = 0;  // 圆心 x（设计坐标）
    int cy = 0;  // 圆心 y（设计坐标）
    int r = 0;   // 半径（有效显示半径，内容不得溢出此圆）
};

// 由设计基准求内接圆（圆心对齐面板中心、半径=基准半边长）
inline CircleEffective CircleEffectiveOf(int design) {
    if (design <= 0) {
        return CircleEffective{};
    }
    return CircleEffective{design / 2, design / 2, design / 2};
}

// 圆形有效区居中偏移：使设计内接圆圆心对齐面板中心。
// 圆与方形同中心、同基准，故与方形 ViewportOffset 等价（此处语义化为圆居中）。
inline int CircleCenterOffset(int panel, int design) {
    return ViewportOffset(panel, design);
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_VIEWPORT_H_
