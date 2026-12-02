// 钟面合成内核（clock-theme 20261027_rebuild-clock-theme，T-5）。
//
// 移植参考实现（moe-catx-20261019/猫咪星期表盘-ESP32S3）的三类动态：发光、眨眼、热气；
// 与参考一致全部走整数/单精度运算，结果对同一时刻是确定的（unittest.md U-7/U-8 据此断言）。
//
// 纪律：
//   · 每帧必须从底图快照重画（禁止在上一帧结果上累加，否则发光会无限叠加）；
//   · 绘制顺序固定：背景 → 发光 → 热气 → 眨眼 → 文本（文本永远在最上层且不被染色）；
//   · 无动态描述时两帧结果必须完全一致（AC-10）。
//
// 零平台依赖（只依赖 <cmath>），字体叠加经回调注入，host 可直编。

#ifndef APP_CLOCK_CLOCK_FACE_H_
#define APP_CLOCK_CLOCK_FACE_H_

#include <stdint.h>
#include <string.h>
#include <cmath>

namespace app {
namespace clock {

// ── 基础像素工具（RGB565 小端）─────────────────────────────────────────────
inline uint16_t Rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// 按 alpha 把纯色混到已有像素上（逐通道混合，与参考 mix565 同口径）
inline uint16_t Mix565Color(uint16_t px, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) {
        return px;
    }
    const uint32_t pr = (px >> 11) & 0x1Fu;
    const uint32_t pg = (px >> 5) & 0x3Fu;
    const uint32_t pb = px & 0x1Fu;
    const uint32_t tr = r >> 3;
    const uint32_t tg = g >> 2;
    const uint32_t tb = b >> 3;
    const uint32_t ia = 255u - a;
    const uint32_t nr = (pr * ia + tr * a + 127u) / 255u;
    const uint32_t ng = (pg * ia + tg * a + 127u) / 255u;
    const uint32_t nb = (pb * ia + tb * a + 127u) / 255u;
    return static_cast<uint16_t>(((nr & 0x1Fu) << 11) | ((ng & 0x3Fu) << 5) | (nb & 0x1Fu));
}

// 按 alpha 把另一个 RGB565 像素混上来
inline uint16_t Mix565Pixel(uint16_t dst, uint16_t src, uint8_t a) {
    if (a == 0) {
        return dst;
    }
    const uint32_t dr = (dst >> 11) & 0x1Fu;
    const uint32_t dg = (dst >> 5) & 0x3Fu;
    const uint32_t db = dst & 0x1Fu;
    const uint32_t sr = (src >> 11) & 0x1Fu;
    const uint32_t sg = (src >> 5) & 0x3Fu;
    const uint32_t sb = src & 0x1Fu;
    const uint32_t ia = 255u - a;
    const uint32_t nr = (dr * ia + sr * a + 127u) / 255u;
    const uint32_t ng = (dg * ia + sg * a + 127u) / 255u;
    const uint32_t nb = (db * ia + sb * a + 127u) / 255u;
    return static_cast<uint16_t>(((nr & 0x1Fu) << 11) | ((ng & 0x3Fu) << 5) | (nb & 0x1Fu));
}

// ── 数据结构 ─────────────────────────────────────────────────────────────
struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool empty() const { return w <= 0 || h <= 0; }
};

inline Rect UnionRect(const Rect& a, const Rect& b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    const int x0 = a.x < b.x ? a.x : b.x;
    const int y0 = a.y < b.y ? a.y : b.y;
    const int x1 = (a.x + a.w) > (b.x + b.w) ? (a.x + a.w) : (b.x + b.w);
    const int y1 = (a.y + a.h) > (b.y + b.h) ? (a.y + a.h) : (b.y + b.h);
    Rect r;
    r.x = x0;
    r.y = y0;
    r.w = x1 - x0;
    r.h = y1 - y0;
    return r;
}

// 发光层：区域 + 每像素遮罩（高 4 位元素强度、低 4 位外圈柔光）+ 颜色与呼吸参数
struct Glow {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    uint8_t r = 255;
    uint8_t g = 255;
    uint8_t b = 255;
    float period = 3.0f;
    float phase = 0.0f;
    float lo = 0.35f;
    float hi = 0.95f;
    const uint8_t* eh = nullptr;   // w*h 字节
};

// 带 alpha 的补丁（眨眼眼睑、热气纹理共用）
struct Patch {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    const uint16_t* rgb = nullptr;   // w*h，RGB565 小端
    const uint8_t* alpha = nullptr;  // w*h
};

struct DayAnim {
    const Glow* glows = nullptr;
    int glow_count = 0;
    Patch eyes;
    bool has_eyes = false;
    bool eye_open = false;    // true = 常态睁眼、周期性短暂闭合；false = 常态闭合、周期性短暂睁开
    float eye_period = 3.9f;
    Patch steam;
    bool has_steam = false;
};

// ── 绘制原语 ─────────────────────────────────────────────────────────────

// 背景快照拷入画布（每帧起点，保证不累加）
inline void CopyBackground(uint16_t* fb, const uint16_t* bg, int pixels) {
    if (fb == nullptr || bg == nullptr || pixels <= 0) {
        return;
    }
    memcpy(fb, bg, static_cast<size_t>(pixels) * sizeof(uint16_t));
}

// ── 圆形有效区（AC-19 / embedded2-api.md §0.2）───────────────────────────
// 合成阶段圆形裁切：有效区（内切圆，圆心 (W/2,H/2)、半径 W/2）之外不保留任何绘制内容，
// 统一写画布圆外底色 kRoundBackdrop565（RGB(0x28,0x18,0x10) 的 RGB565，与 board_qemu /
// board_waveshare 面板清屏色 0xFF281810 一致；board_moe 圆屏圆外物理不可见，取值不影响
// 可见画面）。底图四角并非清屏色（CONVERGE 轮实测整屏非背景 100%），故圆外必须在合成
// 阶段显式写底色，QEMU 捕获通道才能断言「有效区外像素与背景一致」（IP-7 断言③）。
inline constexpr uint16_t kRoundBackdrop565 = static_cast<uint16_t>(
    ((0x28 >> 3) << 11) | ((0x18 >> 2) << 5) | (0x10 >> 3));

// 圆外写底色：只写内切圆之外的像素（四角），圆内不动。整行在圆外时整行快写。
inline void MaskOutsideCircle(uint16_t* fb, int W, int H) {
    if (fb == nullptr || W <= 0 || H <= 0) {
        return;
    }
    const int cx = W / 2;
    const int cy = H / 2;
    const long r2 = static_cast<long>(W / 2) * (W / 2);
    for (int y = 0; y < H; ++y) {
        const long dy = y - cy;
        const long dy2 = dy * dy;
        uint16_t* row = fb + static_cast<size_t>(y) * W;
        if (dy2 >= r2) {
            for (int x = 0; x < W; ++x) {
                row[x] = kRoundBackdrop565;
            }
            continue;
        }
        const long span =
            static_cast<long>(std::sqrt(static_cast<double>(r2 - dy2)));
        const int x0 = cx - span;
        const int x1 = cx + span;
        for (int x = 0; x < W; ++x) {
            if (x < x0 || x > x1) {
                row[x] = kRoundBackdrop565;
            }
        }
    }
}

inline const float kPi = 3.14159265f;

// 发光：元素内部提亮、不向外发光（外圈柔光由遮罩低 4 位给出，强度较弱）
// 与参考 tint() 同式：a = e/15*p*255，b = h/15*p*255，v = a*b/255。
inline Rect DrawGlow(uint16_t* fb, int W, int H, const Glow& gl, float t) {
    Rect out;
    if (fb == nullptr || gl.eh == nullptr || gl.w <= 0 || gl.h <= 0) {
        return out;
    }
    const float p = gl.lo + (gl.hi - gl.lo) *
                                (0.5f + 0.5f * sinf(t * 2.0f * kPi / gl.period + gl.phase));
    for (int yy = 0; yy < gl.h; ++yy) {
        const int dy = gl.y + yy;
        if (dy < 0 || dy >= H) {
            continue;
        }
        const uint8_t* row = gl.eh + static_cast<size_t>(yy) * gl.w;
        uint16_t* dst = fb + static_cast<size_t>(dy) * W;
        for (int xx = 0; xx < gl.w; ++xx) {
            const int dx = gl.x + xx;
            if (dx < 0 || dx >= W) {
                continue;
            }
            const uint8_t m = row[xx];
            const uint8_t e = static_cast<uint8_t>(m >> 4);
            const uint8_t h = static_cast<uint8_t>(m & 0x0Fu);
            if (e == 0 || h == 0) {
                continue;   // 二者任一为 0 即无贡献（元素外或不发光区）
            }
            const float a = (static_cast<float>(e) / 15.0f) * p * 255.0f;
            const float bb = (static_cast<float>(h) / 15.0f) * p * 255.0f;
            int v = static_cast<int>(a * bb / 255.0f + 0.5f);
            if (v <= 0) {
                continue;
            }
            if (v > 255) {
                v = 255;
            }
            dst[dx] = Mix565Color(dst[dx], gl.r, gl.g, gl.b, static_cast<uint8_t>(v));
        }
    }
    out.x = gl.x;
    out.y = gl.y;
    out.w = gl.w;
    out.h = gl.h;
    return out;
}

// 按给定整体强度绘制补丁
inline Rect DrawPatch(uint16_t* fb, int W, int H, const Patch& p, uint8_t global_alpha) {
    Rect out;
    if (fb == nullptr || p.rgb == nullptr || p.alpha == nullptr || global_alpha == 0) {
        return out;
    }
    for (int yy = 0; yy < p.h; ++yy) {
        const int dy = p.y + yy;
        if (dy < 0 || dy >= H) {
            continue;
        }
        const uint8_t* arow = p.alpha + static_cast<size_t>(yy) * p.w;
        const uint16_t* rrow = p.rgb + static_cast<size_t>(yy) * p.w;
        uint16_t* dst = fb + static_cast<size_t>(dy) * W;
        for (int xx = 0; xx < p.w; ++xx) {
            const int dx = p.x + xx;
            if (dx < 0 || dx >= W) {
                continue;
            }
            const int a = (static_cast<int>(arow[xx]) * static_cast<int>(global_alpha)) / 255;
            if (a <= 0) {
                continue;
            }
            dst[dx] = Mix565Pixel(dst[dx], rrow[xx], static_cast<uint8_t>(a));
        }
    }
    out.x = p.x;
    out.y = p.y;
    out.w = p.w;
    out.h = p.h;
    return out;
}

// 眨眼：只取周期内的短窗口（0.09），与参考同口径。
//   open  = 常态睁眼、周期初短暂闭合（强度由 255 衰减到 0）；
//   非 open = 常态闭合、周期内短暂睁开（强度由 0 升到 255）。
inline uint8_t EyeAlpha(const DayAnim& anim, float t) {
    if (!anim.has_eyes || anim.eye_period <= 0.0f) {
        return 0;
    }
    float ph = anim.eye_open ? std::fmod(t / anim.eye_period, 1.0f)
                             : std::fmod(t / anim.eye_period + 0.81f, 1.0f);
    if (ph < 0.0f) {
        ph += 1.0f;
    }
    const float t2 = ph / 0.09f;
    if (t2 >= 1.0f) {
        return 0;
    }
    const float a = anim.eye_open ? (255.0f * (1.0f - t2)) : (255.0f * t2);
    if (a <= 0.0f) {
        return 0;
    }
    return static_cast<uint8_t>(a > 255.0f ? 255.0f : a);
}

// 热气：纹理自下向上滚动并左右飘散（参考 wf_steam 同式），副本数 6。
inline Rect DrawSteam(uint16_t* fb, int W, int H, const Patch& p, float t) {
    Rect out;
    if (fb == nullptr || p.rgb == nullptr || p.alpha == nullptr) {
        return out;
    }
    constexpr int kN = 6;
    constexpr float kXf[kN] = {-0.6f, -0.2f, 0.0f, 0.2f, 0.6f, 1.0f};
    for (int i = 0; i < kN; ++i) {
        const float ph = t / 3.0f + static_cast<float>(i) * 0.7f;
        const float s = ph - std::floor(ph);
        const int yy = p.y - static_cast<int>(s * static_cast<float>(p.h) * 0.95f);
        const float a = 255.0f * std::sin(s * kPi) * 0.30f;
        if (a <= 0.0f) {
            continue;
        }
        const int xoff = static_cast<int>(kXf[i] * 26.0f * s);
        const uint8_t ga = static_cast<uint8_t>(a > 255.0f ? 255.0f : a);
        Patch q = p;
        q.y = yy;
        q.x = p.x + xoff;
        out = UnionRect(out, DrawPatch(fb, W, H, q, ga));
    }
    return out;
}

// ── 整帧合成 ─────────────────────────────────────────────────────────────
//
// draw_text 由调用方注入（设备侧接矢量字体；测试侧接确定性桩），保证本内核零字体依赖。
// text_rect 为文本实际占用区域，用于并进脏区。
inline Rect ComposeFrame(uint16_t* fb, const uint16_t* bg, int W, int H, const DayAnim& anim,
                         float t, Rect text_rect, void* text_ctx,
                         void (*draw_text)(void*, uint16_t*, int, int)) {
    Rect dirty;
    if (fb == nullptr || bg == nullptr || W <= 0 || H <= 0) {
        return dirty;
    }
    CopyBackground(fb, bg, W * H);
    if (anim.glows != nullptr) {
        for (int i = 0; i < anim.glow_count; ++i) {
            dirty = UnionRect(dirty, DrawGlow(fb, W, H, anim.glows[i], t));
        }
    }
    if (anim.has_steam) {
        dirty = UnionRect(dirty, DrawSteam(fb, W, H, anim.steam, t));
    }
    if (anim.has_eyes) {
        const uint8_t ea = EyeAlpha(anim, t);
        if (ea > 0) {
            dirty = UnionRect(dirty, DrawPatch(fb, W, H, anim.eyes, ea));
        }
    }
    if (draw_text != nullptr) {
        draw_text(text_ctx, fb, W, H);
        dirty = UnionRect(dirty, text_rect);
    }
    // 圆形有效区（AC-19）：合成阶段末尾统一圆外写底色——文本/动态层即使越界也不会残留
    // 到圆外（安全半径外的兜底），面板圆外像素与各板清屏色保持一致。
    MaskOutsideCircle(fb, W, H);
    // 脏区钳到画布内
    if (!dirty.empty()) {
        if (dirty.x < 0) {
            dirty.w += dirty.x;
            dirty.x = 0;
        }
        if (dirty.y < 0) {
            dirty.h += dirty.y;
            dirty.y = 0;
        }
        if (dirty.x + dirty.w > W) {
            dirty.w = W - dirty.x;
        }
        if (dirty.y + dirty.h > H) {
            dirty.h = H - dirty.y;
        }
    }
    return dirty;
}

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_FACE_H_
