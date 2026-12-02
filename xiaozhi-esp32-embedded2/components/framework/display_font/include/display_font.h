// 字体资源与光栅化引擎（font-render）。
//
// 源字体：运行时从 /assets/font/font_puhui_subset.ttf 加载的中文 TTF 子集，
// 经 LVGL tiny_ttf 矢量引擎（lv_tiny_ttf_create_data / lv_tiny_ttf_set_size）光栅化。
// 一套 TTF 即可在运行时产生**任意字号**字形（替代固定 20px 点阵，省空间且可缩放）。
//
// 本头提供：UTF-8 解码、字形是否存在、前进宽度测量，以及一个**按像素格式参数化**的字形光栅化
// 模板（blit_glyph / draw_text_lvgl）。各板显示设备只需提供符合自身帧缓冲像素格式的
// blend 仿函数（把前景色按 alpha 合成进像素），即可把中文/ASCII 文本写入现有 RGB565 /
// XRGB8888 帧缓冲——"借 LVGL 字体引擎、保留现有显示管线"，不引入 esp_mmap_assets / esp_emote_gfx。
//
// 矢量字体的字形位图是 A8 格式（每像素 1 字节 alpha，0..255）；blend 仿函数接收的 a 参数为
// 0..15（见下），故读取时把 A8 值右移 4 位归一化到 0..15。

#pragma once

#include <cstdint>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// （原固定 20px 点阵字体声明已移除：矢量字体为运行时加载，见 display_font.cc）

#ifdef __cplusplus
}

// 全局矢量字体指针（C++ 链接；由 display_font.cc 定义并持有）。
// g_display_font 为主字体（拉丁，优先匹配），g_display_font_cjk 为回落字体（中文常用字子集）；
// 两者经 g_display_font->next 链式回落（见 display_font.cc 的 ChainFonts）。
extern lv_font_t* g_display_font;
extern lv_font_t* g_display_font_cjk;

// 字体度量默认兜底（字体加载前/失败时使用，与旧 20px 点阵近似）。
constexpr int kFontLineHeight = 25;  // line_height
constexpr int kFontAscent = 19;      // line_height - base_line(6)

// ── 矢量字体加载 / 缩放接口（实现见 display_font.cc，供各板调用） ──
// 从内存 TTF 映像创建矢量字体；data 须在字体生命周期内持续有效。
void DisplayFontInit(const uint8_t* data, size_t len, int base_size);
// 从 /assets 字体文件加载主字体（内部读入内存后调 DisplayFontInit）；返回是否成功。
bool DisplayFontLoadFromFile(const char* path, int base_size);
// 从 /assets 字体文件加载中文回落字体（常用字子集 TTF）并挂到主字体 next 链；返回是否成功。
bool DisplayFontLoadCJKFromFile(const char* path, int base_size);
// 运行时切换字号（一套 TTF 任意缩放，主/回落字体同步）。
void SetFontSize(int px);
// 当前字体行高 / 上升量（随字号变化，替代编译期 kFontLineHeight/kFontAscent）。
int FontLineHeight();
int FontAscent();

// 解码 UTF-8 下一码点；*i 前进到下一字符起始；到串尾返回 0。
inline uint32_t utf8_next(const char* s, int* i) {
    const unsigned char c = static_cast<unsigned char>(s[*i]);
    if (c == 0) {
        return 0;
    }
    uint32_t cp;
    int len;
    if (c < 0x80) {
        cp = c;
        len = 1;
    } else if ((c & 0xE0) == 0xC0) {
        cp = c & 0x1F;
        len = 2;
    } else if ((c & 0xF0) == 0xE0) {
        cp = c & 0x0F;
        len = 3;
    } else if ((c & 0xF8) == 0xF0) {
        cp = c & 0x07;
        len = 4;
    } else {
        // 无效首字节：跳过后重试，避免死循环。
        *i += 1;
        return utf8_next(s, i);
    }
    for (int k = 1; k < len; ++k) {
        const unsigned char cc = static_cast<unsigned char>(s[*i + k]);
        cp = (cp << 6) | (cc & 0x3F);
    }
    *i += len;
    return cp;
}

// 多字体回落：遍历全局字体数组 [主字体(拉丁), 中文回落字体]，返回首个含 cp 非占位符字形的字体；
// 无则 nullptr。本工程 LVGL 的 lv_font_t 无 next 成员，故用显式数组而非 next 链。
inline lv_font_t* resolve_font(uint32_t cp) {
    lv_font_t* fonts[] = { g_display_font, g_display_font_cjk };
    for (lv_font_t* f : fonts) {
        if (f == nullptr) {
            continue;
        }
        lv_font_glyph_dsc_t dsc;
        if (lv_font_get_glyph_dsc(f, &dsc, cp, 0) && !dsc.is_placeholder) {
            return f;
        }
    }
    return nullptr;
}

// 字体是否已含该码点的非占位符字形（链上任一字体含即视为有）。
inline bool font_has_glyph(uint32_t cp) {
    return resolve_font(cp) != nullptr;
}

// 该码点的前进宽度（像素，已乘 scale）；取链上实际承载该字形的字体度量。
//
// 注意：本工程 tiny_ttf 实现（lv_tiny_ttf.c 的 ttf_get_glyph_dsc_cb）把 adv_w / ofs_x /
// ofs_y / box_w / box_h 一律存为【像素】值（adv_w 注释即 "in [px]"），并未像标准 LVGL
// 那样转成 1/16 定点。故此处直接以像素参与计算（与 blit_glyph 对 ofs/box 的 *scale 处理一致），
// 切勿再右移 4 位，否则前进宽度会被缩小 16 倍导致所有字形横向重叠堆叠。
inline int font_adv_px(uint32_t cp, int scale) {
    lv_font_t* f = resolve_font(cp);
    if (f == nullptr) {
        return 8 * scale;
    }
    lv_font_glyph_dsc_t dsc;
    lv_font_get_glyph_dsc(f, &dsc, cp, 0);
    return static_cast<int>(dsc.adv_w) * scale;  // adv_w 已是像素，直接乘放大倍数
}

// 把单个 LVGL 矢量字形光栅化进帧缓冲（A8 位图）。
//   Pixel   : 帧缓冲像素类型（uint16_t=RGB565 / uint32_t=XRGB8888）
//   BlendFn : void(Pixel* px, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
//             a 为 0..15 的透明度（由 A8 值右移 4 位归一化），把前景 (r,g,b) 按 a 合成进 *px。
// pen_x / baseline_y 为基线原点（左上原点 + 上升量）。
template <typename Pixel, typename BlendFn>
inline void blit_glyph(uint32_t cp, int pen_x, int baseline_y, uint32_t color, int scale,
                       Pixel* fb, int w, int h, BlendFn blend) {
    lv_font_t* f = resolve_font(cp);
    if (f == nullptr) {
        return;
    }
    lv_font_glyph_dsc_t dsc;
    if (!lv_font_get_glyph_dsc(f, &dsc, cp, 0) || dsc.is_placeholder) {
        return;  // 缺字形：交由调用方兜底
    }
    const uint8_t* bmp = lv_font_get_glyph_bitmap(f, cp);
    if (bmp == nullptr) {
        return;
    }
    const int gw = dsc.box_w;
    const int gh = dsc.box_h;
    const int gx0 = pen_x + dsc.ofs_x * scale;
    // 字形盒顶相对基线：baseline - (box_h + ofs_y)（与 LVGL draw_letter 坐标公式一致）。
    const int gy0 = baseline_y - (dsc.box_h + dsc.ofs_y) * scale;
    const uint8_t fr = (color >> 16) & 0xFF;
    const uint8_t fg = (color >> 8) & 0xFF;
    const uint8_t fb_ = color & 0xFF;
    for (int row = 0; row < gh; ++row) {
        for (int col = 0; col < gw; ++col) {
            const uint8_t a = bmp[row * gw + col];  // A8：每像素 1 字节 alpha(0..255)
            if (a == 0) {
                continue;  // 透明像素：保留背景
            }
            const int px = gx0 + col * scale;
            const int py = gy0 + row * scale;
            if (px < 0 || px >= w || py < 0 || py >= h) {
                continue;
            }
            for (int dy = 0; dy < scale; ++dy) {
                const int yy = py + dy;
                if (yy < 0 || yy >= h) {
                    continue;
                }
                for (int dx = 0; dx < scale; ++dx) {
                    const int xx = px + dx;
                    if (xx < 0 || xx >= w) {
                        continue;
                    }
                    Pixel* p =
                        &fb[static_cast<size_t>(yy) * static_cast<size_t>(w) + static_cast<size_t>(xx)];
                    blend(p, fr, fg, fb_, a >> 4);  // A8(0..255) → 0..15 复用 blend
                }
            }
        }
    }
}

// 绘制整段文本（origin_x/origin_y 为文本行盒左上原点；基线 = origin_y + 上升量）。
template <typename Pixel, typename BlendFn>
inline void draw_text_lvgl(const char* text, int origin_x, int origin_y, uint32_t color, int scale,
                           Pixel* fb, int w, int h, BlendFn blend) {
    int pen_x = origin_x;
    const int baseline_y = origin_y + FontAscent() * scale;
    int i = 0;
    while (true) {
        const uint32_t cp = utf8_next(text, &i);
        if (cp == 0) {
            break;
        }
        if (font_has_glyph(cp)) {
            blit_glyph(cp, pen_x, baseline_y, color, scale, fb, w, h, blend);
            pen_x += font_adv_px(cp, scale);
        } else {
            pen_x += 8 * scale;  // 缺字形占位，保持前进
        }
    }
}

// 测量整段文本宽度（像素，已乘 scale），用于居中布局。
inline int measure_text_lvgl(const char* text, int scale) {
    int total = 0;
    int i = 0;
    while (true) {
        const uint32_t cp = utf8_next(text, &i);
        if (cp == 0) {
            break;
        }
        total += font_adv_px(cp, scale);
    }
    return total;
}

#endif  // __cplusplus
