// rig_render.c — 部件树合成（design §18.6）。
//
// 流程：求 PartState → 世界矩阵（沿父链递归，与声明序无关）→ 遮罩离屏图层先画被裁剪部件
//      → 按 z 合成到主画布 → 遮罩处按其形状裁剪后贴上。
// 绘制原语只有三个：blit_affine（通用仿射，可指定源横向区间）、mask_composite（形状裁剪+羽化）、
// 以及沿用 blit_affine 的逐列 follow 绘制。
//
// 不含 ESP 头：host 测试可直接对一块内存画布逐像素断言。

#include "rig_render.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#define RIG_PI 3.14159265358979323846

typedef struct {
    double tx, ty, rot, sx, sy, alpha;
    int frame;          // frames 部件：当前帧下标，-1 = 默认
    float* top;         // 遮罩插值结果（指向 scratch 预分配）
    float* bot;
    bool shape_valid;
} PartState;

struct RigScratch {
    int part_count;
    PartState* states;
    double* world;      // 每部件 6 double：[a,b,c,d,e,f]
    char* world_done;   // 世界矩阵是否已计算
    double* alpha_acc;
    int* order;
    RigMaskRect* mask_rect;
    float* mask_top;    // 每遮罩部件一份 columns.n 长的上/下沿
    float* mask_bot;
    size_t* mask_off;   // 各遮罩图层在 mask_pixels 内的偏移
    uint8_t* mask_pixels;
    int mask_cols_total;  // mask_top/bot 缓冲总列数（含 total_cols==0 兜底 1）
    size_t total_bytes;
    // ── 增量脏矩形渲染（design §19.5）：持久 888 累积缓冲 + 相邻帧脏区快照 ──
    uint8_t* acc;         // 持久累积缓冲（跨帧复用，省每帧 alloc+memset 整幅）
    int acc_w, acc_h;     // acc 尺寸（随 dst 懒分配；尺寸变则重分配并退化为整帧）
    double* prev_world;   // 上一帧各部件世界矩阵（n×6）
    double* prev_alpha;   // 上一帧各部件累计透明度（n）
    int* prev_frame;      // 上一帧各部件 frame 下标（n；frames 部件切帧亦判脏）
    int* prev_aabb;       // 上一帧各部件屏幕包围盒（n×4，dst 坐标）
    char* prev_valid;     // 上一帧快照是否有效（n）
    float* prev_top;      // 上一帧遮罩 shape 上沿（布局同 mask_top）
    float* prev_bot;      // 上一帧遮罩 shape 下沿（布局同 mask_bot）
    int have_prev;        // 是否已有上一帧（首帧 0 → 走整帧）
};

static double eval_curve(const RigBindingDef* b, double x) {
    const int n = b->curve_count;
    if (n == 0) return 0;
    if (x <= b->curve[0].x) return b->curve[0].y;
    if (x >= b->curve[n - 1].x) return b->curve[n - 1].y;
    for (int i = 0; i < n - 1; ++i) {
        if (x <= b->curve[i + 1].x) {
            const double span = b->curve[i + 1].x - b->curve[i].x;
            if (span <= 0) return b->curve[i + 1].y;
            const double k = (x - b->curve[i].x) / span;
            return b->curve[i].y + k * (b->curve[i + 1].y - b->curve[i].y);
        }
    }
    return b->curve[n - 1].y;
}

// ─────────────────────────── scratch ───────────────────────────
RigScratch* rig_scratch_new(const RigTheme* t) {
    if (!t || t->part_count <= 0) return NULL;
    const int n = t->part_count;
    RigScratch* s = (RigScratch*)rig_alloc(sizeof(RigScratch));
    if (!s) return NULL;
    memset(s, 0, sizeof(*s));
    s->part_count = n;
    // 形状插值缓冲的总长度 = 各遮罩部件的列数之和
    size_t total_cols = 0;
    for (int i = 0; i < n; ++i)
        if (t->parts[i].kind == RIG_PART_MASK) total_cols += (size_t)t->parts[i].columns.n;
    if (total_cols == 0) total_cols = 1;

    s->states = (PartState*)rig_alloc(sizeof(PartState) * n);
    s->world = (double*)rig_alloc(sizeof(double) * 6 * n);
    s->world_done = (char*)rig_alloc(n);
    s->alpha_acc = (double*)rig_alloc(sizeof(double) * n);
    s->order = (int*)rig_alloc(sizeof(int) * n);
    s->mask_rect = (RigMaskRect*)rig_alloc(sizeof(RigMaskRect) * n);
    s->mask_top = (float*)rig_alloc(sizeof(float) * total_cols);
    s->mask_bot = (float*)rig_alloc(sizeof(float) * total_cols);
    s->mask_off = (size_t*)rig_alloc(sizeof(size_t) * n);
    s->prev_world = (double*)rig_alloc(sizeof(double) * 6 * n);
    s->prev_alpha = (double*)rig_alloc(sizeof(double) * n);
    s->prev_frame = (int*)rig_alloc(sizeof(int) * n);
    s->prev_aabb = (int*)rig_alloc(sizeof(int) * 4 * n);
    s->prev_valid = (char*)rig_alloc(n);
    s->prev_top = (float*)rig_alloc(sizeof(float) * total_cols);
    s->prev_bot = (float*)rig_alloc(sizeof(float) * total_cols);
    if (!s->states || !s->world || !s->world_done || !s->alpha_acc || !s->order ||
        !s->mask_rect || !s->mask_top || !s->mask_bot || !s->mask_off ||
        !s->prev_world || !s->prev_alpha || !s->prev_frame || !s->prev_aabb ||
        !s->prev_valid || !s->prev_top || !s->prev_bot) {
        rig_scratch_free(s);
        return NULL;
    }
    memset(s->states, 0, sizeof(PartState) * n);
    memset(s->mask_rect, 0, sizeof(RigMaskRect) * n);
    memset(s->mask_off, 0, sizeof(size_t) * n);

    // 遮罩：形状包围盒（逻辑坐标）+ 形状插值缓冲 + 图层偏移
    size_t total = 0;
    size_t top_off = 0;
    for (int i = 0; i < n; ++i) {
        const RigPartDef* p = &t->parts[i];
        s->mask_off[i] = total;
        if (p->kind != RIG_PART_MASK) continue;
        float top = 1e30f, bot = -1e30f;
        for (int sh = 0; sh < p->shape_count; ++sh)
            for (int c = 0; c < p->columns.n; ++c) {
                if (p->shapes[sh].top[c] < top) top = p->shapes[sh].top[c];
                if (p->shapes[sh].bot[c] > bot) bot = p->shapes[sh].bot[c];
            }
        const double x0 = p->columns.x0 - 2;
        const double x1 = p->columns.x0 + p->columns.step * (p->columns.n - 1) + 2;
        const int w = (int)(x1 - x0) + 2;
        const int h = (int)(bot - top) + 4;
        s->mask_rect[i].x0 = (int)x0;
        s->mask_rect[i].y0 = (int)(top - 2);
        s->mask_rect[i].w = w > 1 ? w : 1;
        s->mask_rect[i].h = h > 1 ? h : 1;
        s->mask_rect[i].stride = s->mask_rect[i].w * 4;
        // 形状插值缓冲：各遮罩部件按 columns.n 连续排布
        s->states[i].top = s->mask_top + top_off;
        s->states[i].bot = s->mask_bot + top_off;
        top_off += (size_t)p->columns.n;
        total += (size_t)s->mask_rect[i].stride * s->mask_rect[i].h;
    }
    if (total > 0) {
        s->mask_pixels = (uint8_t*)rig_alloc(total);
        if (!s->mask_pixels) { rig_scratch_free(s); return NULL; }
    }
    s->mask_cols_total = (int)total_cols;
    s->total_bytes = total;
    return s;
}

void rig_scratch_free(RigScratch* s) {
    if (!s) return;
    rig_free(s->states); rig_free(s->world); rig_free(s->world_done);
    rig_free(s->alpha_acc); rig_free(s->order); rig_free(s->mask_rect);
    rig_free(s->mask_top); rig_free(s->mask_bot); rig_free(s->mask_off);
    rig_free(s->mask_pixels);
    rig_free(s->acc);
    rig_free(s->prev_world); rig_free(s->prev_alpha); rig_free(s->prev_frame);
    rig_free(s->prev_aabb); rig_free(s->prev_valid);
    rig_free(s->prev_top); rig_free(s->prev_bot);
    rig_free(s);
}

size_t rig_scratch_bytes(const RigScratch* s) { return s ? s->total_bytes : 0; }

// ─────────────────────────── 矩阵 ───────────────────────────
// m = [a,b,c,d,e,f] 表示 x' = a·x + c·y + e；y' = b·x + d·y + f
static void mat_identity(double* m) {
    m[0] = 1; m[1] = 0; m[2] = 0; m[3] = 1; m[4] = 0; m[5] = 0;
}

/** m = m ∘ n（先 n 后 m）。 */
static void mat_mul(double* m, const double* n) {
    const double a = m[0] * n[0] + m[2] * n[1];
    const double b = m[1] * n[0] + m[3] * n[1];
    const double c = m[0] * n[2] + m[2] * n[3];
    const double d = m[1] * n[2] + m[3] * n[3];
    const double e = m[0] * n[4] + m[2] * n[5] + m[4];
    const double f = m[1] * n[4] + m[3] * n[5] + m[5];
    m[0] = a; m[1] = b; m[2] = c; m[3] = d; m[4] = e; m[5] = f;
}

static void mat_local(double* m, const RigPartDef* p, const PartState* st) {
    const double px = p->has_pivot ? p->pivot[0] : p->place[0] + p->place[2] * 0.5;
    const double py = p->has_pivot ? p->pivot[1] : p->place[1] + p->place[3] * 0.5;
    const double rad = st->rot * RIG_PI / 180.0;
    const double cs = cos(rad), sn = sin(rad);
    m[0] = cs * st->sx; m[1] = sn * st->sx; m[2] = -sn * st->sy; m[3] = cs * st->sy;
    m[4] = px - px * m[0] - py * m[2] + st->tx;
    m[5] = py - px * m[1] - py * m[3] + st->ty;
}

static int mat_invert(const double* m, double* inv) {
    const double det = m[0] * m[3] - m[1] * m[2];
    if (fabs(det) < 1e-12) return 0;
    const double id = 1.0 / det;
    inv[0] = m[3] * id;
    inv[1] = -m[1] * id;
    inv[2] = -m[2] * id;
    inv[3] = m[0] * id;
    inv[4] = (m[2] * m[5] - m[3] * m[4]) * id;
    inv[5] = (m[1] * m[4] - m[0] * m[5]) * id;
    return 1;
}

/** 沿父链递归求世界矩阵（与 parts 声明顺序无关）。 */
static void compute_world(const RigTheme* t, RigScratch* s, int i) {
    if (s->world_done[i]) return;
    const RigPartDef* p = &t->parts[i];
    double* m = s->world + i * 6;
    mat_identity(m);
    if (p->parent >= 0 && p->parent < t->part_count && p->parent != i) {
        compute_world(t, s, p->parent);
        mat_mul(m, s->world + p->parent * 6);
    }
    double local[6];
    mat_local(local, p, &s->states[i]);
    mat_mul(m, local);
    s->alpha_acc[i] = (p->parent >= 0 && p->parent < t->part_count && p->parent != i)
                          ? s->alpha_acc[p->parent] * s->states[i].alpha
                          : s->states[i].alpha;
    s->world_done[i] = 1;
}

// ─────────────────────────── 像素写入 ───────────────────────────
// 注：原先在 RGB565 精度上逐步混合（blend_px）会累积量化误差成色带；现已改为
// 「888 离屏累积 + 最后一步量化」（见 blit_affine / mask_composite / rig_render）。

static inline void blend_rgba(uint8_t* dst, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (a == 0) return;
    const uint32_t ia = 255u - a;
    dst[0] = (uint8_t)((r * a + dst[0] * ia) / 255);
    dst[1] = (uint8_t)((g * a + dst[1] * ia) / 255);
    dst[2] = (uint8_t)((b * a + dst[2] * ia) / 255);
    // alpha over：out_a = a + dst_a*(255-a)/255（注意别写成 (a + dst_a*ia)/255，
    // 那会在 a=255 时因整数除法得到 1 而不是 255，整层近乎全透明）。
    const uint32_t oa = a + (dst[3] * ia) / 255u;
    dst[3] = (uint8_t)(oa > 255u ? 255u : oa);
}

// ─────────────────────────── 仿射 blit ───────────────────────────
typedef struct {
    const uint8_t* rgba;
    int w, h;
} SrcImg;

/**
 * 把 src 的横向区间 [su0, su1]（0..1）铺到逻辑矩形 place，经 world 映射到画布。
 * 目标为 888 离屏累积缓冲（RGBA，每通道 8 位）；extra_ty 用于 follow 的逐列额外位移。
 * 所有图层在此以 8 位精度 alpha-over 合成，最后由 rig_render 统一量化到 RGB565。
 */
static void blit_affine(uint8_t* acc, int acc_w, int acc_h, const SrcImg* src, const double place[4],
                        const double* world, double scale, double alpha, double extra_ty,
                        double su0, double su1, int cx0, int cy0, int cx1, int cy1) {
    if (!src->rgba || src->w <= 0 || src->h <= 0 || alpha <= 0.002) return;
    const uint8_t a8 = (uint8_t)(CLAMP(alpha, 0, 1) * 255 + 0.5);
    if (a8 == 0) return;

    double m[6] = {world[0] * scale, world[1] * scale, world[2] * scale,
                   world[3] * scale, world[4] * scale, world[5] * scale};
    if (extra_ty != 0) m[5] += extra_ty * scale;
    double inv[6];
    if (!mat_invert(m, inv)) return;

    const double cx[4] = {place[0], place[0] + place[2], place[0] + place[2], place[0]};
    const double cy[4] = {place[1], place[1], place[1] + place[3], place[1] + place[3]};
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (int i = 0; i < 4; ++i) {
        const double x = m[0] * cx[i] + m[2] * cy[i] + m[4];
        const double y = m[1] * cx[i] + m[3] * cy[i] + m[5];
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
    }
    int x0 = (int)floor(minx), x1 = (int)ceil(maxx);
    int y0 = (int)floor(miny), y1 = (int)ceil(maxy);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > acc_w - 1) x1 = acc_w - 1;
    if (y1 > acc_h - 1) y1 = acc_h - 1;
    if (x0 < cx0) x0 = cx0;        // 增量脏矩形：目标裁剪到 clip
    if (y0 < cy0) y0 = cy0;
    if (x1 > cx1 - 1) x1 = cx1 - 1;
    if (y1 > cy1 - 1) y1 = cy1 - 1;
    if (x1 < x0 || y1 < y0) return;

    const double pw = place[2] > 1e-6 ? place[2] : 1;
    const double ph = place[3] > 1e-6 ? place[3] : 1;
    const double su_span = su1 - su0;

    // 热路径（每像素）一律用单精度：ESP32-S3 只有单精度 FPU，双精度走 ROM 软件库
    // （__subdf3_aux / __ssf3_aux 家族），在 129600px 全画布仿射混合下单帧被拖到秒级
    // （2026-11-07 真机实测 16.9s/帧 ⇒ 独占 CPU ⇒ task_wdt 超时复位）。矩阵求逆与
    // 包围盒仍是每图层一次的 double，不在热点上；8bit alpha 混合对精度不敏感。
    const float invf[6] = {(float)inv[0], (float)inv[1], (float)inv[2],
                           (float)inv[3], (float)inv[4], (float)inv[5]};
    const float place0f = (float)place[0];
    const float place1f = (float)place[1];
    const float pwf = (float)pw;
    const float phf = (float)ph;
    const float su0f = (float)su0;
    const float su_spanf = (float)su_span;
    const float src_wf = (float)src->w;
    const float src_hf = (float)src->h;

    for (int y = y0; y <= y1; ++y) {
        uint8_t* row = acc + (size_t)y * acc_w * 4;
        const float fy = (float)y;
        for (int x = x0; x <= x1; ++x) {
            const float fx = (float)x;
            const float lx = invf[0] * fx + invf[2] * fy + invf[4];
            const float ly = invf[1] * fx + invf[3] * fy + invf[5];
            const float u0 = (lx - place0f) / pwf;
            const float v = (ly - place1f) / phf;
            if (u0 < 0 || u0 >= 1 || v < 0 || v >= 1) continue;
            const float u = su0f + u0 * su_spanf;
            int sx = (int)(u * src_wf);
            int sy = (int)(v * src_hf);
            if (sx < 0) sx = 0;
            if (sx >= src->w) sx = src->w - 1;
            if (sy < 0) sy = 0;
            if (sy >= src->h) sy = src->h - 1;
            const uint8_t* p = src->rgba + ((size_t)sy * src->w + sx) * 4;
            const uint8_t pa = p[3];
            if (pa == 0) continue;
            const int a = a8 * pa / 255;
            if (a == 0) continue;
            blend_rgba(row + x * 4, p[0], p[1], p[2], (uint8_t)a);
        }
    }
}

/** 同 blit_affine，但目标为遮罩离屏图层（逻辑坐标 1:1，RGBA8888）。 */
static void blit_affine_layer(uint8_t* layer, const RigMaskRect* rect, const SrcImg* src,
                              const double place[4], const double* world, double alpha) {
    if (!src->rgba || src->w <= 0 || src->h <= 0 || alpha <= 0.002) return;
    const uint8_t a8 = (uint8_t)(CLAMP(alpha, 0, 1) * 255 + 0.5);
    if (a8 == 0) return;
    double m[6] = {world[0], world[1], world[2], world[3],
                   world[4] - rect->x0, world[5] - rect->y0};
    double inv[6];
    if (!mat_invert(m, inv)) return;

    const double cx[4] = {place[0], place[0] + place[2], place[0] + place[2], place[0]};
    const double cy[4] = {place[1], place[1], place[1] + place[3], place[1] + place[3]};
    double minx = 1e30, miny = 1e30, maxx = -1e30, maxy = -1e30;
    for (int i = 0; i < 4; ++i) {
        const double x = m[0] * cx[i] + m[2] * cy[i] + m[4];
        const double y = m[1] * cx[i] + m[3] * cy[i] + m[5];
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
    }
    int x0 = (int)floor(minx) - 1, x1 = (int)ceil(maxx) + 1;
    int y0 = (int)floor(miny) - 1, y1 = (int)ceil(maxy) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > rect->w - 1) x1 = rect->w - 1;
    if (y1 > rect->h - 1) y1 = rect->h - 1;
    if (x1 < x0 || y1 < y0) return;

    const double pw = place[2] > 1e-6 ? place[2] : 1;
    const double ph = place[3] > 1e-6 ? place[3] : 1;
    // 与 blit_affine 同款：每像素热路径走单精度（S3 无硬件双精度，double 会落到 ROM
    // 软件库，把遮罩图层混合拖成秒级帧，2026-11-07 真机 task_wdt 复盘）。
    const float invf[6] = {(float)inv[0], (float)inv[1], (float)inv[2],
                           (float)inv[3], (float)inv[4], (float)inv[5]};
    const float place0f = (float)place[0];
    const float place1f = (float)place[1];
    const float pwf = (float)pw;
    const float phf = (float)ph;
    const float src_wf = (float)src->w;
    const float src_hf = (float)src->h;
    for (int y = y0; y <= y1; ++y) {
        uint8_t* row = layer + (size_t)y * rect->stride;
        const float fy = (float)y;
        for (int x = x0; x <= x1; ++x) {
            const float fx = (float)x;
            const float lx = invf[0] * fx + invf[2] * fy + invf[4];
            const float ly = invf[1] * fx + invf[3] * fy + invf[5];
            const float u = (lx - place0f) / pwf;
            const float v = (ly - place1f) / phf;
            if (u < 0 || u >= 1 || v < 0 || v >= 1) continue;
            int sx = (int)(u * src_wf);
            int sy = (int)(v * src_hf);
            if (sx >= src->w) sx = src->w - 1;
            if (sy >= src->h) sy = src->h - 1;
            const uint8_t* p = src->rgba + ((size_t)sy * src->w + sx) * 4;
            const uint8_t pa = p[3];
            if (pa == 0) continue;
            const int a = a8 * pa / 255;
            if (a == 0) continue;
            blend_rgba(row + x * 4, p[0], p[1], p[2], (uint8_t)a);
        }
    }
}

/** 遮罩图层按形状裁剪后合成到 888 离屏缓冲（含边缘羽化）。 */
static void mask_composite(uint8_t* acc, int acc_w, int acc_h, const uint8_t* layer,
                           const RigMaskRect* rect, const PartState* st,
                           const RigPartDef* p, double scale, double alpha,
                           int cx0, int cy0, int cx1, int cy1) {
    if (!st->shape_valid || !layer) return;
    // 热路径单精度（与 blit_affine 同红线）：ESP32-S3 只有单精度 FPU，逐像素 double 会落到
    // ROM 软件双精度库，两个眼部遮罩每脏帧约 1.3 万像素，曾是卡顿与 WDT 的同级隐患。
    // scale/alpha 为每部件一次的量，入参保留 double，进入逐像素循环前一律转 float。
    const float feather = p->feather > 0 ? (float)p->feather : 0.0f;
    const int n = p->columns.n;
    const float a_mul = (float)CLAMP(alpha, 0, 1);
    const float scale_f = (float)scale;
    for (int x = 0; x < rect->w; ++x) {
        const float lx = (float)(rect->x0 + x);
        const float colf = (lx - (float)p->columns.x0) / (float)p->columns.step;
        if (colf < 0 || colf > n - 1) continue;
        const int c0 = (int)floorf(colf);
        const int c1 = (c0 + 1 > n - 1) ? n - 1 : c0 + 1;
        const float k = colf - c0;
        const float top = (float)(st->top[c0] + (st->top[c1] - st->top[c0]) * k);
        const float bot = (float)(st->bot[c0] + (st->bot[c1] - st->bot[c0]) * k);
        if (bot - top <= 0.3f) continue;
        const int dx = (int)(lx * scale_f);
        if (dx < 0 || dx >= acc_w) continue;
        // 整列裁剪提前：原本在内层逐像素末尾才判 dx，列外仍会做完整的 coverage 计算。
        if (dx < cx0 || dx >= cx1) continue;   // 增量脏矩形裁剪（列）
        for (int y = 0; y < rect->h; ++y) {
            const float ly = (float)(rect->y0 + y);
            const int dy = (int)(ly * scale_f);
            if (dy < 0 || dy >= acc_h) continue;
            if (dy < cy0 || dy >= cy1) continue;   // 增量脏矩形裁剪（行，先于 coverage）
            float cov = 0;
            if (ly > top && ly < bot) {
                cov = 1;
                if (feather > 0) {
                    const float d = (ly - top < bot - ly) ? (ly - top) : (bot - ly);
                    if (d < feather) cov = d / feather;
                }
            } else if (feather > 0) {
                const float d = (ly <= top) ? (top - ly) : (ly - bot);
                if (d < feather) cov = 1 - d / feather;
            }
            if (cov <= 0) continue;
            const uint8_t* px = layer + (size_t)y * rect->stride + x * 4;
            const int a = (int)(px[3] * cov * a_mul + 0.5f);
            if (a == 0) continue;
            blend_rgba(acc + (size_t)dy * acc_w * 4 + dx * 4,
                       px[0], px[1], px[2], (uint8_t)(a > 255 ? 255 : a));
        }
    }
}

// ─────────────────────────── 主合成 ───────────────────────────
int rig_render_unsupported_count(const RigTheme* t) {
    int n = 0;
    if (!t) return 0;
    for (int i = 0; i < t->part_count; ++i) {
        const RigPartDef* p = &t->parts[i];
        if (p->kind == RIG_PART_MASK && (!p->shapes || p->base_shape < 0)) ++n;
        if (p->image && p->image_index < 0) ++n;
    }
    for (int i = 0; i < t->binding_count; ++i) {
        const RigBindingDef* b = &t->bindings[i];
        if (b->prop == RIG_PROP_SHAPE && b->key_shape < 0) ++n;
    }
    return n;
}

int rig_render(const RigTheme* t, RigScratch* scratch, const double* values,
               const RigSurface* dst, bool clear) {
    (void)clear;   // rig_render 恒整帧（测试 / 一致性校验入口），由 clear=true 强制
    return rig_render_clip(t, scratch, values, dst, NULL, true, NULL);
}

// 部件 place 矩形经 world*scale 变换后的屏幕包围盒（dst 坐标，clamp 画布；与 blit_affine 同算法）。
static void part_screen_aabb(const double* world, const double place[4], double scale,
                             int dst_w, int dst_h, int out[4]) {
    double m[6] = {world[0]*scale, world[1]*scale, world[2]*scale,
                   world[3]*scale, world[4]*scale, world[5]*scale};
    const double cx[4] = {place[0], place[0]+place[2], place[0]+place[2], place[0]};
    const double cy[4] = {place[1], place[1], place[1]+place[3], place[1]+place[3]};
    double minx=1e30,miny=1e30,maxx=-1e30,maxy=-1e30;
    for (int i=0;i<4;++i){
        const double x=m[0]*cx[i]+m[2]*cy[i]+m[4];
        const double y=m[1]*cx[i]+m[3]*cy[i]+m[5];
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
        }
        int x0=(int)floor(minx),x1=(int)ceil(maxx),y0=(int)floor(miny),y1=(int)ceil(maxy);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > dst_w - 1) x1 = dst_w - 1;
        if (y1 > dst_h - 1) y1 = dst_h - 1;
        if (x1 < x0) x1 = x0;
        if (y1 < y0) y1 = y0;
    out[0]=x0; out[1]=y0; out[2]=x1; out[3]=y1;
}

/* AC-97（20261109_dh-render-uaf）：合成入口的结构一致性校验。
 * 主题对象若在渲染帧之外被 theme_unload() 释放，释放后堆被复用时 part_count / parts /
 * bindings 多为垃圾值；旧实现直接 &t->parts[pi] 解引用 → LoadProhibited。
 * 本校验只在入口做一次（O(部件+绑定)，无逐帧分配、无锁），把这类 UAF 从整机重启
 * 降级为「返回负值 + 脏区清零」（调用方告警、本帧不送显、画面保持上一帧）。
 * 正常主题零行为变化：所有判定都是装载期即应满足的结构不变量。 */
static bool rig_render_structure_ok(const RigTheme* t, const RigScratch* scratch) {
    if (!t || !scratch) return false;
    const int n = t->part_count;
    if (n <= 0 || n > 4096 || !t->parts) return false;
    if (!scratch->states || scratch->part_count != n) return false;
    if (t->param_count < 0 || t->derived_count < 0 ||
        (t->param_count > 0 && !t->params)) return false;
    if (t->binding_count < 0 || (t->binding_count > 0 && !t->bindings)) return false;
    // values 的长度 = param_count + derived_count（rig_rule.c 的 value_count），
    // 绑定可引用派生参数，故上界不能用 param_count，否则合法主题会被误判为结构损坏。
    const int value_count = t->param_count + t->derived_count;
    for (int bi = 0; bi < t->binding_count; ++bi) {
        const RigBindingDef* b = &t->bindings[bi];
        if (b->param < 0 || b->param >= value_count) return false;
        if (b->target_count > 0 && !b->targets) return false;
        if (b->prop != RIG_PROP_SHAPE || b->key_shape < 0) continue;
        for (int ti = 0; ti < b->target_count; ++ti) {
            const int pi = b->targets[ti];
            if (pi < 0 || pi >= n) continue;
            const RigPartDef* p = &t->parts[pi];
            if (p->columns.n < 0 || p->columns.n > 4096) return false;
            if (!p->shapes || b->key_shape >= p->shape_count) return false;
        }
    }
    return true;
}

int rig_render_clip(const RigTheme* t, RigScratch* scratch, const double* values,
                    const RigSurface* dst, const RigClipRect* clip, bool clear,
                    RigClipRect* out_dirty) {
    // 失败语义（20261101 真机修复「唤醒后数字人不显示」）：失败一律返回**负值**，并把
    // out_dirty 显式置零。此前两个早退分支既不写 out_dirty 又返回 0，调用方无法区分
    // 「失败」与「静止帧无变化」→ 每帧按静止帧跳过送显，屏幕永远没有画面且无任何告警。
    if (!t || !scratch || !values || !dst || !dst->pixels ||
        !rig_render_structure_ok(t, scratch)) {
        if (out_dirty) { out_dirty->x0 = 0; out_dirty->y0 = 0; out_dirty->w = 0; out_dirty->h = 0; }
        return -1;
    }
    const int n = t->part_count;
    PartState* st = scratch->states;
    const int acc_w = dst->width, acc_h = dst->height;

    // 整帧判定：clear / 首帧无 prev / acc 未就绪 → 全画布。clip==NULL 表示「由内部脏区驱动增量」。
    bool full = clear || !scratch->have_prev || scratch->acc == NULL;
    int cx0 = 0, cy0 = 0, cx1 = acc_w, cy1 = acc_h;   // 实际 clip 在算完脏区后确定

    // acc 持久：尺寸不匹配则重分配并退化为整帧（新缓冲稍后随整帧 memset 清零）。
    if (scratch->acc == NULL || scratch->acc_w != acc_w || scratch->acc_h != acc_h) {
        rig_free(scratch->acc);
        scratch->acc = (uint8_t*)rig_alloc((size_t)acc_w * acc_h * 4);
        if (!scratch->acc) {
            // 分配失败（PSRAM 不足/碎片化）：此前静默 return 0，脏区为空 → 每帧被上层判为
            // 「静止跳过」，画面永久冻结且无任何线索（2026-11-03 底图丢失复盘的伴生盲区）。
            // 限频打点（每 60 次一条）暴露该状态；同时显式清零脏区并返回负值，
            // 由调用方据负值告警（画面保持上一帧，stage 未被触碰，无半成品）。
            static unsigned s_acc_fail_logs = 0;
            if ((s_acc_fail_logs++ % 60u) == 0u) {
                printf("[rig] 合成累积缓冲分配失败（%dx%dx4=%zuB）——画面保持上一帧\n",
                       acc_w, acc_h, (size_t)acc_w * acc_h * 4);
            }
            scratch->acc_w = scratch->acc_h = 0;
            if (out_dirty) { out_dirty->x0 = 0; out_dirty->y0 = 0; out_dirty->w = 0; out_dirty->h = 0; }
            return -1;   // 累积缓冲申请失败：显式失败（上层据负值告警，不送显）
        }
        scratch->acc_w = acc_w; scratch->acc_h = acc_h;
        full = true;
    }
    uint8_t* acc = scratch->acc;

    const double sx = (double)dst->width / (t->logic_w > 0 ? t->logic_w : 1);
    const double sy = (double)dst->height / (t->logic_h > 0 ? t->logic_h : 1);
    const double scale = sx < sy ? sx : sy;

    // 1) 初始状态（含遮罩形状复位到 base）
    for (int i = 0; i < n; ++i) {
        const RigPartDef* p = &t->parts[i];
        PartState* s = &st[i];
        s->tx = 0; s->ty = 0; s->rot = 0; s->sx = 1; s->sy = 1;
        s->alpha = p->alpha;
        s->frame = p->frame_default_index;
        s->shape_valid = false;
        if (p->kind == RIG_PART_MASK && s->top && s->bot) {
            const RigMaskShape* base = &p->shapes[p->base_shape];
            memcpy(s->top, base->top, sizeof(float) * p->columns.n);
            memcpy(s->bot, base->bot, sizeof(float) * p->columns.n);
            s->shape_valid = true;
        }
    }

    // 2) 绑定求值
    for (int bi = 0; bi < t->binding_count; ++bi) {
        const RigBindingDef* b = &t->bindings[bi];
        const double x = values[b->param];
        for (int ti = 0; ti < b->target_count; ++ti) {
            const int pi = b->targets[ti];
            if (pi < 0 || pi >= n) continue;
            PartState* s = &st[pi];
            const RigPartDef* p = &t->parts[pi];
            if (b->prop == RIG_PROP_FRAME) {
                int pick = -1;
                if (b->map_count > 0) {
                    const int ix = (int)llround(x);
                    if (ix >= 0 && ix < b->map_count) pick = b->map[ix];
                } else if (b->curve_count > 0) {
                    int idx = 0;
                    for (int i = 0; i < b->curve_count; ++i)
                        if (x >= b->curve[i].x) idx = i;
                    if (b->curve[idx].name_index >= 0) pick = b->curve[idx].name_index;
                }
                s->frame = pick;
            } else if (b->prop == RIG_PROP_SHAPE) {
                if (!s->shape_valid || b->key_shape < 0) continue;
                const double w = eval_curve(b, x);
                const RigMaskShape* target = &p->shapes[b->key_shape];
                for (int c = 0; c < p->columns.n; ++c) {
                    s->top[c] = (float)(s->top[c] + (target->top[c] - s->top[c]) * w);
                    s->bot[c] = (float)(s->bot[c] + (target->bot[c] - s->bot[c]) * w);
                }
            } else {
                const double v = b->has_curve ? eval_curve(b, x)
                                              : x * (b->has_scale ? b->scale : 1);
                switch (b->prop) {
                    case RIG_PROP_TX: s->tx += v; break;
                    case RIG_PROP_TY: s->ty += v; break;
                    case RIG_PROP_ROT: s->rot += v; break;
                    case RIG_PROP_SX: s->sx *= v; break;
                    case RIG_PROP_SY: s->sy *= v; break;
                    case RIG_PROP_ALPHA: s->alpha *= v; break;
                    default: break;
                }
            }
        }
    }

    // 3) 世界矩阵 + 累计透明度
    memset(scratch->world_done, 0, (size_t)n);
    for (int i = 0; i < n; ++i) compute_world(t, scratch, i);

    // 4) 相邻帧基准更新 + 脏区累计：每部件算本帧 aabb 存入 prev_aabb；增量帧另判
    //    world/alpha/frame/shape 是否变化，变化则「本帧 aabb ∪ 上帧 aabb」并入 dirty。
    int dx0 = acc_w, dy0 = acc_h, dx1 = -1, dy1 = -1;
    for (int i = 0; i < n; ++i) {
        const RigPartDef* p = &t->parts[i];
        int a[4];
        if (p->kind == RIG_PART_MASK) {
            const RigMaskRect* r = &scratch->mask_rect[i];
            a[0] = (int)(r->x0 * scale); a[1] = (int)(r->y0 * scale);
            a[2] = (int)((r->x0 + r->w) * scale); a[3] = (int)((r->y0 + r->h) * scale);
        } else {
            const double* place = p->place;
            if (p->kind == RIG_PART_FRAMES) {
                const int fi = st[i].frame >= 0 ? st[i].frame : p->frame_default_index;
                if (fi >= 0 && fi < p->frame_count) place = p->frames[fi].place;
            }
            part_screen_aabb(scratch->world + i * 6, place, scale, acc_w, acc_h, a);
        }
        if (!full) {
            bool moved = !scratch->prev_valid[i];
            if (!moved) {
                const double* pw = scratch->prev_world + i * 6;
                const double* w = scratch->world + i * 6;
                for (int k = 0; k < 6; ++k) if (pw[k] != w[k]) { moved = true; break; }
                if (!moved && scratch->prev_alpha[i] != scratch->alpha_acc[i]) moved = true;
                if (!moved && scratch->prev_frame[i] != st[i].frame) moved = true;
                if (!moved && p->kind == RIG_PART_MASK && st[i].top && st[i].bot) {
                    const size_t off = (size_t)(st[i].top - scratch->mask_top);
                    const size_t cols = (size_t)p->columns.n;
                    if (memcmp(st[i].top, scratch->prev_top + off, sizeof(float) * cols) != 0 ||
                        memcmp(st[i].bot, scratch->prev_bot + off, sizeof(float) * cols) != 0)
                        moved = true;
                }
            }
            if (moved) {
                int ux0 = a[0], uy0 = a[1], ux1 = a[2], uy1 = a[3];
                if (scratch->prev_valid[i]) {
                    const int* pa = scratch->prev_aabb + i * 4;
                    if (pa[0] < ux0) ux0 = pa[0];
                    if (pa[1] < uy0) uy0 = pa[1];
                    if (pa[2] > ux1) ux1 = pa[2];
                    if (pa[3] > uy1) uy1 = pa[3];
                }
                if (ux0 < dx0) dx0 = ux0;
                if (uy0 < dy0) dy0 = uy0;
                if (ux1 > dx1) dx1 = ux1;
                if (uy1 > dy1) dy1 = uy1;
            }
        }
        scratch->prev_aabb[i*4+0]=a[0]; scratch->prev_aabb[i*4+1]=a[1];
        scratch->prev_aabb[i*4+2]=a[2]; scratch->prev_aabb[i*4+3]=a[3];
        scratch->prev_valid[i]=1;
    }

    // 4b) 确定本帧 clip 并清累积缓冲：
    //   full → 全画布；外部指定 clip → clamp 采用；clip==NULL → 用内部脏区（dirty）。
    if (full) {
        cx0 = 0; cy0 = 0; cx1 = acc_w; cy1 = acc_h;
    } else if (clip) {
        cx0 = clip->x0 < 0 ? 0 : clip->x0;
        cy0 = clip->y0 < 0 ? 0 : clip->y0;
        cx1 = clip->x0 + clip->w; if (cx1 > acc_w) cx1 = acc_w;
        cy1 = clip->y0 + clip->h; if (cy1 > acc_h) cy1 = acc_h;
        if (cx1 < cx0) cx1 = cx0;
        if (cy1 < cy0) cy1 = cy0;
    } else {
        if (dx1 < dx0) {   // 内部脏区为空：本帧无变化，跳过合成与量化（静止优化）
            if (out_dirty) { out_dirty->x0 = 0; out_dirty->y0 = 0; out_dirty->w = 0; out_dirty->h = 0; }
            return 0;
        }
        cx0 = dx0; cy0 = dy0; cx1 = dx1 + 1; cy1 = dy1 + 1;
    }
    // 4c) 两阶段取像（帧完整性，2026-11-03 底图丢失修复）：在清底/合成**之前**把本帧需要的
    //     全部像素取齐。此前懒展开失败发生在「acc 已清零、逐层合成途中」，blit 对 NULL 像素
    //     静默跳过 → 半成品（缺底图）被量化提交 → 底图整块变黑、只剩眼嘴（PSRAM 紧张 +
    //     REPL 连续切表情下必现）。现改为：任一所需像素展开失败 → 本帧整体放弃（返回 -1、
    //     脏区置空），acc/stage/prev 快照均未触碰，画面冻结在上一完整帧，下一帧自动重试
    //     （缓存逐出腾出空间后重展开通常可恢复）。取像范围与第 6 步一致：遮罩图层部件
    //     （clip>=0）无条件取（第 5 步整层重画，不受 clip 限制）；其余部件在增量帧时
    //     aabb 与 clip 无交则跳过（blit 本会被裁空，省去无谓展开与缓存压力）。
    {
        bool pixels_ok = true;
        for (int i = 0; i < n; ++i) {
            const RigPartDef* p = &t->parts[i];
            if (p->kind == RIG_PART_GROUP || p->kind == RIG_PART_MASK) continue;
            int img;
            if (p->kind == RIG_PART_FRAMES) {
                const int fi = st[i].frame >= 0 ? st[i].frame : p->frame_default_index;
                if (fi < 0 || fi >= p->frame_count) continue;
                img = p->frames[fi].image;
            } else {
                img = p->image_index;
            }
            if (img < 0) continue;
            // 不可见部件不取像（与第 6 步主合成同一 alpha 阈值）：此前只按"是否遮罩图层 /
            // aabb 是否相交"决定取像，导致首帧把 71 张当前 alpha≈0 的表情素材也同步 inflate
            // 进 LRU（实测首帧取 83 张/4.18MB，真实可见仅 12 张/1.04MB），既拉长首帧又让
            // 缓存预算被不可见素材挤爆、可见素材反复重展开（卡顿）。跳过不改变画面：
            // 主合成对 alpha_acc<=0.002 的部件本就 continue，取不到像素也不会被绘制。
            if (scratch->alpha_acc[i] <= 0.002) continue;
            if (!full && p->clip < 0) {
                const int* pa = scratch->prev_aabb + i * 4;   // 第 4 步刚写入的当前帧 aabb
                if (pa[2] <= cx0 || pa[0] >= cx1 || pa[3] <= cy0 || pa[1] >= cy1) continue;
            }
            if (rig_image_pixels((RigTheme*)t, img) == NULL) { pixels_ok = false; break; }
        }
        if (!pixels_ok) {
            static unsigned s_abort_logs = 0;
            if ((s_abort_logs++ % 60u) == 0u) {
                printf("[rig] 帧放弃：像素展开失败（两阶段取像，画面保持上一完整帧）\n");
            }
            if (out_dirty) {
                out_dirty->x0 = 0; out_dirty->y0 = 0; out_dirty->w = 0; out_dirty->h = 0;
            }
            return -1;
        }
    }

    // 只清 clip 区（full 时即全画布；逐行，acc stride = acc_w*4）。
    for (int y = cy0; y < cy1; ++y)
        memset(acc + (size_t)y * acc_w * 4 + (size_t)cx0 * 4, 0, (size_t)(cx1 - cx0) * 4);

    // 5) 遮罩离屏图层：先画被裁剪的部件（每帧全画 mask_rect，区域小）
    int drawn = 0;
    if (scratch->mask_pixels) {
        for (int mi = 0; mi < n; ++mi) {
            if (t->parts[mi].kind != RIG_PART_MASK) continue;
            // 整个遮罩不可见：不清层、不取像（主合成同样按 alpha_acc 跳过该 mask，
            // 层内容不会被读取，故跳过重画无视觉影响）。
            if (scratch->alpha_acc[mi] <= 0.002) continue;
            const RigMaskRect* rect = &scratch->mask_rect[mi];
            uint8_t* layer = scratch->mask_pixels + scratch->mask_off[mi];
            memset(layer, 0, (size_t)rect->stride * rect->h);
            for (int ci = 0; ci < n; ++ci) {
                const RigPartDef* cp = &t->parts[ci];
                if (cp->clip != mi) continue;
                // frames 部件（虹膜等）没有 image_index（图在 frames[].image 里），
                // 必须按当前帧取图与 place——旧实现在此用 image_index<0 直接跳过，
                // 导致虹膜从不进入遮罩图层，只能靠中性底图的烘焙虹膜补位；
                // 一旦眨眼遮罩收窄，缝内只剩白眼球（用户截图的「白眼无虹膜」）。
                int img = cp->image_index;
                const double* place = cp->place;
                if (cp->kind == RIG_PART_FRAMES) {
                    const int fi = st[ci].frame >= 0 ? st[ci].frame : cp->frame_default_index;
                    if (fi < 0 || fi >= cp->frame_count) continue;
                    img = cp->frames[fi].image;
                    place = cp->frames[fi].place;
                }
                if (img < 0) continue;
                // 遮罩内的不可见子部件同样跳过：取像会触发同步 inflate + LRU 记账，
                // 而 blit_affine_layer 对 alpha≈0 的部件不产生任何可见输出。
                if (scratch->alpha_acc[ci] <= 0.002) continue;
                const RigImageDef* im = &t->images[img];
                // 懒展开：像素不再装载期常驻，取像时按预算内 LRU 展开（rig_image_pixels
                // 会 mutate pix_bufs/stamp/cached_bytes，故此处去 const 传入访问器）。
                const uint8_t* px = rig_image_pixels((RigTheme*)t, img);
                SrcImg src = {px, im->w, im->h};
                blit_affine_layer(layer, rect, &src, place, scratch->world + ci * 6,
                                  scratch->alpha_acc[ci]);
            }
        }
    }

    // 6) 按 z 升序合成（插入排序保证同 z 保持声明序）
    int* order = scratch->order;
    for (int i = 0; i < n; ++i) order[i] = i;
    for (int i = 1; i < n; ++i) {
        const int key = order[i];
        int j = i - 1;
        while (j >= 0 && t->parts[order[j]].z > t->parts[key].z) { order[j + 1] = order[j]; --j; }
        order[j + 1] = key;
    }

    for (int oi = 0; oi < n; ++oi) {
        const int i = order[oi];
        const RigPartDef* p = &t->parts[i];
        const PartState* s = &st[i];
        if (p->kind == RIG_PART_GROUP) continue;
        if (scratch->alpha_acc[i] <= 0.002) continue;

        if (p->kind == RIG_PART_MASK) {
            mask_composite(acc, acc_w, acc_h, scratch->mask_pixels + scratch->mask_off[i],
                           &scratch->mask_rect[i], s, p, scale, scratch->alpha_acc[i],
                           cx0, cy0, cx1, cy1);
            ++drawn;
            continue;
        }
        if (p->clip >= 0) continue;   // 已画进遮罩图层

        int img_idx = -1;
        double place[4];
        memcpy(place, p->place, sizeof(place));
        if (p->kind == RIG_PART_FRAMES) {
            const int fi = s->frame >= 0 ? s->frame : p->frame_default_index;
            if (fi < 0 || fi >= p->frame_count) continue;
            img_idx = p->frames[fi].image;
            memcpy(place, p->frames[fi].place, sizeof(place));
        } else {
            img_idx = p->image_index;
        }
        if (img_idx < 0) continue;
        // 增量帧：aabb 与 clip 无交的部件不取像不合成（blit 本会被 clip 裁空）——省去无谓
        // 展开与缓存压力（2026-11-03 底图丢失修复配套；aabb 用第 4 步刚写入的当前帧值，
        // 与 4c 两阶段取像的跳过口径一致）。
        if (!full) {
            const int* pa = scratch->prev_aabb + i * 4;
            if (pa[2] <= cx0 || pa[0] >= cx1 || pa[3] <= cy0 || pa[1] >= cy1) continue;
        }
        const RigImageDef* im = &t->images[img_idx];
        // 懒展开取像（同上：去 const 传入访问器，按预算 LRU inflate→RGBA8888）。
        const uint8_t* px = rig_image_pixels((RigTheme*)t, img_idx);
        SrcImg src = {px, im->w, im->h};

        // follow：逐列按遮罩当前边相对 base 的位移绘制
        if (p->follow_mask >= 0 && p->follow_mask < n) {
            const RigPartDef* mp = &t->parts[p->follow_mask];
            const PartState* ms = &st[p->follow_mask];
            if (ms->shape_valid && mp->columns.n > 0) {
                const RigMaskShape* base = &mp->shapes[mp->base_shape];
                const float* edge = (p->follow_edge == 1) ? ms->bot : ms->top;
                const float* bedge = (p->follow_edge == 1) ? base->bot : base->top;
                const int ncols = mp->columns.n;
                // 对齐 TS 预览器：按源图像素宽 iw 逐列跟随（而非按遮罩列数 ncols 分块），
                // 否则源图被降采样到 ncols 分辨率导致嘴形横向错位。
                const int iw = src.w;
                const double kx = iw / place[2];
                for (int j = 0; j < iw; ++j) {
                    const double x = place[0] + (j + 0.5) / kx;
                    int ci = (int)llround((x - mp->columns.x0) / mp->columns.step);
                    if (ci < 0) ci = 0; else if (ci > ncols - 1) ci = ncols - 1;
                    const double d = (double)(edge[ci] - bedge[ci]);
                    const double su0 = (double)j / iw;
                    const double su1 = (double)(j + 1) / iw;
                    double col_place[4] = {place[0] + j / kx, place[1], 1.0 / kx, place[3]};
                    blit_affine(acc, acc_w, acc_h, &src, col_place, scratch->world + i * 6, scale,
                                scratch->alpha_acc[i], d, su0, su1, cx0, cy0, cx1, cy1);
                }
                ++drawn;
                continue;
            }
        }
        blit_affine(acc, acc_w, acc_h, &src, place, scratch->world + i * 6, scale,
                    scratch->alpha_acc[i], 0, 0, 1, cx0, cy0, cx1, cy1);
        ++drawn;
    }

    // 7) 量化：整帧全画布；增量只量化 clip 区（dst clip 外保留上一帧）
    const int stride = dst->stride_bytes;
    for (int y = cy0; y < cy1; ++y) {
        const uint8_t* arow = acc + (size_t)y * acc_w * 4;
        uint8_t* drow = (uint8_t*)dst->pixels + (size_t)y * stride;
        for (int x = cx0; x < cx1; ++x) {
            const uint8_t* p = arow + x * 4;
            const uint16_t v = (uint16_t)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
            drow[x * 2] = (uint8_t)(v & 0xFF);
            drow[x * 2 + 1] = (uint8_t)(v >> 8);
        }
    }

    // 8) 更新相邻帧快照（prev_aabb / prev_valid 已在第 4 步写入）
    memcpy(scratch->prev_world, scratch->world, sizeof(double) * 6 * n);
    memcpy(scratch->prev_alpha, scratch->alpha_acc, sizeof(double) * n);
    for (int i = 0; i < n; ++i) scratch->prev_frame[i] = st[i].frame;
    if (scratch->mask_cols_total > 0) {
        memcpy(scratch->prev_top, scratch->mask_top, sizeof(float) * (size_t)scratch->mask_cols_total);
        memcpy(scratch->prev_bot, scratch->mask_bot, sizeof(float) * (size_t)scratch->mask_cols_total);
    }
    scratch->have_prev = 1;

    // 9) 回写脏区 = 本帧实际 clip（full→整画布；外部 clip→该区；内部 dirty→脏区）。
    if (out_dirty) {
        out_dirty->x0 = cx0; out_dirty->y0 = cy0;
        out_dirty->w = cx1 - cx0; out_dirty->h = cy1 - cy0;
    }
    return drawn;
}
