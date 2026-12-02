// 渐变文本绘制实现（20261027_rebuild-clock-theme，T-4 的绘制侧）
//
// 不用 display_font 的 draw_text_lvgl：它的混合回调只有 (r,g,b,a)、拿不到像素坐标，
// 做不到「逐像素按取样表取色」。这里直接取矢量字形的 A8 位图自行合成（AC-6 要求
// 同一字符内颜色连续无断层）。

#include "clock_text.h"

#include "clock_face.h"
#include "display_font.h"
#include "esp_log.h"

namespace app {
namespace clock {

namespace {
constexpr const char* kTag = "clock_text";
}  // namespace

void DrawTextTinted(const char* text, const TextBox& box, int origin_x, int origin_y,
                    uint16_t* fb, int w, int h) {
    if (text == nullptr || fb == nullptr || w <= 0 || h <= 0) {
        return;
    }
    if (g_display_font == nullptr) {
        return;   // 字体未就绪：静默跳过，由降级路径兜底
    }
    SetFontSize(box.size > 0 ? box.size : 32);

    int pen_x = origin_x;
    const int baseline_y = origin_y + FontAscent();
    int i = 0;
    while (true) {
        const uint32_t cp = utf8_next(text, &i);
        if (cp == 0) {
            break;
        }
        lv_font_t* f = resolve_font(cp);
        if (f == nullptr) {
            pen_x += 8;
            continue;
        }
        lv_font_glyph_dsc_t dsc;
        if (!lv_font_get_glyph_dsc(f, &dsc, cp, 0) || dsc.is_placeholder) {
            pen_x += 8;
            continue;
        }
        const uint8_t* bmp = lv_font_get_glyph_bitmap(f, cp);
        if (bmp == nullptr) {
            pen_x += 8;
            continue;
        }
        const int gx0 = pen_x + dsc.ofs_x;
        const int gy0 = baseline_y - (dsc.box_h + dsc.ofs_y);
        for (int row = 0; row < dsc.box_h; ++row) {
            const int py = gy0 + row;
            if (py < 0 || py >= h) {
                continue;
            }
            const uint8_t* arow = bmp + static_cast<size_t>(row) * dsc.box_w;
            uint16_t* dst = fb + static_cast<size_t>(py) * w;
            for (int col = 0; col < dsc.box_w; ++col) {
                const uint8_t a = arow[col];
                if (a == 0) {
                    continue;
                }
                const int px = gx0 + col;
                if (px < 0 || px >= w) {
                    continue;
                }
                uint8_t c[3] = {box.color[0], box.color[1], box.color[2]};
                TintColor(box.tint, px, py, c);   // 无取样表时保持兜底纯色
                dst[px] = Mix565Color(dst[px], c[0], c[1], c[2], a);
            }
        }
        pen_x += static_cast<int>(dsc.adv_w);
    }
}

int MeasureTextAdvance(const char* text, int size) {
    if (text == nullptr) {
        return -1;
    }
    if (g_display_font == nullptr) {
        return -1;   // 字体未就绪：宽度未知，调用方退回盒左缘落笔
    }
    SetFontSize(size > 0 ? size : 32);
    int width = 0;
    int i = 0;
    while (true) {
        const uint32_t cp = utf8_next(text, &i);
        if (cp == 0) {
            break;
        }
        lv_font_t* f = resolve_font(cp);
        lv_font_glyph_dsc_t dsc;
        if (f == nullptr || !lv_font_get_glyph_dsc(f, &dsc, cp, 0) || dsc.is_placeholder ||
            lv_font_get_glyph_bitmap(f, cp) == nullptr) {
            width += 8;   // 缺字形占位步进，与 DrawTextTinted 同口径
            continue;
        }
        width += static_cast<int>(dsc.adv_w);
    }
    return width;
}

}  // namespace clock
}  // namespace app
