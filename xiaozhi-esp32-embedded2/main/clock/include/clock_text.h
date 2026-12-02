// 钟面文本：格式口径与渐变取色（clock-theme 20261027_rebuild-clock-theme，T-4）。
//
// 口径见 spec AC-5/AC-6/AC-7 与 plan/data-model.md §2：
//   · 时间行 24 小时制「时分」，日期行「月日」；
//   · 未校时取等宽占位串（布局不得跳动）；
//   · 文本颜色取自布局的渐变取样表（4 行 × 6 列），逐像素双线性插值。
//
// 本文件只含纯逻辑（格式与取色）；字形的实际光栅化与落笔在 clock_text.cc（设备侧，
// 依赖矢量字体门面）。故本头文件零平台依赖，host 可直编断言（unittest.md U-5/U-6）。

#ifndef APP_CLOCK_CLOCK_TEXT_H_
#define APP_CLOCK_CLOCK_TEXT_H_

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace app {
namespace clock {

constexpr int kTintRows = 4;
constexpr int kTintCols = 6;

// 渐变取样区：矩形 + 4×6 个取样点（每点 RGB）
struct Tint {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
    uint8_t grid[kTintRows][kTintCols][3] = {{{0}}};
    bool has_grid = false;
};

// 一个文本行的绘制盒（设计坐标）
struct TextBox {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    int size = 64;        // 字号（像素）
    int adv = 40;         // 数字字符步进
    int adv_colon = 22;   // 冒号 / 斜杠等窄字符步进
    uint8_t color[3] = {255, 255, 255};   // 兜底纯色（取样表缺失时使用）
    Tint tint;
};

struct DayLayout {
    TextBox time;
    TextBox date;
    TextBox weekday;   // 星期文本盒（DEC-11：星期改由文本层绘制，不烤进底图）
};

// 未校时的占位串（与真实串等宽：时间/日期 5 字符，星期 2 字符）
constexpr const char* kPlaceholderTime = "--:--";
constexpr const char* kPlaceholderDate = "--/--";
constexpr const char* kPlaceholderWeekday = "--";

// 12 小时制的上下午前缀（20261126_clock-device-config：表盘制式存设备端，
// 与移动端预览 formatTimeText 同口径——「上午 3:05」/「下午 11:05」）
constexpr const char* kClockTextAm = "上午";
constexpr const char* kClockTextPm = "下午";

// 本地星期串：tm_wday（0=周日 … 6=周六）→ 「周日」…「周六」。
// 未校时返回等宽占位串（不臆造星期，AC-7）；缓冲不足返回 false。
inline bool FormatWeekday(int tm_wday, bool synced, char* out, size_t cap) {
    if (out == nullptr || cap < 7) {   // 「周三」UTF-8 6 字节 + 结束符
        return false;
    }
    if (!synced) {
        snprintf(out, cap, "%s", kPlaceholderWeekday);
        return true;
    }
    static const char* const kNames[7] = {"周日", "周一", "周二", "周三", "周四", "周五", "周六"};
    const int w = ((tm_wday % 7) + 7) % 7;
    snprintf(out, cap, "%s", kNames[w]);
    return true;
}

// 生成时间串与日期串。synced=false 时输出占位串。
// use_24h=false 时按 12 小时制输出「上午 h:mm / 下午 h:mm」（小时去前导零，
// 与移动端预览同口径；零点=12 上午，正午=12 下午）。默认 true（24 小时制），
// 兼容既有调用与 host 用例。设备侧实参来自 NVS 配置（clock_config.h）。
// 返回 false 表示输出缓冲不足（调用方按失败处理，不得截断显示）。
inline bool FormatClock(int hour, int minute, int month, int day, bool synced, char* time_out,
                        size_t time_cap, char* date_out, size_t date_cap, bool use_24h = true) {
    if (time_out == nullptr || date_out == nullptr || time_cap < 6 || date_cap < 6) {
        return false;
    }
    if (!synced) {
        snprintf(time_out, time_cap, "%s", kPlaceholderTime);
        snprintf(date_out, date_cap, "%s", kPlaceholderDate);
        return true;
    }
    if (use_24h) {
        if (snprintf(time_out, time_cap, "%02d:%02d", hour, minute) >=
            static_cast<int>(time_cap)) {
            return false;   // 截断即失败（与缓冲不足同语义，不得截断显示）
        }
    } else {
        // 12 小时制：h24 ∈ [0,11] ⇒ 上午（0 点 = 12 上午）；h24 ∈ [12,23] ⇒ 下午（12 点 = 12 下午）
        const bool is_am = hour < 12;
        const int h12 = (hour % 12 == 0) ? 12 : hour % 12;
        if (snprintf(time_out, time_cap, "%s %d:%02d", is_am ? kClockTextAm : kClockTextPm,
                     h12, minute) >= static_cast<int>(time_cap)) {
            return false;
        }
    }
    if (snprintf(date_out, date_cap, "%02d/%02d", month, day) >=
        static_cast<int>(date_cap)) {
        return false;
    }
    return true;
}

// 在取样表上双线性取色（像素坐标落在取样区内；越界钳到边界）。
// 取样表缺失（has_grid=false）返回 nullptr，由调用方退回兜底纯色。
inline void TintColor(const Tint& tint, int px, int py, uint8_t out[3]) {
    if (!tint.has_grid) {
        return;
    }
    const int span_x = tint.x1 - tint.x0;
    const int span_y = tint.y1 - tint.y0;
    float fx = 0.0f;
    float fy = 0.0f;
    if (span_x > 0) {
        fx = static_cast<float>(px - tint.x0) / static_cast<float>(span_x);
    }
    if (span_y > 0) {
        fy = static_cast<float>(py - tint.y0) / static_cast<float>(span_y);
    }
    if (fx < 0.0f) fx = 0.0f;
    if (fx > 1.0f) fx = 1.0f;
    if (fy < 0.0f) fy = 0.0f;
    if (fy > 1.0f) fy = 1.0f;

    const float cx = fx * static_cast<float>(kTintCols - 1);
    const float cy = fy * static_cast<float>(kTintRows - 1);
    int i0 = static_cast<int>(cx);
    int j0 = static_cast<int>(cy);
    if (i0 > kTintCols - 2) i0 = kTintCols - 2;
    if (j0 > kTintRows - 2) j0 = kTintRows - 2;
    const float tx = cx - static_cast<float>(i0);
    const float ty = cy - static_cast<float>(j0);

    for (int c = 0; c < 3; ++c) {
        const float v00 = tint.grid[j0][i0][c];
        const float v10 = tint.grid[j0][i0 + 1][c];
        const float v01 = tint.grid[j0 + 1][i0][c];
        const float v11 = tint.grid[j0 + 1][i0 + 1][c];
        const float top = v00 + (v10 - v00) * tx;
        const float bot = v01 + (v11 - v01) * tx;
        float v = top + (bot - top) * ty;
        if (v < 0.0f) v = 0.0f;
        if (v > 255.0f) v = 255.0f;
        out[c] = static_cast<uint8_t>(v + 0.5f);
    }
}

// 把一行文本按布局绘制到 RGB565 画布：逐像素按取样表取色（字符内即有渐变）。
// 实现在 clock_text.cc（依赖矢量字体门面，仅设备侧编译）；本声明不引入任何依赖。
// 字体未就绪时静默跳过（不崩溃，由降级路径兜底）。
void DrawTextTinted(const char* text, const TextBox& box, int origin_x, int origin_y,
                    uint16_t* fb, int w, int h);

// 盒内居中落笔原语（纯函数，host 可测）：按实测文本宽 text_w 在设计盒
// [box_x, box_x + box_w) 内居中取落笔 x。主题布局的时间盒是「整条时间带的声明」
// （盒中心 ≈ 画布中心），而矢量字体的实排宽与旧位图口径（adv/adv_colon）不一致，
// 若按盒左缘落笔会整体偏移（用户实测「13:28」左偏 ~30px）——故时间行须按实测宽
// 居中。文本宽未知（text_w < 0，如字体未就绪）时退回盒左缘 box_x。
inline int CenteredOriginX(int box_x, int box_w, int text_w) {
    if (text_w < 0 || box_w <= 0) {
        return box_x;
    }
    int x = box_x + (box_w - text_w) / 2;
    if (x < 0) {
        x = 0;
    }
    return x;
}

// 按给定字号实测一行文本的总步进宽（逐字形 adv_w 累加，与 DrawTextTinted 同口径）。
// 实现在 clock_text.cc（依赖矢量字体门面，仅设备侧编译）；字体未就绪返回 -1
// （调用方据此退回盒左缘落笔，不臆测宽度）。
int MeasureTextAdvance(const char* text, int size);

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_TEXT_H_
