// PAOPAO Sleep OS - local animation engine (see sleep_fx.h).
// Keep in step with sleep-os/preview/sleep_fx.js: any change here must be made there too,
// tools/parity_test.sh checks that both produce the same pixels.

#include "sleep_fx.h"

#include <string.h>


static uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

static uint32_t hash2(uint32_t a, uint32_t b) {
    return hash32(a * 0x9E3779B1U ^ hash32(b));
}

static int mini(int a, int b) {
    return a < b ? a : b;
}

static int maxi(int a, int b) {
    return a > b ? a : b;
}

static int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Value-noise lattice, 64 x 64, 0..255
static uint8_t g_lattice[64 * 64];
static int g_lattice_ready = 0;

static void lattice_init(void) {
    if (g_lattice_ready) {
        return;
    }
    for (int i = 0; i < 64 * 64; i++) {
        g_lattice[i] = (uint8_t)(hash32((uint32_t)i + 0x5EED0000U) & 255);
    }
    g_lattice_ready = 1;
}

// Smooth value noise at (xq, yq) in Q8 lattice units, wraps every 64 units. Returns 0..255.
static int noise_q8(int xq, int yq) {
    int ix = (xq >> 8) & 63, iy = (yq >> 8) & 63;
    int fx = xq & 255, fy = yq & 255;
    int jx = (ix + 1) & 63, jy = (iy + 1) & 63;
    int sx = (fx * fx * (768 - 2 * fx)) >> 16;
    int sy = (fy * fy * (768 - 2 * fy)) >> 16;
    int n00 = g_lattice[iy * 64 + ix], n10 = g_lattice[iy * 64 + jx];
    int n01 = g_lattice[jy * 64 + ix], n11 = g_lattice[jy * 64 + jx];
    int a = n00 * 256 + (n10 - n00) * sx;
    int b = n01 * 256 + (n11 - n01) * sx;
    return (a * 256 + (b - a) * sy) >> 16;
}

// Smooth 0 -> 255 -> 0 oscillation with the given period (eased triangle wave)
static int osc(uint32_t t, uint32_t period) {
    int p = (int)((t % period) * 512U / period);
    int tri = p < 256 ? p : 511 - p;
    return (tri * tri * (768 - 2 * tri)) >> 16;
}

// Sine approximation, phase 0..1023 per turn, returns -256..256
static int isin(int phase) {
    phase &= 1023;
    int h = phase & 511;
    int v = (h * (512 - h)) >> 8;
    return phase < 512 ? v : -v;
}

// floor(sqrt(v)) for v >= 0 (bit by bit)
static int isqrt(int v) {
    int r = 0, bit = 1 << 30;
    while (bit > v) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

static void unpack(uint16_t c, int* r, int* g, int* b) {
    int r5 = c >> 11, g6 = (c >> 5) & 63, b5 = c & 31;
    *r = (r5 << 3) | (r5 >> 2);
    *g = (g6 << 2) | (g6 >> 4);
    *b = (b5 << 3) | (b5 >> 2);
}

static uint16_t pack(int r, int g, int b) {
    r = clampi(r, 0, 255);
    g = clampi(g, 0, 255);
    b = clampi(b, 0, 255);
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// Bilinear sample of the base picture at Q8 coordinates
static void sample(const uint16_t* base, int xq, int yq, int* r, int* g, int* b) {
    xq = clampi(xq, 0, (SFX_W - 1) << 8);
    yq = clampi(yq, 0, (SFX_H - 1) << 8);
    int x = xq >> 8, y = yq >> 8, fx = xq & 255, fy = yq & 255;
    int x1 = x < SFX_W - 1 ? x + 1 : x;
    int y1 = y < SFX_H - 1 ? y + 1 : y;
    int r00, g00, b00, r10, g10, b10, r01, g01, b01, r11, g11, b11;
    unpack(base[y * SFX_W + x], &r00, &g00, &b00);
    unpack(base[y * SFX_W + x1], &r10, &g10, &b10);
    unpack(base[y1 * SFX_W + x], &r01, &g01, &b01);
    unpack(base[y1 * SFX_W + x1], &r11, &g11, &b11);
    int ifx = 256 - fx, ify = 256 - fy;
    *r = ((r00 * ifx + r10 * fx) * ify + (r01 * ifx + r11 * fx) * fy) >> 16;
    *g = ((g00 * ifx + g10 * fx) * ify + (g01 * ifx + g11 * fx) * fy) >> 16;
    *b = ((b00 * ifx + b10 * fx) * ify + (b01 * ifx + b11 * fx) * fy) >> 16;
}

// 256 inside the round screen, fading to 0 over the last pixels, so nothing smears the black rim
static int circle_weight(int x, int y) {
    const int r0 = 166 * 166, r1 = 176 * 176;
    int dx = x - 180, dy = y - 180;
    int r2 = dx * dx + dy * dy;
    if (r2 <= r0) {
        return 256;
    }
    if (r2 >= r1) {
        return 0;
    }
    return (r1 - r2) * 256 / (r1 - r0);
}

// 0..256 ramp: 0 at a, 256 at b (a < b)
static int ramp(int v, int a, int b) {
    if (v <= a) {
        return 0;
    }
    if (v >= b) {
        return 256;
    }
    return (v - a) * 256 / (b - a);
}

static void restore(const uint16_t* base, uint16_t* fb, const sfx_rect_t* r) {
    for (int y = r->y0; y < r->y1; y++) {
        memcpy(&fb[y * SFX_W + r->x0], &base[y * SFX_W + r->x0], (size_t)(r->x1 - r->x0) * sizeof(uint16_t));
    }
}

static void add_dirty(sfx_dirty_t* d, const sfx_rect_t* r) {
    if (d->count < SFX_MAX_RECTS) {
        d->rects[d->count++] = *r;
        d->pixels += (uint32_t)(r->x1 - r->x0) * (uint32_t)(r->y1 - r->y0);
    }
}

static void add_light(uint16_t* fb, int x, int y, int cr, int cg, int cb, int a) {
    if (a <= 0 || x < 0 || y < 0 || x >= SFX_W || y >= SFX_H) {
        return;
    }
    int r, g, b;
    unpack(fb[y * SFX_W + x], &r, &g, &b);
    fb[y * SFX_W + x] = pack(r + ((cr * a) >> 8), g + ((cg * a) >> 8), b + ((cb * a) >> 8));
}

// Time since the start of the current event of effect i, or -1 when it is not running.
// Events happen once per slot at a pseudo-random moment; sfx_trigger() can start one now.
static int event_tau(const sfx_state_t* st, int i, uint32_t t, uint32_t slot, uint32_t dur, uint32_t seed,
                     uint32_t* event_id) {
    uint32_t f = st->force_t[i];
    if (f != 0 && t >= f - 1 && t - (f - 1) < dur) {
        *event_id = f;
        return (int)(t - (f - 1));
    }
    uint32_t s = t / slot;
    uint32_t start = s * slot + hash2(seed, s) % (slot - dur);
    if (t >= start && t < start + dur) {
        *event_id = s;
        return (int)(t - start);
    }
    return -1;
}

// Shared flicker of the fire (Q8 around 256); the floor reflections follow the same signal
static int fire_level(uint32_t t) {
    int a = noise_q8((int)(((t * 3U) >> 2) & 16383U), 40 << 8);
    int b = noise_q8((int)((t >> 3) & 16383U), 41 << 8);
    return 256 + (((a - 128) * 48) >> 8) + (((b - 128) * 32) >> 8);
}

// Bilinear sample of an RGB888 chunk at local Q8 coordinates (clamped to the chunk)
static void sample888(const sfx_chunk_t* c, int xq, int yq, int* r, int* g, int* b) {
    xq = clampi(xq, 0, (c->w - 1) << 8);
    yq = clampi(yq, 0, (c->h - 1) << 8);
    int x = xq >> 8, y = yq >> 8, fx = xq & 255, fy = yq & 255;
    int x1 = x < c->w - 1 ? x + 1 : x;
    int y1 = y < c->h - 1 ? y + 1 : y;
    const uint8_t* p00 = c->data + (y * c->w + x) * 3;
    const uint8_t* p10 = c->data + (y * c->w + x1) * 3;
    const uint8_t* p01 = c->data + (y1 * c->w + x) * 3;
    const uint8_t* p11 = c->data + (y1 * c->w + x1) * 3;
    int ifx = 256 - fx, ify = 256 - fy;
    *r = ((p00[0] * ifx + p10[0] * fx) * ify + (p01[0] * ifx + p11[0] * fx) * fy) >> 16;
    *g = ((p00[1] * ifx + p10[1] * fx) * ify + (p01[1] * ifx + p11[1] * fx) * fy) >> 16;
    *b = ((p00[2] * ifx + p10[2] * fx) * ify + (p01[2] * ifx + p11[2] * fx) * fy) >> 16;
}

// ---------------------------------------------------------------- resources

int sfx_res_parse(sfx_res_t* res, const uint8_t* blob, uint32_t size) {
    memset(res, 0, sizeof(*res));
    if (blob == NULL || size < 8 || memcmp(blob, "SFXR", 4) != 0) {
        return -1;
    }
    uint32_t n = blob[4] | (blob[5] << 8) | (blob[6] << 16) | ((uint32_t)blob[7] << 24);
    uint32_t pos = 8;
    for (uint32_t i = 0; i < n && res->count < SFX_MAX_CHUNKS; i++) {
        if (pos + 20 > size) {
            return -1;
        }
        const uint8_t* h = blob + pos;
        sfx_chunk_t* c = &res->chunks[res->count];
        memcpy(c->tag, h, 4);
        c->x = (int16_t)(h[4] | (h[5] << 8));
        c->y = (int16_t)(h[6] | (h[7] << 8));
        c->w = (int16_t)(h[8] | (h[9] << 8));
        c->h = (int16_t)(h[10] | (h[11] << 8));
        c->kind = h[12];
        c->size = h[16] | (h[17] << 8) | (h[18] << 16) | ((uint32_t)h[19] << 24);
        if (pos + 20 + c->size > size) {
            return -1;
        }
        c->data = blob + pos + 20;
        uint32_t need = (uint32_t)c->w * (uint32_t)c->h * (c->kind == SFX_RES_RGB888 ? 3U : c->kind == SFX_RES_PATCH ? 3U : 1U);
        if (c->size < need || c->x < 0 || c->y < 0 || c->x + c->w > SFX_W || c->y + c->h > SFX_H) {
            return -1;
        }
        res->count++;
        pos += 20 + c->size + ((4U - (c->size & 3U)) & 3U);
    }
    return 0;
}

const sfx_chunk_t* sfx_res_get(const sfx_res_t* res, const char* tag) {
    if (res == NULL) {
        return NULL;
    }
    for (int i = 0; i < res->count; i++) {
        if (memcmp(res->chunks[i].tag, tag, 4) == 0) {
            return &res->chunks[i];
        }
    }
    return NULL;
}

// ---------------------------------------------------------------- effects

// FIRE p: 0 amp_y(Q8 px) 1 amp_x(Q8 px) 2 freq(Q8 lattice/px) 3 speed(Q8 lattice/s) 4 flame base y
//         5 edge px 6 density variation(Q8) 7 sparks 8 spark_x0 9 spark_x1 10 spark_y 11 spark_rise
//         12 seed 13 ember variation(Q8) 14 tip dissipation per px of height(Q8)
// The flame layer (FEMI) is advected upwards over the flame-free plate (FPLT): tongues stretch,
// sway, split and break off at the top; the plate keeps the logs still, embers (FEMB) glow slowly.
static void fx_fire(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* P = sfx_res_get(res, "FPLT");
    const sfx_chunk_t* E = sfx_res_get(res, "FEMI");
    const sfx_chunk_t* M = sfx_res_get(res, "FEMB");
    if (P == NULL || E == NULL || M == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int f = p[2];
    uint32_t sp = (uint32_t)p[3], sp2 = sp * 3U / 4U, sp3 = sp * 5U / 4U;
    int off1 = (int)(((t / 1000U) * sp + (t % 1000U) * sp / 1000U) & 16383U);
    int off2 = (int)(((t / 1000U) * sp2 + (t % 1000U) * sp2 / 1000U) & 16383U);
    int off3 = (int)(((t / 1000U) * sp3 + (t % 1000U) * sp3 / 1000U) & 16383U);
    int eoff = (int)((t >> 4) & 16383U);
    int fl = fire_level(t);
    int x0 = maxi(e->rect.x0, P->x), x1 = mini(e->rect.x1, P->x + P->w);
    int y0 = maxi(e->rect.y0, P->y), y1 = mini(e->rect.y1, P->y + P->h);

    for (int y = y0; y < y1; y++) {
        int h = clampi(p[4] - y, 0, 96);
        int ay = (p[0] * (32 + h * 4)) >> 8;
        int ax = (p[1] * (16 + h * 4)) >> 8;
        int var = (p[6] * (64 + h * 3)) >> 8;
        int cut = (h * p[14]) >> 8;
        for (int x = x0; x < x1; x++) {
            int lx = x - P->x, ly = y - P->y, li = ly * P->w + lx;
            int d = mini(mini(x - x0, x1 - 1 - x), mini(y - y0, y1 - 1 - y));
            int we = d >= p[5] ? 256 : d * 256 / p[5];
            int w = (we * circle_weight(x, y)) >> 8;
            int pr = P->data[li * 3], pg = P->data[li * 3 + 1], pb = P->data[li * 3 + 2];
            int em = M->data[li];
            if (em > 0) {
                int n4 = noise_q8(x * 40, y * 40 + eoff);
                int eg = 256 + (((((n4 - 128) * p[13]) >> 7) * em) >> 8);
                pr = (pr * eg) >> 8;
                pg = (pg * eg) >> 8;
                pb = (pb * eg) >> 8;
            }
            int dx = 0, dy = 0, dens = 256;
            if (w > 0) {
                int n1 = noise_q8(x * f, y * f + off1);
                int n2 = noise_q8(x * f * 2 + 8192, y * f + off2);
                int n3 = noise_q8((x * f * 3) >> 1, ((y * f * 3) >> 1) + off3);
                dy = ((((n1 - 70) * ay) >> 8) * w) >> 8;
                dx = ((((n2 - 128) * ax) >> 7) * w) >> 8;
                dens = 256 + (((n3 - 128) * var) >> 7) - cut;
                dens = clampi((dens * fl) >> 8, 0, 420);
                dens = 256 + (((dens - 256) * w) >> 8);
            }
            int er, eg2, eb;
            sample888(E, (lx << 8) + dx, (ly << 8) + dy, &er, &eg2, &eb);
            fb[y * SFX_W + x] = pack(pr + ((er * dens) >> 8), pg + ((eg2 * dens) >> 8), pb + ((eb * dens) >> 8));
        }
    }

    // Sparks rising from the logs
    for (int i = 0; i < p[7]; i++) {
        uint32_t period = 1500U + hash2((uint32_t)p[12], (uint32_t)i) % 1200U;
        uint32_t tt = t + hash2((uint32_t)p[12] * 7U, (uint32_t)i) % period;
        uint32_t cyc = tt / period;
        int life = (int)((tt % period) * 256U / period);
        int sx = p[8] + (int)(hash2((uint32_t)p[12] + (uint32_t)i, cyc) % (uint32_t)(p[9] - p[8]));
        sx += ((osc(t + (uint32_t)i * 311U, 700) - 128) * 3) >> 8;
        int sy = p[10] - ((p[11] * life) >> 8);
        int a = life < 32 ? life * 7 : ((256 - life) * 230) >> 8;
        if (sx <= x0 + 1 || sx >= x1 - 2 || sy <= y0 + 1 || sy >= y1 - 2) {
            continue;
        }
        add_light(fb, sx, sy, 255, 170, 70, a);
        add_light(fb, sx + 1, sy, 255, 150, 60, a / 3);
        add_light(fb, sx, sy + 1, 255, 150, 60, a / 3);
    }
}

// FLOOR p: 0 follow fire level(Q8) 1 local variation(Q8) 2 freq(Q8) 3 horizon y 4 drift(Q8 lattice/s)
// Brightens / dims the warm reflections (weights in FLOR) with the fire; the variation pattern is
// stretched along the floor's depth (finer far away, streaks running towards the viewer).
static void fx_floor(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* C = sfx_res_get(res, "FLOR");
    if (C == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int dl = ((fire_level(t) - 256) * p[0]) >> 8;
    uint32_t sp = (uint32_t)p[4];
    int off = (int)(((t / 1000U) * sp + (t % 1000U) * sp / 1000U) & 16383U);
    int x0 = maxi(e->rect.x0, C->x), x1 = mini(e->rect.x1, C->x + C->w);
    int y0 = maxi(e->rect.y0, C->y), y1 = mini(e->rect.y1, C->y + C->h);
    for (int y = y0; y < y1; y++) {
        int dd = maxi(y - p[3], 8);
        for (int x = x0; x < x1; x++) {
            int wgt = C->data[(y - C->y) * C->w + (x - C->x)];
            if (wgt == 0) {
                continue;
            }
            int n = noise_q8((x * p[2] * 48) / dd + off, ((y * p[2]) >> 2) + (off >> 1));
            int g = 256 + (((dl + (((n - 128) * p[1]) >> 7)) * wgt) >> 8);
            int r, gg, b;
            unpack(base[y * SFX_W + x], &r, &gg, &b);
            fb[y * SFX_W + x] = pack((r * g) >> 8, (gg * g) >> 8, (b * g) >> 8);
        }
    }
}

// LAMP p: 0 cx 1 wick y 2 flame height 3 sway(Q8 px) 4 halo radius 5 halo variation(Q8) 6 seed 7 halo cy
static void fx_lamp(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* C = sfx_res_get(res, "LAMP");
    if (C == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int sway = ((noise_q8((int)(t & 16383U), p[6] << 8) - 128) * p[3]) >> 7;
    int lv = 256 + (((noise_q8((int)(((t * 3U) >> 1) & 16383U), (p[6] + 3) << 8) - 128) * p[5]) >> 7);
    int rr = p[4] * p[4];
    int x0 = maxi(e->rect.x0, C->x), x1 = mini(e->rect.x1, C->x + C->w);
    int y0 = maxi(e->rect.y0, C->y), y1 = mini(e->rect.y1, C->y + C->h);
    for (int y = y0; y < y1; y++) {
        int k = clampi((p[1] - y) * 256 / p[2], 0, 256);
        for (int x = x0; x < x1; x++) {
            int wgt = C->data[(y - C->y) * C->w + (x - C->x)];
            int ddx = x - p[0], ddy = y - p[7];
            if ((wgt == 0 || k == 0) && ddx * ddx + ddy * ddy >= rr) {
                continue;  // neither flame nor halo here: leave whatever is underneath
            }
            int r, g, b;
            if (wgt > 0 && k > 0) {
                sample(base, (x << 8) - ((((sway * k) >> 8) * wgt) >> 8), y << 8, &r, &g, &b);
            } else {
                unpack(base[y * SFX_W + x], &r, &g, &b);
            }
            int dx = x - p[0], dy = y - p[7];
            int r2 = dx * dx + dy * dy;
            if (r2 < rr) {
                int fall = 256 - r2 * 256 / rr;
                int heat = clampi(r - b, 0, 255);
                int gk = 256 + (((((lv - 256) * fall) >> 8) * heat) >> 8);
                r = (r * gk) >> 8;
                g = (g * gk) >> 8;
                b = (b * gk) >> 8;
            }
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// GLOW p: 0 cx 1 cy 2 radius 3 amp(Q8) 4 seed
static void fx_glow(const sfx_effect_t* e, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    const sfx_rect_t* rc = &e->rect;
    int n = noise_q8((int)(t & 16383U), p[4] << 8) * 2 + noise_q8((int)((t * 3U) & 16383U), (p[4] + 5) << 8);
    int g = 256 + (((n / 3 - 128) * p[3]) >> 7);
    int rr = p[2] * p[2];
    for (int y = rc->y0; y < rc->y1; y++) {
        for (int x = rc->x0; x < rc->x1; x++) {
            int dx = x - p[0], dy = y - p[1];
            int r2 = dx * dx + dy * dy;
            if (r2 >= rr) {
                continue;
            }
            int fall = 256 - r2 * 256 / rr;
            int r, gg, b;
            unpack(base[y * SFX_W + x], &r, &gg, &b);
            int heat = clampi(r - b, 0, 255);
            int k = 256 + (((((g - 256) * fall) >> 8) * heat) >> 8);
            fb[y * SFX_W + x] = pack((r * k) >> 8, (gg * k) >> 8, (b * k) >> 8);
        }
    }
}

// BREATH p: 0 floor_y 1 back_y 2 top_fade 3 amp(Q8 px) 4 period_ms 5 xa 6 xb 7 xc 8 xd
//           9 yawn start 10 yawn length 11 yawn gain(Q8) 12 deep start 13 deep length 14 deep gain(Q8)
// Only the back and tail move; the head, the front paws and the floor contact stay put.
static void fx_breath(const sfx_effect_t* e, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    const sfx_rect_t* rc = &e->rect;
    int amp = (p[3] * osc(t, (uint32_t)p[4])) >> 8;
    if (p[10] > 0 && t >= (uint32_t)p[9] && t < (uint32_t)(p[9] + p[10])) {
        amp = maxi(amp, (((p[3] * p[11]) >> 8) * osc(t - (uint32_t)p[9], (uint32_t)p[10])) >> 8);
    }
    if (p[13] > 0 && t >= (uint32_t)p[12] && t < (uint32_t)(p[12] + p[13])) {
        amp = maxi(amp, (((p[3] * p[14]) >> 8) * osc(t - (uint32_t)p[12], (uint32_t)p[13])) >> 8);
    }
    for (int y = rc->y0; y < rc->y1; y++) {
        int hy;
        if (y >= p[0]) {
            hy = 0;
        } else if (y >= p[1]) {
            hy = (p[0] - y) * 256 / (p[0] - p[1]);
        } else {
            hy = 256 - ramp(p[1] - y, 0, p[2]);
        }
        if (hy == 0) {
            continue;
        }
        for (int x = rc->x0; x < rc->x1; x++) {
            int wx = (ramp(x, p[5], p[6]) * (256 - ramp(x, p[7], p[8]))) >> 8;
            int d = (((amp * wx) >> 8) * hy) >> 8;
            if (d == 0) {
                continue;
            }
            int r, g, b;
            sample(base, x << 8, (y << 8) + d, &r, &g, &b);
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// BEND p: 0 px 1 py 2 tx 3 ty 4 max_angle(Q16 rad) 5 slot 6 dur 7 seed 8 v_in 9 v_out
//         10 u_in0 11 u_in1 12 u_out0 13 u_out1 (u in Q8 of the base->tip length) 14 wave period ms
//         15 first allowed time (ms)
static void fx_bend(const sfx_effect_t* e, const uint16_t* base, uint16_t* fb, int tau) {
    const int32_t* p = e->p;
    const sfx_rect_t* rc = &e->rect;
    int env = (p[6] - tau) * 256 / p[6];
    int wave = isin(tau * 1024 / p[14]);
    int theta = (((p[4] * env) >> 8) * wave) >> 8;
    int ax = p[2] - p[0], ay = p[3] - p[1];
    int l2 = ax * ax + ay * ay;
    int len = isqrt(l2);
    for (int y = rc->y0; y < rc->y1; y++) {
        for (int x = rc->x0; x < rc->x1; x++) {
            int dx = x - p[0], dy = y - p[1];
            int u = (dx * ax + dy * ay) * 256 / l2;
            int cr = dx * ay - dy * ax;
            int v = (cr < 0 ? -cr : cr) * 256 / len;
            int wu = (ramp(u, p[10], p[11]) * (256 - ramp(u, p[12], p[13]))) >> 8;
            int wv = 256 - ramp(v, p[8] << 8, p[9] << 8);
            int w = (wu * wv) >> 8;
            if (w == 0) {
                continue;
            }
            int th = (theta * w) >> 8;
            int c2 = (th * th) >> 17;
            int sxq = (p[0] << 8) + (dx << 8) + ((th * dy) >> 8) - ((c2 * dx) >> 8);
            int syq = (p[1] << 8) + (dy << 8) - ((th * dx) >> 8) - ((c2 * dy) >> 8);
            int r, g, b;
            sample(base, sxq, syq, &r, &g, &b);
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// FACE p: 0 end of the timeline (ms). Face states are whole aligned local frames (old features
// already cleared in the patch); a state is shown as-is, never blended with another state.
static int face_state(const sfx_effect_t* e, uint32_t t, int* eye, int* mouth) {
    *eye = 0;
    *mouth = 0;
    if (t >= (uint32_t)e->p[0]) {
        return 0;
    }
    for (int i = 0; i < e->key_count; i++) {
        if (e->keys[i].t_ms <= t) {
            *eye = e->keys[i].eye;
            *mouth = e->keys[i].mouth;
        }
    }
    return *eye != 0 || *mouth != 0;
}

static void draw_patch(const sfx_chunk_t* c, uint16_t* fb) {
    if (c == NULL || c->kind != SFX_RES_PATCH) {
        return;
    }
    const uint8_t* mask = c->data;
    const uint8_t* pix = c->data + c->w * c->h;
    for (int y = 0; y < c->h; y++) {
        for (int x = 0; x < c->w; x++) {
            int i = y * c->w + x;
            if (mask[i]) {
                fb[(c->y + y) * SFX_W + c->x + x] = (uint16_t)(pix[i * 2] | (pix[i * 2 + 1] << 8));
            }
        }
    }
}

static void fx_face(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    int eye, mouth;
    if (!face_state(e, t, &eye, &mouth)) {
        return;
    }
    char tag[5] = "EYE0";
    if (eye > 0) {
        tag[3] = (char)('0' + eye);
        draw_patch(sfx_res_get(res, tag), fb);
    }
    if (mouth > 0) {
        memcpy(tag, "MOU0", 4);
        tag[3] = (char)('0' + mouth);
        draw_patch(sfx_res_get(res, tag), fb);
    }
}

// How much a base pixel looks like night sky (bluish, not black), 0..256
static int skyness(const uint16_t* base, int x, int y) {
    int r, g, b;
    unpack(base[y * SFX_W + x], &r, &g, &b);
    int s = clampi((b - r - 12) * 10, 0, 256);
    int lum = clampi((b - 34) * 12, 0, 256);
    return (((s * lum) >> 8) * circle_weight(x, y)) >> 8;
}

static void draw_star(const uint16_t* base, uint16_t* fb, const sfx_star_t* s, uint32_t t) {
    int o = osc(t + s->phase_ms, s->period_ms);
    int a = (s->peak * ((o * o) >> 8)) >> 8;
    static const int kw[3][3] = {{40, 110, 40}, {110, 256, 110}, {40, 110, 40}};
    for (int j = -1; j <= 1; j++) {
        for (int i = -1; i <= 1; i++) {
            int x = s->x + i, y = s->y + j;
            int k = (((a * kw[j + 1][i + 1]) >> 8) * skyness(base, x, y)) >> 8;
            add_light(fb, x, y, 225, 232, 255, k);
        }
    }
}

// SKY p: 0 meteor slot 1 dur 2 seed 3 len px 4 speed px/s 5 dir_x(Q8) 6 dir_y(Q8)
//        7 x_min 8 x_max 9 y_min 10 y_max 11 1 = one meteor at the start of every slot (else random)
static void fx_sky(const sfx_effect_t* e, const uint16_t* base, uint16_t* fb, uint32_t t, int tau, uint32_t ev) {
    const int32_t* p = e->p;
    const sfx_rect_t* rc = &e->rect;
    for (int i = 0; i < e->star_count; i++) {
        draw_star(base, fb, &e->stars[i], t);
    }
    if (tau < 0) {
        return;
    }
    int sx = p[7] + (int)(hash2((uint32_t)p[2] + 1U, ev) % (uint32_t)(p[8] - p[7]));
    int sy = p[9] + (int)(hash2((uint32_t)p[2] + 2U, ev) % (uint32_t)(p[10] - p[9]));
    int am = tau < 120 ? tau * 256 / 120 : (tau > p[1] - 300 ? (p[1] - tau) * 256 / 300 : 256);
    int travel = p[4] * tau / 1000;
    int hx = (sx << 8) + p[5] * travel, hy = (sy << 8) + p[6] * travel;
    int len = p[3];
    int ex = (hx - p[5] * len) >> 8, ey = (hy - p[6] * len) >> 8;
    int bx0 = clampi(mini(ex, hx >> 8) - 2, rc->x0, rc->x1);
    int bx1 = clampi(maxi(ex, hx >> 8) + 3, rc->x0, rc->x1);
    int by0 = clampi(mini(ey, hy >> 8) - 2, rc->y0, rc->y1);
    int by1 = clampi(maxi(ey, hy >> 8) + 3, rc->y0, rc->y1);
    for (int y = by0; y < by1; y++) {
        for (int x = bx0; x < bx1; x++) {
            int dx = (x << 8) - hx, dy = (y << 8) - hy;
            int s = -((dx * p[5] + dy * p[6]) >> 8);
            int q = (dx * p[6] - dy * p[5]) >> 8;
            if (q < 0) {
                q = -q;
            }
            if (s < -256 || s > (len << 8) || q >= 320) {
                continue;
            }
            int wq = 256 - q * 256 / 320;
            int ws = s < 0 ? 256 + s : ((len << 8) - s) / len;
            ws = (ws * ws) >> 8;
            int a = (((((am * ws) >> 8) * wq) >> 8) * skyness(base, x, y)) >> 8;
            add_light(fb, x, y, 235, 240, 255, a);
        }
    }
}

// Bilinear sample of a U8 chunk at screen Q8 coordinates (clamped to the chunk), 0..255
static int sample8(const sfx_chunk_t* c, int xq, int yq) {
    xq = clampi(xq - (c->x << 8), 0, (c->w - 1) << 8);
    yq = clampi(yq - (c->y << 8), 0, (c->h - 1) << 8);
    int x = xq >> 8, y = yq >> 8, fx = xq & 255, fy = yq & 255;
    int x1 = x < c->w - 1 ? x + 1 : x;
    int y1 = y < c->h - 1 ? y + 1 : y;
    const uint8_t* d = c->data;
    int a = d[y * c->w + x] * (256 - fx) + d[y * c->w + x1] * fx;
    int b = d[y1 * c->w + x] * (256 - fx) + d[y1 * c->w + x1] * fx;
    return (a * (256 - fy) + b * fy) >> 16;
}

// U8 chunk value at a screen pixel, 0 outside the chunk
static int value8(const sfx_chunk_t* c, int x, int y) {
    if (x < c->x || y < c->y || x >= c->x + c->w || y >= c->y + c->h) {
        return 0;
    }
    return c->data[(y - c->y) * c->w + (x - c->x)];
}

// Colour of a foreground layer pixel, recovered from the picture: pic = under * (1 - a) + layer * a.
// Compositing the layer back over `under` at rest therefore gives the picture exactly.
static void unmix(int a, int pr, int pg, int pb, int ur, int ug, int ub, int* r, int* g, int* b) {
    if (a < 24) {
        *r = pr;
        *g = pg;
        *b = pb;
        return;
    }
    *r = clampi((pr * 256 - ur * (256 - a)) / a, 0, 255);
    *g = clampi((pg * 256 - ug * (256 - a)) / a, 0, 255);
    *b = clampi((pb * 256 - ub * (256 - a)) / a, 0, 255);
}

static int scroll(uint32_t t, uint32_t speed) {
    return (int)(((t / 1000U) * speed + (t % 1000U) * speed / 1000U) & 16383U);
}

// WATER p: 0 horizon y 1 shore y 2 amp far(Q8 px) 3 amp near 4 freq far(Q8) 5 freq near 6 speed towards
//          the shore(Q8 lattice/s) 7 glint variation(Q8) 8 glint brightness threshold 9 glint drift(Q8/s)
//          10 sideways flow towards -x (Q8 lattice/s)
// Only pixels of the water mask (WMSK) move, and only take colour from other water pixels, so the
// cat, the sand, the rocks and the lamp never get water pulled into them.
static void fx_water(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* W = sfx_res_get(res, "WMSK");
    if (W == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int off = scroll(t, (uint32_t)p[6]);
    int off3 = scroll(t, (uint32_t)p[9]);
    int offx = scroll(t, (uint32_t)p[10]);   // sideways flow (towards -x), 0 for none
    int x0 = maxi(e->rect.x0, W->x), x1 = mini(e->rect.x1, W->x + W->w);
    int y0 = maxi(e->rect.y0, W->y), y1 = mini(e->rect.y1, W->y + W->h);
    for (int y = y0; y < y1; y++) {
        int k = clampi((y - p[0]) * 256 / (p[1] - p[0]), 0, 256);
        int amp = p[2] + (((p[3] - p[2]) * k) >> 8);
        int f = p[4] + (((p[5] - p[4]) * k) >> 8);
        for (int x = x0; x < x1; x++) {
            int w = W->data[(y - W->y) * W->w + (x - W->x)];
            if (w == 0) {
                continue;
            }
            int n1 = noise_q8(((x * f) >> 1) + offx, y * f * 2 - off + 16384);
            int n2 = noise_q8(((x * f) >> 1) + 8192 + offx, y * f * 2 - off + 20480);
            int dx = ((((n1 - 128) * amp) >> 7) * w) >> 8;
            int dy = ((((n2 - 128) * amp) >> 9) * w) >> 8;
            if (value8(W, x + ((dx + 128) >> 8), y + ((dy + 128) >> 8)) < 128) {
                dx = dy = 0;  // never borrow colour from the cat / sand / rocks
            }
            int r, g, b;
            sample(base, (x << 8) + dx, (y << 8) + dy, &r, &g, &b);
            int l = (r * 77 + g * 150 + b * 29) >> 8;
            if (l > p[8]) {
                // moonlight and foam glints: a drifting pattern breaks them up and lets them reform
                int n3 = noise_q8(x * f + off3, y * f * 3 - off + 12288);
                int gl = 256 + (((((n3 - 128) * p[7]) >> 7) * mini(256, (l - p[8]) * 8)) >> 8);
                gl = 256 + (((gl - 256) * w) >> 8);
                r = (r * gl) >> 8;
                g = (g * gl) >> 8;
                b = (b * gl) >> 8;
            }
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// SURF p: 0 period ms 1 delay ms per px along the shore 2 run-up(Q8 px) 3 spread(Q8) 4 seed 5 front freq(Q8)
//         6 dissolve(0..255) 7 lowest foam at the start / end of a cycle(Q8)
// The foam crests (SFOM alpha, colour recovered from the picture) ride over the shore water with the crests removed
// (SPLT): each cycle they form, run up the beach while spreading, draw back and dissolve.
static void fx_surf(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* P = sfx_res_get(res, "SPLT");
    const sfx_chunk_t* F = sfx_res_get(res, "SFOM");
    const sfx_chunk_t* H = sfx_res_get(res, "SHOL");
    const sfx_chunk_t* W = sfx_res_get(res, "WMSK");
    if (P == NULL || F == NULL || H == NULL || W == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const uint32_t period = (uint32_t)p[0];
    int x0 = maxi(e->rect.x0, P->x), x1 = mini(e->rect.x1, P->x + P->w);
    int y0 = maxi(e->rect.y0, P->y), y1 = mini(e->rect.y1, P->y + P->h);
    for (int x = x0; x < x1; x++) {
        uint32_t tt = t + (uint32_t)(x * p[1]);
        uint32_t cyc = tt / period;
        int u = (int)((tt % period) * 256U / period);
        int a;
        if (u < 115) {
            int s = u * 256 / 115;
            a = (s * s * (768 - 2 * s)) >> 16;
        } else if (u < 154) {
            a = 256;
        } else {
            int s = (255 - u) * 256 / 101;
            a = (s * s * (768 - 2 * s)) >> 16;
        }
        int life = u < 77 ? p[7] + ((256 - p[7]) * u) / 77 : (u < 154 ? 256 : 256 - ((256 - p[7]) * (u - 154)) / 101);
        int thr = u > 154 ? ((u - 154) * p[6]) / 101 : 0;
        int nf = noise_q8(x * p[5], (int)((cyc * 1024U + (uint32_t)p[4] * 256U) & 16383U));
        int run = (((a * p[2]) >> 8) * (160 + ((nf - 128) * 3) / 4)) >> 8;   // irregular front
        int stretch = 256 + ((a * p[3]) >> 8);
        for (int y = y0; y < y1; y++) {
            int wm = value8(W, x, y);
            if (wm == 0) {
                continue;
            }
            int dk = (y - y0) * 256 / (y1 - y0);
            int sh = (run * (96 + ((dk * 160) >> 8))) >> 8;
            int syq = (y0 << 8) + ((((y - y0) << 8) - sh) * 256) / stretch;
            int fa = sample8(F, x << 8, syq);
            const int a0 = fa;
            if (fa > 0) {
                int nd = noise_q8(x * 24, y * 48 + (int)((cyc * 512U) & 16383U));
                int dv = clampi((nd - thr) * 4 + 128, 0, 256);
                fa = (((((fa * life) >> 8) * dv) >> 8) * wm) >> 8;
            }
            int li = (y - P->y) * P->w + (x - P->x);
            int ur, ug, ub;
            int cr = 0, cg = 0, cb = 0;  // what the layers do not explain at rest (added back below)
            if (H->data[li] > 0) {
                ur = P->data[li * 3];
                ug = P->data[li * 3 + 1];
                ub = P->data[li * 3 + 2];
                int ad = F->data[li], br, bg, bb, dr, dg, db;
                unpack(base[y * SFX_W + x], &br, &bg, &bb);
                unmix(ad, br, bg, bb, ur, ug, ub, &dr, &dg, &db);
                cr = br - (ur + (((dr - ur) * ad) >> 8));
                cg = bg - (ug + (((dg - ug) * ad) >> 8));
                cb = bb - (ub + (((db - ub) * ad) >> 8));
            } else if (fa == 0) {
                continue;  // nothing of the surf here: keep the rippled water underneath
            } else {
                unpack(fb[y * SFX_W + x], &ur, &ug, &ub);
            }
            int r = ur, g = ug, b = ub;
            if (fa > 0) {
                int pr, pg, pb, qr, qg, qb, fr, fg, fbb;
                sample(base, x << 8, syq, &pr, &pg, &pb);
                const int sy = clampi((syq + 128) >> 8, P->y, P->y + P->h - 1);
                if (H->data[(sy - P->y) * P->w + (x - P->x)] > 0) {
                    sample888(P, (x - P->x) << 8, syq - (P->y << 8), &qr, &qg, &qb);
                } else {
                    qr = pr;
                    qg = pg;
                    qb = pb;
                }
                unmix(a0, pr, pg, pb, qr, qg, qb, &fr, &fg, &fbb);
                r = ur + (((fr - ur) * fa) >> 8);
                g = ug + (((fg - ug) * fa) >> 8);
                b = ub + (((fbb - ub) * fa) >> 8);
            }
            fb[y * SFX_W + x] = pack(r + cr, g + cg, b + cb);
        }
    }
}

// SWAY p: 0 resource prefix ('P', 'G', ...) 1 period ms 2 delay ms per px (neighbouring leaves out of
//         step) 3 sway x(Q8 px) 4 dip y(Q8 px) 5 gusts(Q8) 6 seed
// The plant layer (colour recovered from the picture, alpha <X>ALP) is bent over a plate without it (<X>PLT); <X>WGT is
// 0 at stems / roots and 255 at the tips.
static void fx_sway(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    char tag[5] = {(char)p[0], 'P', 'L', 'T', 0};
    const sfx_chunk_t* P = sfx_res_get(res, tag);
    tag[1] = 'A'; tag[2] = 'L'; tag[3] = 'P';
    const sfx_chunk_t* A = sfx_res_get(res, tag);
    tag[1] = 'W'; tag[2] = 'G'; tag[3] = 'T';
    const sfx_chunk_t* G = sfx_res_get(res, tag);
    if (P == NULL || A == NULL || G == NULL) {
        return;
    }
    int gust = (((noise_q8((int)((t >> 2) & 16383U), p[6] << 8) - 128) * p[5]) >> 7);
    int x0 = maxi(e->rect.x0, P->x), x1 = mini(e->rect.x1, P->x + P->w);
    int y0 = maxi(e->rect.y0, P->y), y1 = mini(e->rect.y1, P->y + P->h);
    for (int x = x0; x < x1; x++) {
        uint32_t tt = t + (uint32_t)(x * p[2]);
        int sv = isin((int)((tt % (uint32_t)p[1]) * 1024U / (uint32_t)p[1])) + gust;
        int svx = (sv * p[3]) >> 8;
        int svy = ((sv < 0 ? -sv : sv) * p[4]) >> 8;
        for (int y = y0; y < y1; y++) {
            int li = (y - P->y) * P->w + (x - P->x);
            int wg = G->data[li];
            int sxq = (x << 8) - ((svx * wg) >> 8);
            int syq = (y << 8) - ((svy * wg) >> 8);
            int pa = sample8(A, sxq, syq);
            if (pa == 0 && A->data[li] == 0) {
                continue;  // neither the plant nor its plate here: the picture as it is
            }
            int ur = P->data[li * 3], ug = P->data[li * 3 + 1], ub = P->data[li * 3 + 2];
            int r = ur, g = ug, b = ub;
            if (pa > 0) {
                int pr, pg, pb, qr, qg, qb, lr, lg, lb;
                sample(base, sxq, syq, &pr, &pg, &pb);
                sample888(P, sxq - (P->x << 8), syq - (P->y << 8), &qr, &qg, &qb);
                unmix(pa, pr, pg, pb, qr, qg, qb, &lr, &lg, &lb);
                r = ur + (((lr - ur) * pa) >> 8);
                g = ug + (((lg - ug) * pa) >> 8);
                b = ub + (((lb - ub) * pa) >> 8);
            }
            // add back what the layers do not explain at rest, so an unmoved plant is the picture
            int ad = A->data[li], br, bg, bb, dr, dg, db;
            unpack(base[y * SFX_W + x], &br, &bg, &bb);
            unmix(ad, br, bg, bb, ur, ug, ub, &dr, &dg, &db);
            r += br - (ur + (((dr - ur) * ad) >> 8));
            g += bg - (ug + (((dg - ug) * ad) >> 8));
            b += bb - (ub + (((db - ub) * ad) >> 8));
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// CURTAIN p: 0 sway(Q8 px) 1 period ms 2 wave delay per row (1/1024 turn) 3 y where the sway starts
//            4 y of full sway 5 side fade px 6 seed
// The fabric (CCLN: curtain with the objects in front painted out) is shifted sideways, more towards
// the hem; objects in front (CFRT) keep their pixels. Only the change is added to the picture, so
// a curtain at rest is exactly the picture.
static void fx_curtain(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* C = sfx_res_get(res, "CCLN");
    const sfx_chunk_t* F = sfx_res_get(res, "CFRT");
    if (C == NULL || F == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int ph0 = (int)((t % (uint32_t)p[1]) * 1024U / (uint32_t)p[1]);
    int gust = noise_q8((int)((t >> 3) & 16383U), p[6] << 8) - 128;
    int x0 = C->x, x1 = C->x + C->w, y0 = C->y, y1 = C->y + C->h;
    for (int y = y0; y < y1; y++) {
        int wy = ramp(y, p[3], p[4]);
        if (wy == 0) {
            continue;
        }
        int sv = isin((ph0 - y * p[2]) & 1023) + ((gust * 3) >> 2);
        int dx = (((sv * p[0]) >> 8) * wy) >> 8;
        for (int x = x0; x < x1; x++) {
            int wx = mini(ramp(x - x0, 0, p[5]), ramp(x1 - 1 - x, 0, p[5]));
            int dxq = (dx * wx) >> 8;
            int li = (y - y0) * C->w + (x - x0);
            int fa = F->data[li];
            if (dxq == 0 || fa == 255) {
                continue;
            }
            int sr, sg, sb;
            sample888(C, ((x - x0) << 8) - dxq, (y - y0) << 8, &sr, &sg, &sb);
            const uint8_t* c = C->data + li * 3;
            int k = 256 - fa;
            int r, g, b;
            unpack(base[y * SFX_W + x], &r, &g, &b);
            fb[y * SFX_W + x] = pack(r + (((sr - c[0]) * k) >> 8), g + (((sg - c[1]) * k) >> 8), b + (((sb - c[2]) * k) >> 8));
        }
    }
}

// HALO p: 0 cx 1 cy 2 inner radius (the lamp: unchanged) 3 outer radius 4 variation(Q8) 5 speed(Q8/s) 6 seed
// Slowly brightens / dims the warm-lit pixels in a ring around the lamp (works on the current frame).
static void fx_halo(const sfx_effect_t* e, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    int n = noise_q8(scroll(t, (uint32_t)p[5]), p[6] << 8);
    int g = 256 + (((n - 128) * p[4]) >> 7);
    int ri = p[2], ro = p[3];
    for (int y = maxi(e->rect.y0, p[1] - ro); y < mini(e->rect.y1, p[1] + ro); y++) {
        for (int x = maxi(e->rect.x0, p[0] - ro); x < mini(e->rect.x1, p[0] + ro); x++) {
            int dx = x - p[0], dy = y - p[1];
            int d = isqrt(dx * dx + dy * dy);
            if (d <= ri || d >= ro) {
                continue;
            }
            int fall = mini(ramp(d, ri, ri + 10), 256 - ramp(d, ri + 10, ro));
            int r, gg, b;
            unpack(fb[y * SFX_W + x], &r, &gg, &b);
            int heat = clampi(r - b, 0, 255);
            int k = 256 + (((((g - 256) * fall) >> 8) * heat) >> 8);
            fb[y * SFX_W + x] = pack((r * k) >> 8, (gg * k) >> 8, (b * k) >> 8);
        }
    }
}

// CLOUD p: 0 drift(Q8 px) 1 period ms 2..4 cloud tint r g b(Q8) 5 storage scale (shift)
//        6 mode: 0 back and forth, 1 keep drifting 7 speed for mode 1 (Q8 px/s) 8 1 = drift right
// The clouds' light above the clear sky (CEMI) slides slowly back and forth; only the difference
// is added, and only on open sky (CSKY), so the moon and the window frame stay exactly as painted.
// If CBAS is there, it is the cloud light as painted and CEMI is a seamless version of it to move.
static void fx_cloud(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* C = sfx_res_get(res, "CEMI");
    const sfx_chunk_t* K = sfx_res_get(res, "CSKY");
    const sfx_chunk_t* B = sfx_res_get(res, "CBAS");   // optional: the clouds as painted, if CEMI differs
    if (C == NULL || K == NULL) {
        return;
    }
    const uint8_t* rest = B != NULL ? B->data : C->data;
    const int32_t* p = e->p;
    int dx = (isin((int)((t % (uint32_t)p[1]) * 1024U / (uint32_t)p[1])) * p[0]) >> 8;
    const uint32_t span = (uint32_t)C->w << 8;
    uint32_t scrollq = 0;
    if (p[6] == 1) {
        // continuous drift to the left; the cloud field wraps round (its ends are faded out)
        const uint32_t sp = (uint32_t)p[7];
        scrollq = ((t / 1000U) % span * sp + (t % 1000U) * sp / 1000U) % span;
    }
    for (int y = C->y; y < C->y + C->h; y++) {
        for (int x = C->x; x < C->x + C->w; x++) {
            int li = (y - C->y) * C->w + (x - C->x);
            int sky = K->data[li];
            if (sky == 0) {
                continue;
            }
            int es;
            if (p[6] == 1) {
                // p8 = 1: drift right (the field comes from further left), else left
                const uint32_t sxq = (((uint32_t)(x - C->x) << 8) + (e->p[8] == 1 ? span - scrollq : scrollq)) % span;
                const int sx = (int)(sxq >> 8), fx = (int)(sxq & 255);
                const int sx1 = (sx + 1) % C->w;
                const uint8_t* row = C->data + (y - C->y) * C->w;
                es = (row[sx] * (256 - fx) + row[sx1] * fx) >> 8;
            } else {
                es = sample8(C, (x << 8) - dx, y << 8);
            }
            int d = (((es - rest[li]) * sky) >> 8);
            if (d == 0) {
                continue;
            }
            int r, g, b;
            unpack(base[y * SFX_W + x], &r, &g, &b);
            fb[y * SFX_W + x] = pack(r + (((d * p[2]) >> 8) >> p[5]), g + (((d * p[3]) >> 8) >> p[5]), b + (((d * p[4]) >> 8) >> p[5]));
        }
    }
}

// PURR p: 0 cx 1 cy 2 rx 3 ry 4 amp(Q8 px) 5 ms per envelope value 6 start ms 7 fade-in ms
// The chest swells by a fraction of a pixel with the purr's smoothed loudness (PENV). Nothing else
// moves: the head and the mouth are outside the ellipse.
static void fx_purr(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t,
                    int32_t audio_ms) {
    const sfx_chunk_t* E = sfx_res_get(res, "PENV");
    const int32_t* p = e->p;
    if (E == NULL || t < (uint32_t)p[6]) {
        return;
    }
    const uint32_t n = (uint32_t)E->w * (uint32_t)E->h;
    const uint32_t at = audio_ms >= 0 ? (uint32_t)audio_ms : t;
    const uint32_t pos = (at % (n * (uint32_t)p[5])) * 256U / (uint32_t)p[5];   // Q8 sample index
    const uint32_t i0 = pos >> 8, i1 = (i0 + 1) % n;
    int env = (E->data[i0] * (256 - (int)(pos & 255)) + E->data[i1] * (int)(pos & 255)) >> 8;
    const uint32_t since = t - (uint32_t)p[6];
    const int fade = since >= (uint32_t)p[7] ? 256 : (int)(since * 256U / (uint32_t)p[7]);
    int k = (((p[4] * env) >> 8) * fade) >> 8;
    for (int y = e->rect.y0; y < e->rect.y1; y++) {
        for (int x = e->rect.x0; x < e->rect.x1; x++) {
            int dx = x - p[0], dy = y - p[1];
            int r2 = dx * dx * 256 / (p[2] * p[2]) + dy * dy * 256 / (p[3] * p[3]);
            if (r2 >= 256) {
                continue;
            }
            int w = ((256 - r2) * (256 - r2)) >> 8;
            int kw = (k * w) >> 8;
            int sxq = (x << 8) - (dx * kw) / p[2];
            int syq = (y << 8) - (dy * kw) / p[3];
            int r, g, b;
            sample(base, sxq, syq, &r, &g, &b);
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// 0..256 ease in / hold / ease out over [a, a+in) [.. b) [b, b+out)
static int pose_env(int u, int a, int in, int b, int out) {
    int s;
    if (u < a || u >= b + out) {
        return 0;
    }
    if (u < a + in) {
        s = (u - a) * 256 / in;
    } else if (u < b) {
        return 256;
    } else {
        s = (b + out - u) * 256 / out;
    }
    return (s * s * (768 - 2 * s)) >> 16;
}

// Soft ellipse weight: 256 inside 0.7 of the radii, 0 beyond 1.3
static int ellipse_w(int x, int y, int cx, int cy, int rx, int ry) {
    int r2 = ((x - cx) * (x - cx) * 256) / (rx * rx) + ((y - cy) * (y - cy) * 256) / (ry * ry);  // Q8 of r^2
    int r = isqrt(r2 * 256);                                                                    // Q8 of r
    return 256 - ramp(r, 179, 333);
}

// PERSON p: 0 neck x 1 neck y 2 head cx 3 head cy 4 head rx 5 head ry 6 shoulder cx 7 shoulder cy 8 shoulder rx
//           9 shoulder ry 10 nod(Q16 rad) 11 head turn(Q8 px, sign = side) 12 shoulder lift(Q8 px)
//           13 period ms 14 offset ms 15 resource prefix ('M', 'W')
// Each third of the period starts with one movement (nod 1.4 s, head turn 1.3 s, shoulders 1.05 s),
// then the person keeps still until the next one.
// The person layer (<X>ALP, colour recovered from the picture) moves over the background with the
// person painted out (<X>PLT), so nothing of the old outline stays behind. The body never slides.
static void fx_person(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    char tag[5] = {(char)p[15], 'P', 'L', 'T', 0};
    const sfx_chunk_t* P = sfx_res_get(res, tag);
    tag[1] = 'A'; tag[2] = 'L'; tag[3] = 'P';
    const sfx_chunk_t* A = sfx_res_get(res, tag);
    if (P == NULL || A == NULL) {
        return;
    }
    int u = (int)((t + (uint32_t)p[14]) % (uint32_t)p[13]);
    int slot = p[13] / 3;   // one movement at the start of each third of the period, then stillness
    int nod = pose_env(u, 0, 500, 900, 500);
    int turn = pose_env(u, slot, 500, slot + 800, 500);
    int lift = pose_env(u, 2 * slot, 450, 2 * slot + 600, 450);
    if (nod == 0 && turn == 0 && lift == 0) {
        return;   // a pause: the picture as it is
    }
    int theta = (p[10] * nod) >> 8;
    int tx = (p[11] * turn) >> 8;
    int ly = (p[12] * lift) >> 8;
    for (int y = P->y; y < P->y + P->h; y++) {
        for (int x = P->x; x < P->x + P->w; x++) {
            int li = (y - P->y) * P->w + (x - P->x);
            int wh = ellipse_w(x, y, p[2], p[3], p[4], p[5]);
            int ws = ellipse_w(x, y, p[6], p[7], p[8], p[9]);
            // head: tilt around the neck, the face inside the outline turns a little
            int th = (theta * wh) >> 8;
            int c2 = (th * th) >> 17;
            int dx = x - p[0], dy = y - p[1];
            int sxq = (x << 8) + ((th * dy) >> 8) - ((c2 * dx) >> 8);
            int syq = (y << 8) - ((th * dx) >> 8) - ((c2 * dy) >> 8);
            int hx = x - p[2], hy = y - p[3];
            int inner = 256 - clampi((hx * hx * 256) / (p[4] * p[4]) + (hy * hy * 256) / (p[5] * p[5]), 0, 256);
            sxq -= (tx * inner) >> 8;
            // shoulders rise and settle (and the head with them)
            syq += (ly * maxi(ws, wh)) >> 8;
            int pa = sample8(A, sxq, syq);
            if (pa == 0 && A->data[li] == 0) {
                continue;
            }
            int ur = P->data[li * 3], ug = P->data[li * 3 + 1], ub = P->data[li * 3 + 2];
            int r = ur, g = ug, b = ub;
            if (pa > 0) {
                int pr, pg, pb, qr, qg, qb, lr, lg, lb;
                sample(base, sxq, syq, &pr, &pg, &pb);
                sample888(P, sxq - (P->x << 8), syq - (P->y << 8), &qr, &qg, &qb);
                unmix(pa, pr, pg, pb, qr, qg, qb, &lr, &lg, &lb);
                r = ur + (((lr - ur) * pa) >> 8);
                g = ug + (((lg - ug) * pa) >> 8);
                b = ub + (((lb - ub) * pa) >> 8);
            }
            int ad = A->data[li], br, bg, bb, drr, dgg, dbb;
            unpack(base[y * SFX_W + x], &br, &bg, &bb);
            unmix(ad, br, bg, bb, ur, ug, ub, &drr, &dgg, &dbb);
            r += br - (ur + (((drr - ur) * ad) >> 8));
            g += bg - (ug + (((dgg - ug) * ad) >> 8));
            b += bb - (ub + (((dbb - ub) * ad) >> 8));
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// STEAM p: 0 rise speed(Q8 lattice/s) 1 freq(Q8) 2 bend(Q8 px) 3 cup rim y 4 density(Q8) 5..7 tint r g b
//          8 seed
// The painted steam is replaced: VPLT is the background without it, VSTR says where steam may be
// and how dense. Thin filaments of a noise field drift upwards through that area, bending more the
// higher they get, so the steam keeps rising, curling, thinning out and vanishing.
static void fx_steam(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* P = sfx_res_get(res, "VPLT");
    const sfx_chunk_t* S = sfx_res_get(res, "VSTR");
    if (P == NULL || S == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int rise = scroll(t, (uint32_t)p[0]);
    int sway = scroll(t, (uint32_t)p[0] / 4U);
    int breath = 200 + ((noise_q8((int)((t >> 2) & 16383U), p[8] << 8) * 112) >> 8);   // denser / thinner puffs
    for (int y = P->y; y < P->y + P->h; y++) {
        int h = clampi(p[3] - y, 0, 64);
        int bend = ((noise_q8(y * 6 + sway, (p[8] + 1) << 8) - 128) * p[2] * h) >> 13;
        for (int x = P->x; x < P->x + P->w; x++) {
            int li = (y - P->y) * P->w + (x - P->x);
            int ur = P->data[li * 3], ug = P->data[li * 3 + 1], ub = P->data[li * 3 + 2];
            int sv = sample8(S, (x << 8) - bend, y << 8);
            int r = ur, g = ug, b = ub;
            if (sv > 0) {
                // soft wisps, stretched upwards (low vertical frequency), two scales
                int n = noise_q8(((x << 8) - bend) * p[1] >> 8, y * p[1] / 3 + rise);
                int n2 = noise_q8((((x << 8) - bend) * p[1] >> 7) + 4096, y * p[1] / 2 + rise + rise / 2);
                int ridge = 255 - mini(255, (n > 128 ? n - 128 : 128 - n) * 2);
                int m = (((ridge * ridge) >> 8) * (128 + (n2 >> 1))) >> 8;
                int a = (((((sv * m) >> 8) * p[4]) >> 8) * breath) >> 8;
                r += (p[5] * a) >> 8;
                g += (p[6] * a) >> 8;
                b += (p[7] * a) >> 8;
            }
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// WIND p: 0 resource prefix 1 period ms 2 delay ms per px (neighbouring plants out of step) 3 sway(Q8 px)
//        4 gusts(Q8) 5 seed
// Plants sway left and right; <X>WGT is 0 at stems / roots and off the plants, so stems, rocks,
// water and the cat stay where they are.
static void fx_wind(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    char tag[5] = {(char)p[0], 'W', 'G', 'T', 0};
    const sfx_chunk_t* G = sfx_res_get(res, tag);
    if (G == NULL) {
        return;
    }
    int gust = (((noise_q8((int)((t >> 2) & 16383U), p[5] << 8) - 128) * p[4]) >> 7);
    for (int x = G->x; x < G->x + G->w; x++) {
        uint32_t tt = t + (uint32_t)((x - G->x) * p[2]);
        int sv = isin((int)((tt % (uint32_t)p[1]) * 1024U / (uint32_t)p[1])) + gust;
        int svx = (sv * p[3]) >> 8;
        for (int y = G->y; y < G->y + G->h; y++) {
            int w = G->data[(y - G->y) * G->w + (x - G->x)];
            if (w == 0) {
                continue;
            }
            int r, g, b;
            sample(base, (x << 8) - ((svx * w) >> 8), y << 8, &r, &g, &b);
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

static void draw_patch_clip(const sfx_chunk_t* c, uint16_t* fb, const sfx_rect_t* r) {
    if (c == NULL || c->kind != SFX_RES_PATCH) {
        return;
    }
    const uint8_t* mask = c->data;
    const uint8_t* pix = c->data + c->w * c->h;
    for (int y = maxi(r->y0, c->y); y < mini(r->y1, c->y + c->h); y++) {
        for (int x = maxi(r->x0, c->x); x < mini(r->x1, c->x + c->w); x++) {
            int i = (y - c->y) * c->w + (x - c->x);
            if (mask[i]) {
                fb[y * SFX_W + x] = (uint16_t)(pix[i * 2] | (pix[i * 2 + 1] << 8));
            }
        }
    }
}

// Box a firefly can reach (wander radius + glow)
static sfx_rect_t firefly_box(const sfx_effect_t* e, const sfx_star_t* s) {
    int r = e->p[0] + e->p[1] + 1;
    sfx_rect_t b = {(int16_t)clampi(s->x - r, 0, SFX_W), (int16_t)clampi(s->y - r, 0, SFX_H),
                    (int16_t)clampi(s->x + r + 1, 0, SFX_W), (int16_t)clampi(s->y + r + 1, 0, SFX_H)};
    return b;
}

// FIREFLY p: 0 wander radius px 1 glow radius px 2..4 colour 5 wander speed(Q8 lattice/s)
//            6 blink speed(Q8 lattice/s) 7 seed 8 blink threshold (higher = darker longer)
// Stars table = the painted fireflies (home x, y; peak brightness). Their painted dots are erased
// (YPAT); each one drifts around its home on its own noise path and blinks on and off irregularly.
static void fx_firefly(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const int32_t* p = e->p;
    const sfx_chunk_t* Y = sfx_res_get(res, "YPAT");
    int wander = scroll(t, (uint32_t)p[5]);
    int blink = scroll(t, (uint32_t)p[6]);
    for (int i = 0; i < e->star_count; i++) {
        const sfx_star_t* s = &e->stars[i];
        sfx_rect_t box = firefly_box(e, s);
        draw_patch_clip(Y, fb, &box);
        int lane = (p[7] + i * 7) << 8;
        int pxq = (s->x << 8) + (((noise_q8(wander + i * 2900, lane) - 128) * p[0]) * 2);
        int pyq = (s->y << 8) + (((noise_q8(wander + i * 2900 + 5000, lane + 1024) - 128) * p[0]) * 2);
        int bn = noise_q8(blink + i * 4100, lane + 2048);
        int on = clampi((bn - p[8]) * 6, 0, 256);          // irregular: dark gaps, soft flashes
        int a0 = (s->peak * on) >> 8;
        if (a0 == 0) {
            continue;
        }
        int g = p[1];
        for (int y = (pyq >> 8) - g; y <= (pyq >> 8) + g + 1; y++) {
            for (int x = (pxq >> 8) - g; x <= (pxq >> 8) + g + 1; x++) {
                if (x < box.x0 || x >= box.x1 || y < box.y0 || y >= box.y1) {
                    continue;
                }
                int dx = (x << 8) - pxq, dy = (y << 8) - pyq;
                int d = isqrt(((dx * dx) >> 8) + ((dy * dy) >> 8));   // Q4 distance
                int fall = 256 - mini(256, (d * 256) / ((g + 1) << 4));
                int a = (a0 * ((fall * fall) >> 8)) >> 8;
                add_light(fb, x, y, p[2], p[3], p[4], a);
            }
        }
    }
}

// Position of raindrop i at time t (Q8 screen px); returns 0 while the drop is not on the glass.
// RAIN p: 0 drops 1 slowest speed px/s 2 fastest speed px/s 3 radius(Q8 px) 4 trail px 5 lens(Q8)
//         6 seed 7 glass top y 8 glass bottom y 9 glass x0 10 glass x1 11 shortest gap ms 12 longest gap ms
//         13 wet trail brightness
static int rain_drop(const sfx_effect_t* e, int i, uint32_t t, int* cxq, int* cyq, int* v) {
    const int32_t* p = e->p;
    const uint32_t seed = (uint32_t)p[6] * 977U + (uint32_t)i;
    const uint32_t speed = (uint32_t)p[1] + hash2(seed, 1U) % (uint32_t)(p[2] - p[1] + 1);
    const uint32_t travel_ms = (uint32_t)(p[8] - p[7]) * 1000U / speed;
    const uint32_t gap = (uint32_t)p[11] + hash2(seed, 2U) % (uint32_t)(p[12] - p[11] + 1);
    const uint32_t period = travel_ms + gap;
    const uint32_t tt = t + hash2(seed, 3U) % period;
    const uint32_t cyc = tt / period;
    const uint32_t tau = tt % period;
    if (tau >= travel_ms) {
        return 0;
    }
    const int lane = p[9] + (int)(hash2(seed, cyc * 2U + 7U) % (uint32_t)(p[10] - p[9]));
    const int start = p[7] + (int)(hash2(seed, cyc * 2U + 8U) % 40U);
    // drops run in fits and starts: the speed follows a slow noise, and they drift sideways a little
    const int stut = noise_q8((int)((tau * 3U) & 16383U), (int)((seed & 63U) << 8));
    *v = (int)speed;
    *cyq = (start << 8) + (int)(tau * speed * 32U / 125U) + ((stut - 128) * 6);   // Q8: ms * px/s * 256 / 1000
    *cxq = (lane << 8) + ((noise_q8((int)(tau & 16383U), (int)(((seed + 31U) & 63U) << 8)) - 128) * 2);
    return (*cyq >> 8) < p[8];
}

static sfx_rect_t rain_box(const sfx_effect_t* e, int cxq, int cyq) {
    // drop + trail, plus the last 250 ms of travel so the previous frame is cleaned up too
    const int32_t* p = e->p;
    int r = (p[3] >> 8) + 2;
    sfx_rect_t b = {(int16_t)clampi((cxq >> 8) - r - 1, 0, SFX_W), (int16_t)clampi((cyq >> 8) - r - p[4] - 12, 0, SFX_H),
                    (int16_t)clampi((cxq >> 8) + r + 2, 0, SFX_W), (int16_t)clampi((cyq >> 8) + r + 2, 0, SFX_H)};
    return b;
}

static void fx_rain(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* G = sfx_res_get(res, "RGLS");
    if (G == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const int rq = p[3];
    for (int i = 0; i < p[0]; i++) {
        int cxq, cyq, v;
        if (!rain_drop(e, i, t, &cxq, &cyq, &v)) {
            continue;
        }
        sfx_rect_t box = rain_box(e, cxq, cyq);
        int cx = cxq >> 8, cy = cyq >> 8;
        // wet trail above the drop: a faint, thin brighter line that fades upwards
        for (int k = 1; k <= p[4]; k++) {
            int y = cy - k;
            int gw = value8(G, cx, y);
            if (y < box.y0 || gw == 0) {
                continue;
            }
            int a = (((p[4] - k) * p[13] / p[4]) * gw) >> 8;
            add_light(fb, cx, y, 200, 215, 235, a);
        }
        // the drop: a small lens showing the scene behind it upside down, darker rim, a highlight
        for (int y = box.y0; y < box.y1; y++) {
            for (int x = box.x0; x < box.x1; x++) {
                int gw = value8(G, x, y);
                if (gw == 0) {
                    continue;
                }
                int dxq = (x << 8) - cxq, dyq = (y << 8) - cyq;
                int d = isqrt(((dxq * dxq) >> 8) + ((dyq * dyq) >> 8)) << 4;   // Q8 distance
                if (d >= rq) {
                    continue;
                }
                int rn = d * 256 / rq;                                          // 0 centre .. 256 rim
                int sr, sg, sb;
                sample(base, cxq - ((dxq * p[5]) >> 8), cyq - ((dyq * p[5]) >> 8) - (rq >> 1), &sr, &sg, &sb);
                int shade = 256 + 40 - ((rn * rn) >> 9);                         // brighter middle, darker rim
                sr = (sr * shade) >> 8;
                sg = (sg * shade) >> 8;
                sb = (sb * shade) >> 8;
                int edge = clampi((256 - rn) * 4, 0, 256);                       // soft edge
                int a = (edge * gw) >> 8;
                int br, bg, bb;
                unpack(fb[y * SFX_W + x], &br, &bg, &bb);
                int r = br + (((sr - br) * a) >> 8), g = bg + (((sg - bg) * a) >> 8), b = bb + (((sb - bb) * a) >> 8);
                // highlight towards the top left
                int hx = dxq + (rq >> 2), hy = dyq + (rq >> 2);
                int hd = ((hx * hx) >> 8) + ((hy * hy) >> 8);
                int hl = clampi(256 - hd * 1024 / ((rq * rq) >> 8), 0, 256);
                int hv = (((hl * hl) >> 8) * 150 * gw) >> 16;
                fb[y * SFX_W + x] = pack(r + hv, g + hv, b + hv);
            }
        }
    }
}

// WASH p: 0 period ms 1 delay ms per px along the shore 2 run up the beach(Q8 px) 3 foam strength(0..256)
//        4 seed 5 foam line width px
// Each wave reaches the water's edge (SHOR, per column, (y - 200) * 4), runs up the wet sand as a foam line with a
// thin film behind it, then draws back and breaks up. Only where WASH allows (not the cat, rocks).
static void fx_wash(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* E = sfx_res_get(res, "SHOR");
    const sfx_chunk_t* M = sfx_res_get(res, "WASH");
    if (E == NULL || M == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const uint32_t period = (uint32_t)p[0];
    for (int x = maxi(e->rect.x0, M->x); x < mini(e->rect.x1, M->x + M->w); x++) {
        int s = E->data[x];
        if (s == 0) {
            continue;
        }
        int syq = (200 << 8) + s * 64;   // SHOR: (y - 200) * 4
        int sy = syq >> 8;
        uint32_t tt = t + (uint32_t)(x * p[1]);
        uint32_t cyc = tt / period;
        int u = (int)((tt % period) * 256U / period);
        int a;   // 0 at the edge .. 256 furthest up the beach
        if (u < 90) {
            int q = u * 256 / 90;
            a = (q * q * (768 - 2 * q)) >> 16;
        } else if (u < 120) {
            a = 256;
        } else {
            int q = (255 - u) * 256 / 135;
            a = (q * q * (768 - 2 * q)) >> 16;
        }
        int nf = noise_q8(x * 12, (int)((cyc * 1024U + (uint32_t)p[4] * 256U) & 16383U));
        int run = (((a * p[2]) >> 8) * (176 + ((nf - 128) >> 1))) >> 8;   // irregular front
        int frontq = syq - 256 + run;
        int life = u < 120 ? 256 : 256 - ((u - 120) * 220) / 135;          // breaks up on the way back
        int band = p[5] << 8;
        int y0 = maxi(M->y, sy - 4), y1 = mini(M->y + M->h, (frontq >> 8) + p[5] + 2);
        for (int y = y0; y < y1; y++) {
            int m = M->data[(y - M->y) * M->w + (x - M->x)];
            if (m == 0) {
                continue;
            }
            int dq = (y << 8) - frontq;
            int ad = dq < 0 ? -dq : dq;
            int foam = ad < band ? ((band - ad) * 256) / band : 0;
            int film = (dq < 0 && (y << 8) >= syq - 256) ? 48 : 0;                     // wet sheen behind the front
            int nd = noise_q8(x * 40, y * 40 + (int)((cyc * 512U) & 16383U));
            int dv = clampi((nd - 255 + life) * 3 + 128, 0, 256);
            int al = (((maxi((foam * p[3]) >> 8, film) * dv) >> 8) * m) >> 8;
            if (al == 0) {
                continue;
            }
            int r, g, b;
            unpack(fb[y * SFX_W + x], &r, &g, &b);
            fb[y * SFX_W + x] = pack(r + (((226 - r) * al) >> 8), g + (((236 - g) * al) >> 8), b + (((248 - b) * al) >> 8));
        }
    }
}

// U8 sprite sample at Q8 sprite coordinates, 0 outside (bilinear)
static int sprite8(const sfx_chunk_t* c, int xq, int yq) {
    if (xq <= -256 || yq <= -256 || xq >= (c->w << 8) || yq >= (c->h << 8)) {
        return 0;
    }
    int x = (xq + 256) >> 8, y = (yq + 256) >> 8;   // +1 keeps the shift on non-negative values
    x -= 1;
    y -= 1;
    int fx = xq & 255, fy = yq & 255;
    int v[4];
    for (int k = 0; k < 4; k++) {
        int sx = x + (k & 1), sy = y + (k >> 1);
        v[k] = (sx < 0 || sy < 0 || sx >= c->w || sy >= c->h) ? 0 : c->data[sy * c->w + sx];
    }
    int a = v[0] * (256 - fx) + v[1] * fx;
    int b = v[2] * (256 - fx) + v[3] * fx;
    return (a * (256 - fy) + b * fy) >> 16;
}

// VEIL p: 0 period ms 1 speed(Q8 px/s) 2 cloud start x 3 cloud top y 4 moon x 5 moon y 6 moonlit radius px
//        7 max opacity(Q8) 8 glow dimming(Q8) 9..11 cloud colour r g b 12 fade ms 13 phase ms
// A small cloud (VALP / VLUM) drifts left to right across the window. Where it passes over the moon
// the moon and its glow (MGLF) dim; the cloud is lit silver near the moon. Only on the sky (VSKY).
static void fx_veil(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* A = sfx_res_get(res, "VALP");
    const sfx_chunk_t* Lc = sfx_res_get(res, "VLUM");
    const sfx_chunk_t* S = sfx_res_get(res, "VSKY");
    const sfx_chunk_t* G = sfx_res_get(res, "MGLF");
    if (A == NULL || Lc == NULL || S == NULL || G == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const uint32_t u = (t + (uint32_t)p[13]) % (uint32_t)p[0];
    const int travel = (int)((u / 1000U) * (uint32_t)p[1] + (u % 1000U) * (uint32_t)p[1] / 1000U);
    const int sxq = (p[2] << 8) + travel;
    const int fade = mini(256, mini((int)(u * 256U / (uint32_t)p[12]), (int)(((uint32_t)p[0] - u) * 256U / (uint32_t)p[12])));
    const int op = (fade * p[7]) >> 8;
    // how much of the moon is covered: the cloud at the moon's centre and four points around it
    int cover = 0;
    static const int kOff[5][2] = {{0, 0}, {-5, 0}, {5, 0}, {0, -5}, {0, 5}};
    for (int k = 0; k < 5; k++) {
        cover += sprite8(A, ((p[4] + kOff[k][0]) << 8) - sxq, (p[5] + kOff[k][1] - p[3]) << 8);
    }
    cover = (cover / 5 * op) >> 8;
    const int dim = (cover * p[8]) >> 8;
    const int rr = p[6] * p[6];
    for (int y = maxi(e->rect.y0, S->y); y < mini(e->rect.y1, S->y + S->h); y++) {
        for (int x = maxi(e->rect.x0, S->x); x < mini(e->rect.x1, S->x + S->w); x++) {
            int li = (y - S->y) * S->w + (x - S->x);
            int sky = S->data[li];
            if (sky == 0) {
                continue;
            }
            int axq = (x << 8) - sxq, ayq = (y - p[3]) << 8;
            int a = (((sprite8(A, axq, ayq) * op) >> 8) * sky) >> 8;
            int gd = (G->data[li] * dim) >> 8;
            if (a == 0 && gd == 0) {
                continue;
            }
            int r, g, b;
            unpack(fb[y * SFX_W + x], &r, &g, &b);
            int k = 256 - gd;
            r = (r * k) >> 8;
            g = (g * k) >> 8;
            b = (b * k) >> 8;
            if (a > 0) {
                int dx = x - p[4], dy = y - p[5];
                int lit = rr * 256 / (rr + dx * dx + dy * dy);          // 256 at the moon, falling off
                int l = (sprite8(Lc, axq, ayq) * (135 + ((lit * 230) >> 8))) >> 8;
                int cr = (p[9] * l) >> 8, cg = (p[10] * l) >> 8, cb = (p[11] * l) >> 8;
                r += ((cr - r) * a) >> 8;
                g += ((cg - g) * a) >> 8;
                b += ((cb - b) * a) >> 8;
            }
            fb[y * SFX_W + x] = pack(r, g, b);
        }
    }
}

// LIGHTS p: 0 speed (noise units per s, Q8) 1 depth(Q8) 2 seed 3 reflections: extra depth(Q8)
// Each city light (LTID) gets its own slow flicker plus a quicker shimmer; reflections in the water
// (id + 128) shimmer more. Only the light's own share of the pixel (LTEX) changes.
static void fx_lights(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* I = sfx_res_get(res, "LTID");
    const sfx_chunk_t* X = sfx_res_get(res, "LTEX");
    if (I == NULL || X == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const uint32_t sp = (uint32_t)p[0];
    const int tq = (int)(((t / 1000U) * sp + (t % 1000U) * sp / 1000U) & 16383U);
    int f[256];
    for (int k = 1; k < 256; k++) {
        int id = k & 127;
        int n1 = noise_q8(id * 1792 + p[2] * 256, tq);
        int n2 = noise_q8(id * 1280 + 9000, (tq * 3) & 16383);
        int depth = k >= 128 ? p[1] + p[3] : p[1];
        f[k] = 256 + (((n1 - 128) * depth) >> 7) + (((n2 - 128) * depth) >> 8);
    }
    for (int y = maxi(e->rect.y0, I->y); y < mini(e->rect.y1, I->y + I->h); y++) {
        for (int x = maxi(e->rect.x0, I->x); x < mini(e->rect.x1, I->x + I->w); x++) {
            int li = (y - I->y) * I->w + (x - I->x);
            int id = I->data[li];
            if (id == 0) {
                continue;
            }
            int k = 256 + (((f[id] - 256) * X->data[li]) >> 8);
            int r, g, b;
            unpack(fb[y * SFX_W + x], &r, &g, &b);
            fb[y * SFX_W + x] = pack((r * k) >> 8, (g * k) >> 8, (b * k) >> 8);
        }
    }
}

// SHEET p: 0 amp(Q8 px) 1 period ms 2 yawn start 3 yawn length 4 yawn gain(Q8) 5 deep start 6 deep length
//         7 deep gain(Q8) 8 shading(Q8)
// In time with the breathing (same timing as BREATH), the sheet right under the cat's back is pressed
// down a little and its folds deepen; SHWT says how much (1 at the cat's outline, fading away).
static void fx_sheet(const sfx_effect_t* e, const sfx_res_t* res, const uint16_t* base, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* Wc = sfx_res_get(res, "SHWT");
    if (Wc == NULL) {
        return;
    }
    const int32_t* p = e->p;
    int amp = (p[0] * osc(t, (uint32_t)p[1])) >> 8;
    if (p[3] > 0 && t >= (uint32_t)p[2] && t < (uint32_t)(p[2] + p[3])) {
        amp = maxi(amp, (((p[0] * p[4]) >> 8) * osc(t - (uint32_t)p[2], (uint32_t)p[3])) >> 8);
    }
    if (p[6] > 0 && t >= (uint32_t)p[5] && t < (uint32_t)(p[5] + p[6])) {
        amp = maxi(amp, (((p[0] * p[7]) >> 8) * osc(t - (uint32_t)p[5], (uint32_t)p[6])) >> 8);
    }
    for (int y = maxi(e->rect.y0, Wc->y); y < mini(e->rect.y1, Wc->y + Wc->h); y++) {
        for (int x = maxi(e->rect.x0, Wc->x); x < mini(e->rect.x1, Wc->x + Wc->w); x++) {
            int w = Wc->data[(y - Wc->y) * Wc->w + (x - Wc->x)];
            int d = (amp * w) >> 8;
            if (d == 0) {
                continue;
            }
            int r, g, b;
            sample(base, x << 8, (y << 8) - d, &r, &g, &b);
            int k = 256 - ((d * p[8]) >> 8);
            fb[y * SFX_W + x] = pack((r * k) >> 8, (g * k) >> 8, (b * k) >> 8);
        }
    }
}

// TRAIL p: 0 slowest 1 fastest (Q8 px/s) 2 top y 3 bottom y 4 fade px 5 seed 6 stop-go period ms
//        7 stop-go amount(Q8)
// The drops painted on the glass (DMUL: how much they darken the view, DADD: the light they add) are
// taken off and slide down again, each trail (DSID per column) at its own speed and in fits and
// starts. A drop that reaches the sill fades out and the trail comes round again from the top. Only on
// the glass (RGLS), so nothing leaves the round screen or runs over the cat.
static void fx_trail(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* Dm = sfx_res_get(res, "DMUL");
    const sfx_chunk_t* Da = sfx_res_get(res, "DADD");
    const sfx_chunk_t* S = sfx_res_get(res, "DSID");
    const sfx_chunk_t* G = sfx_res_get(res, "RGLS");
    if (Dm == NULL || Da == NULL || S == NULL || G == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const int top = maxi(p[2], Dm->y), bottom = mini(p[3], Dm->y + Dm->h);
    const int range = bottom - top;
    const int M = range << 8;
    for (int x = maxi(e->rect.x0, Dm->x); x < mini(e->rect.x1, Dm->x + Dm->w); x++) {
        int sid = S->data[x - S->x];
        if (sid == 0) {
            continue;
        }
        uint32_t hh = hash2((uint32_t)p[5], (uint32_t)sid);
        uint32_t v = (uint32_t)p[0] + hh % (uint32_t)(p[1] - p[0] + 1);
        uint32_t per = (uint32_t)p[6] + (hh >> 8) % (uint32_t)p[6];
        uint32_t tt = t + (hh >> 16);
        int base_q = (int)(((tt / 1000U) % 65536U * v + (tt % 1000U) * v / 1000U) % (uint32_t)M);
        int amp = (((int)(v * per / 7850U)) * p[7]) >> 8;
        int wob = (amp * isin((int)((tt % per) * 1024U / per))) >> 8;
        int off = (base_q + wob + M) % M;
        for (int y = top; y < bottom; y++) {
            int li = (y - Dm->y) * Dm->w + (x - Dm->x);
            int gl = G->data[(y - G->y) * G->w + (x - G->x)];
            int md = Dm->data[li];
            const uint8_t* ad = Da->data + li * 3;
            int rel = ((y - top) << 8) - off;
            if (rel < 0) {
                rel += M;
            }
            int ry = rel >> 8, fy = rel & 255;
            int sy0 = top + ry, sy1 = sy0 + 1 < bottom ? sy0 + 1 : top;
            int fd = mini(ry, range - 1 - ry);
            int f = (mini(256, fd * 256 / p[4]) * gl) >> 8;
            int l0 = (sy0 - Dm->y) * Dm->w + (x - Dm->x), l1 = (sy1 - Dm->y) * Dm->w + (x - Dm->x);
            int ms = (Dm->data[l0] * (256 - fy) + Dm->data[l1] * fy) >> 8;
            ms += ms >> 7;
            ms = 256 - (((256 - ms) * f) >> 8);
            const uint8_t* a0 = Da->data + l0 * 3;
            const uint8_t* a1 = Da->data + l1 * 3;
            int sr = (((a0[0] * (256 - fy) + a1[0] * fy) >> 8) * f) >> 8;
            int sg = (((a0[1] * (256 - fy) + a1[1] * fy) >> 8) * f) >> 8;
            int sb = (((a0[2] * (256 - fy) + a1[2] * fy) >> 8) * f) >> 8;
            if (md == 255 && ad[0] == 0 && ad[1] == 0 && ad[2] == 0 && ms == 256 && sr == 0 && sg == 0 && sb == 0) {
                continue;
            }
            int c[3];
            unpack(fb[y * SFX_W + x], &c[0], &c[1], &c[2]);
            // take the painted drop off: the view behind it
            for (int k = 0; k < 3; k++) {
                int v0 = maxi(0, c[k] - ad[k]);
                c[k] = md == 255 ? v0 : mini(255, v0 * 255 / maxi(md, 1));
            }
            fb[y * SFX_W + x] = pack(((c[0] * ms) >> 8) + sr, ((c[1] * ms) >> 8) + sg, ((c[2] * ms) >> 8) + sb);
        }
    }
}

// Brightness of a lightning flash u ms after it starts (0 .. ~300): a faint flicker, a short dark
// gap, the main flash fading out, and an after-flicker
static int flash_env(int u) {
    int e = 0;
    if (u < 90) {
        e = 150 - (u > 45 ? u - 45 : 45 - u) * 150 / 45;
    } else if (u >= 150 && u < 190) {
        e = (u - 150) * 256 / 40;
    } else if (u >= 190 && u < 900) {
        int d = 900 - u;
        e = d * d * 256 / 504100;
    }
    if (u >= 380 && u < 460) {
        e += 110 - (u > 420 ? u - 420 : 420 - u) * 110 / 40;
    }
    return e;
}

// FLASH p: 0 period ms 1 strength(Q8) 2 seed 3 bolt x min 4 bolt x max 5 bolt top y 6 bolt end y min
//         7 bolt end y max 8 bolt brightness(Q8)
// Every period the view outside the window lights up (LFLS: the sky most, the city and the lake
// less), and a jagged bolt, a different one each time, runs from the top of the sky down towards
// the city. Only on the glass, so the room and the cat stay as they are.
static void fx_flash(const sfx_effect_t* e, const sfx_res_t* res, uint16_t* fb, uint32_t t) {
    const sfx_chunk_t* F = sfx_res_get(res, "LFLS");
    if (F == NULL) {
        return;
    }
    const int32_t* p = e->p;
    const int u = (int)(t % (uint32_t)p[0]);
    const uint32_t ev = t / (uint32_t)p[0];
    const int env = flash_env(u);
    if (env <= 0) {
        return;
    }
    const int k = (env * p[1]) >> 8;
    for (int y = maxi(e->rect.y0, F->y); y < mini(e->rect.y1, F->y + F->h); y++) {
        for (int x = maxi(e->rect.x0, F->x); x < mini(e->rect.x1, F->x + F->w); x++) {
            int w = F->data[(y - F->y) * F->w + (x - F->x)];
            if (w == 0) {
                continue;
            }
            int kw = (k * w) >> 8;
            int r, g, b;
            unpack(fb[y * SFX_W + x], &r, &g, &b);
            fb[y * SFX_W + x] = pack(r + ((r * kw) >> 9) + ((150 * kw) >> 9), g + ((g * kw) >> 9) + ((160 * kw) >> 9),
                                     b + ((b * kw) >> 9) + ((210 * kw) >> 9));
        }
    }
    if (u < 150 || u >= 560) {
        return;   // the bolt shows with the main flash only
    }
    const int ab = (mini(env, 256) * p[8]) >> 8;
    // the bolt: 14 jagged steps from the top down, and one branch
    int px[15], py[15];
    const uint32_t h0 = hash2((uint32_t)p[2], ev);
    px[0] = p[3] + (int)(h0 % (uint32_t)(p[4] - p[3]));
    py[0] = p[5];
    const int ey = p[6] + (int)((h0 >> 12) % (uint32_t)(p[7] - p[6]));
    const int drift = (int)((h0 >> 20) % 41U) - 20;
    for (int i = 1; i < 15; i++) {
        uint32_t hi = hash2((uint32_t)p[2] + 7U, ev * 32U + (uint32_t)i);
        px[i] = px[i - 1] + drift / 14 + (int)(hi % 11U) - 5;
        py[i] = p[5] + (ey - p[5]) * i / 14;
    }
    const int bs = 4 + (int)((h0 >> 8) % 4U);
    const int bdir = (h0 & 1U) ? 1 : -1;
    for (int seg = 0; seg < 14 + 5; seg++) {
        int x0, y0, x1, y1, main_part = seg < 14;
        if (main_part) {
            x0 = px[seg]; y0 = py[seg]; x1 = px[seg + 1]; y1 = py[seg + 1];
        } else {
            // the branch splits off the main bolt and peters out
            int j = seg - 14;
            uint32_t hj = hash2((uint32_t)p[2] + 13U, ev * 32U + (uint32_t)j);
            int bx = px[bs] + bdir * j * 6, by = py[bs] + j * (ey - p[5]) / 20;
            x0 = bx; y0 = by;
            x1 = bx + bdir * (4 + (int)(hj % 5U)); y1 = by + (ey - p[5]) / 20 + (int)(hj % 3U);
        }
        int n = maxi(x1 > x0 ? x1 - x0 : x0 - x1, y1 > y0 ? y1 - y0 : y0 - y1);
        if (n == 0) {
            continue;
        }
        int a_seg = main_part ? ab : (ab * (200 - (seg - 14) * 30)) >> 8;
        for (int s = 0; s < n; s++) {
            int x = x0 + (x1 - x0) * s / n, y = y0 + (y1 - y0) * s / n;
            for (int oy = -2; oy <= 2; oy++) {
                for (int ox = -2; ox <= 2; ox++) {
                    int xx = x + ox, yy = y + oy;
                    if (xx < F->x || yy < F->y || xx >= F->x + F->w || yy >= F->y + F->h) {
                        continue;
                    }
                    int g = F->data[(yy - F->y) * F->w + (xx - F->x)];
                    int d2 = ox * ox + oy * oy;
                    int wk = d2 == 0 ? 256 : d2 == 1 ? 120 : d2 <= 2 ? 60 : d2 <= 5 ? 22 : 8;
                    int a = (((a_seg * wk) >> 8) * g) >> 8;
                    add_light(fb, xx, yy, 230, 235, 255, a);
                }
            }
        }
    }
}

// ---------------------------------------------------------------- engine

void sfx_init(sfx_state_t* st, const sfx_scene_t* scene, const sfx_res_t* res) {
    lattice_init();
    memset(st, 0, sizeof(*st));
    st->scene = scene;
    st->res = res;
    st->enabled_mask = scene != NULL ? (1U << scene->effect_count) - 1U : 0;
    st->audio_ms = -1;
}

int sfx_find(const sfx_scene_t* scene, sfx_type_t type, int nth) {
    if (scene == NULL) {
        return -1;
    }
    for (int i = 0; i < scene->effect_count; i++) {
        if (scene->effects[i].type == type && nth-- == 0) {
            return i;
        }
    }
    return -1;
}

void sfx_trigger(sfx_state_t* st, int effect_index, uint32_t t_ms) {
    if (st->scene == NULL || effect_index < 0 || effect_index >= st->scene->effect_count) {
        return;
    }
    st->force_t[effect_index] = t_ms + 1U;
}

void sfx_render(sfx_state_t* st, const uint16_t* base, uint16_t* fb, uint32_t t, sfx_dirty_t* dirty) {
    dirty->count = 0;
    dirty->pixels = 0;
    const sfx_scene_t* sc = st->scene;
    if (sc == NULL) {
        return;
    }
    int draw[SFX_MAX_EFFECTS], tau[SFX_MAX_EFFECTS];
    uint32_t ev[SFX_MAX_EFFECTS];
    uint32_t active = 0;

    // 1. decide what draws this frame, and restore every area touched now or in the last frame
    for (int i = 0; i < sc->effect_count; i++) {
        const sfx_effect_t* e = &sc->effects[i];
        const uint32_t bit = 1U << i;
        const int on = (st->enabled_mask & bit) != 0;
        const int was = (st->was_active_mask & bit) != 0;
        int eye, mouth;
        draw[i] = 0;
        tau[i] = -1;
        ev[i] = 0;
        switch (e->type) {
        case SFX_FIRE:
        case SFX_GLOW:
        case SFX_BREATH:
        case SFX_FLOOR:
        case SFX_LAMP:
        case SFX_WATER:
        case SFX_SURF:
        case SFX_SWAY:
        case SFX_CURTAIN:
        case SFX_HALO:
        case SFX_CLOUD:
        case SFX_PERSON:
        case SFX_STEAM:
        case SFX_WIND:
        case SFX_FIREFLY:
        case SFX_RAIN:
        case SFX_WASH:
        case SFX_VEIL:
        case SFX_LIGHTS:
        case SFX_SHEET:
        case SFX_TRAIL:
            draw[i] = on;
            break;
        case SFX_FLASH:
            draw[i] = on && t % (uint32_t)e->p[0] < 900U;
            break;
        case SFX_PURR:
            draw[i] = on && t >= (uint32_t)e->p[6];
            break;
        case SFX_BEND:
            if (on && t >= (uint32_t)e->p[15]) {
                tau[i] = event_tau(st, i, t, (uint32_t)e->p[5], (uint32_t)e->p[6], (uint32_t)e->p[7], &ev[i]);
            }
            draw[i] = tau[i] >= 0;
            break;
        case SFX_FACE:
            draw[i] = on && face_state(e, t, &eye, &mouth);
            break;
        case SFX_SKY:
            if (on && e->p[11] == 1) {
                // a meteor at a fixed rhythm: one at the start of every slot (each on its own path)
                uint32_t u = t % (uint32_t)e->p[0];
                uint32_t f = st->force_t[i];
                tau[i] = u < (uint32_t)e->p[1] ? (int)u : -1;
                ev[i] = t / (uint32_t)e->p[0];
                if (f != 0 && t >= f - 1 && t - (f - 1) < (uint32_t)e->p[1]) {   // one asked for now
                    tau[i] = (int)(t - (f - 1));
                    ev[i] = f;
                }
            } else if (on) {
                tau[i] = event_tau(st, i, t, (uint32_t)e->p[0], (uint32_t)e->p[1], (uint32_t)e->p[2], &ev[i]);
            }
            draw[i] = on;
            break;
        }
        if (e->type == SFX_RAIN && (draw[i] || was)) {
            for (int k = 0; k < e->p[0]; k++) {
                int cxq, cyq, v;
                // also the spot of the previous frame (up to 250 ms ago) and of a drop that just left
                int on_now = rain_drop(e, k, t, &cxq, &cyq, &v);
                int on_before = 0, pxq = 0, pyq = 0;
                if (t >= 250U) {
                    on_before = rain_drop(e, k, t - 250U, &pxq, &pyq, &v);
                }
                if (on_now) {
                    sfx_rect_t r = rain_box(e, cxq, cyq);
                    restore(base, fb, &r);
                    add_dirty(dirty, &r);
                }
                if (on_before && (!on_now || pxq >> 8 != cxq >> 8)) {
                    sfx_rect_t r = rain_box(e, pxq, pyq);
                    r.y1 = (int16_t)clampi(r.y1 + 12, 0, SFX_H);
                    restore(base, fb, &r);
                    add_dirty(dirty, &r);
                }
            }
        } else if (e->type == SFX_FIREFLY && (draw[i] || was)) {
            for (int k = 0; k < e->star_count; k++) {
                sfx_rect_t r = firefly_box(e, &e->stars[k]);
                restore(base, fb, &r);
                add_dirty(dirty, &r);
            }
        } else if (e->type == SFX_SKY && draw[i] && tau[i] < 0 && !was) {
            // only the twinkling stars change: restore just their 3x3 boxes
            for (int k = 0; k < e->star_count; k++) {
                const sfx_star_t* s = &e->stars[k];
                sfx_rect_t r = {(int16_t)(s->x - 1), (int16_t)(s->y - 1), (int16_t)(s->x + 2), (int16_t)(s->y + 2)};
                restore(base, fb, &r);
                add_dirty(dirty, &r);
            }
        } else if (draw[i] || was) {
            restore(base, fb, &e->rect);
            add_dirty(dirty, &e->rect);
        }
        if (draw[i] && (e->type != SFX_SKY || tau[i] >= 0)) {
            active |= bit;   // the sky only needs a full restore after a meteor
        }
    }

    // 2. composite in scene order: environment first, the cat last
    for (int i = 0; i < sc->effect_count; i++) {
        if (!draw[i]) {
            continue;
        }
        const sfx_effect_t* e = &sc->effects[i];
        switch (e->type) {
        case SFX_FIRE:
            fx_fire(e, st->res, fb, t);
            break;
        case SFX_FLOOR:
            fx_floor(e, st->res, base, fb, t);
            break;
        case SFX_LAMP:
            fx_lamp(e, st->res, base, fb, t);
            break;
        case SFX_GLOW:
            fx_glow(e, base, fb, t);
            break;
        case SFX_BREATH:
            fx_breath(e, base, fb, t);
            break;
        case SFX_BEND:
            fx_bend(e, base, fb, tau[i]);
            break;
        case SFX_FACE:
            fx_face(e, st->res, fb, t);
            break;
        case SFX_SKY:
            fx_sky(e, base, fb, t, tau[i], ev[i]);
            break;
        case SFX_WATER:
            fx_water(e, st->res, base, fb, t);
            break;
        case SFX_SURF:
            fx_surf(e, st->res, base, fb, t);
            break;
        case SFX_SWAY:
            fx_sway(e, st->res, base, fb, t);
            break;
        case SFX_CURTAIN:
            fx_curtain(e, st->res, base, fb, t);
            break;
        case SFX_HALO:
            fx_halo(e, fb, t);
            break;
        case SFX_CLOUD:
            fx_cloud(e, st->res, base, fb, t);
            break;
        case SFX_PURR:
            fx_purr(e, st->res, base, fb, t, st->audio_ms);
            break;
        case SFX_PERSON:
            fx_person(e, st->res, base, fb, t);
            break;
        case SFX_STEAM:
            fx_steam(e, st->res, fb, t);
            break;
        case SFX_WIND:
            fx_wind(e, st->res, base, fb, t);
            break;
        case SFX_FIREFLY:
            fx_firefly(e, st->res, fb, t);
            break;
        case SFX_RAIN:
            fx_rain(e, st->res, base, fb, t);
            break;
        case SFX_WASH:
            fx_wash(e, st->res, fb, t);
            break;
        case SFX_VEIL:
            fx_veil(e, st->res, fb, t);
            break;
        case SFX_LIGHTS:
            fx_lights(e, st->res, fb, t);
            break;
        case SFX_SHEET:
            fx_sheet(e, st->res, base, fb, t);
            break;
        case SFX_TRAIL:
            fx_trail(e, st->res, fb, t);
            break;
        case SFX_FLASH:
            fx_flash(e, st->res, fb, t);
            break;
        }
    }
    st->was_active_mask = active;
}

// ---------------------------------------------------------------- scenes

// The sleeping-cat timeline of the 20-keyframe master (小猫咪20帧睡梦关键帧表), the same on every dial
// (each dial has its own aligned patches): the eyes open, droop, shut; open once more, look, droop,
// shut; then deep sleep with breathing. The mouth stays closed as painted. Each state is one patch,
// switched whole, never blended. eye: 1 half open (6), 2 open (5, 8), 3 nearly shut (10), 4 open (9)
static const sfx_key_t kSleepFace[] = {
    {0, 0, 0},     {3900, 2, 0},  {5100, 1, 0},  {5600, 0, 0},  {6500, 2, 0},  {7300, 4, 0},
    {8100, 3, 0},  {8700, 0, 0},
};

static const sfx_star_t kFireplaceStars[] = {
    // stars painted in the artwork
    {195, 24, 3100, 0, 150},   {201, 38, 2700, 900, 130},  {257, 47, 3900, 400, 120},
    {236, 25, 2300, 1500, 120}, {224, 51, 3300, 2100, 100}, {235, 50, 2900, 700, 90},
    {227, 44, 4100, 3000, 90},  {223, 6, 3500, 1200, 100},  {208, 32, 2500, 1800, 90},
    {191, 32, 3700, 2600, 90},
    // a few faint extra ones in the empty part of the window
    {268, 16, 4300, 500, 70},   {289, 31, 3600, 2200, 60},  {248, 12, 5000, 3300, 60},
    {297, 58, 4700, 1100, 50},  {279, 70, 3900, 2900, 45},  {213, 64, 4500, 600, 45},
};

// Entrance, 14 s: eyes closed -> yawn -> drowsy half-open eyes with blinks -> closed -> deep breath
// (BREATH effect) -> asleep. Eye 1 = lids 12 % open, 2 = 25 %; mouth 1 = small O, 2 = half yawn,
static const sfx_scene_t kFireplace = {
    "fireplace",
    8,
    {
        // 0 firebox: rising, splitting flame tongues over a still plate with logs; embers; sparks
        {SFX_FIRE, {2, 121, 76, 234}, {768, 300, 26, 1100, 200, 6, 150, 5, 12, 62, 202, 70, 11, 90, 330, 0},
         0, 0, 0, 0},
        // 1 warm reflections on the hearth and the wooden floor, following the fire
        {SFX_FLOOR, {14, 232, 290, 348}, {384, 50, 18, 200, 220}, 0, 0, 0, 0},
        // 2 kerosene lamp: the flame sways, its halo breathes a little
        {SFX_LAMP, {158, 172, 190, 206}, {173, 195, 12, 340, 15, 44, 3, 189}, 0, 0, 0, 0},
        // 3 window sky: twinkling stars; every 3 s a meteor crosses from left to right, each on its own path
        {SFX_SKY, {179, 3, 312, 88}, {3000, 1100, 51, 24, 115, 226, 118, 182, 232, 6, 34, 1},
         kFireplaceStars, (int)(sizeof(kFireplaceStars) / sizeof(kFireplaceStars[0])), 0, 0},
        // 4 breathing: back and tail; deeper with the yawn (2.0-4.8 s) and one deep breath (10.5-14 s)
        {SFX_BREATH, {263, 222, 336, 297}, {294, 240, 16, 470, 4300, 263, 280, 318, 335, 600, 2600, 410, 10500, 3500, 614},
         0, 0, 0, 0},
        // 5 face: entrance timeline
        {SFX_FACE, {184, 234, 256, 281}, {14000}, 0, 0,
         kSleepFace, (int)(sizeof(kSleepFace) / sizeof(kSleepFace[0]))},
        // 6 right ear twitch, 7 left ear twitch (only once the cat is asleep)
        {SFX_BEND, {218, 168, 263, 234}, {240, 232, 247, 187, 4588, 11000, 800, 21, 9, 15, 38, 230, 269, 333, 340, 14000},
         0, 0, 0, 0},
        {SFX_BEND, {144, 199, 201, 251}, {190, 240, 163, 217, 3932, 16000, 800, 37, 8, 13, 38, 230, 269, 333, 340, 14000},
         0, 0, 0, 0},
    },
};

const sfx_scene_t* sfx_scene_fireplace(void) {
    return &kFireplace;
}

static const sfx_star_t kOceanStars[] = {
    // stars painted in the sky (the clouds, the moon and the fronds are left out)
    {94, 54, 3100, 0, 150},    {132, 66, 2700, 900, 140},  {205, 16, 3900, 400, 110},
    {210, 32, 2300, 1500, 100}, {212, 18, 3300, 2100, 90},  {166, 60, 2900, 700, 90},
    {179, 75, 4100, 3000, 80},
    // a few faint extra ones in the empty sky
    {120, 30, 4300, 500, 60},   {60, 100, 3600, 2200, 55},  {150, 40, 5000, 3300, 55},
    {70, 72, 4700, 1100, 50},   {40, 128, 3900, 2900, 45},
};

static const sfx_scene_t kOcean = {
    "ocean",
    10,
    {
        // clouds drift from left to right; moon, its glow and the palm fronds stay in front
        {SFX_CLOUD, {40, 4, 252, 150}, {0, 1, 215, 225, 256, 1, 1, 640, 1}, 0, 0, 0, 0},
        // sea: swell far away, bigger waves rolling in to the shore; moonlight and the city lights'
        // reflections break up and move with the waves
        {SFX_WATER, {8, 156, 352, 252}, {158, 250, 110, 620, 52, 18, 1100, 190, 62, 700}, 0, 0, 0, 0},
        // waves wash up the beach and draw back, out of step along the shore
        {SFX_WASH, {8, 200, 352, 266}, {6400, 7, 1700, 200, 17, 2}, 0, 0, 0, 0},
        // shore foam painted in the picture (if any): forms, runs up, draws back
        {SFX_SURF, {22, 184, 352, 252}, {7600, 9, 2800, 140, 17, 10, 150, 150}, 0, 0, 0, 0},
        // palm fronds, grass tips, tuft by the lamp: sway left and right, one swing every 3 s
        {SFX_SWAY, {184, 0, 352, 140}, {'P', 3000, 6, 420, 90, 110, 61}, 0, 0, 0, 0},
        {SFX_SWAY, {26, 262, 176, 352}, {'G', 3000, 5, 300, 60, 120, 62}, 0, 0, 0, 0},
        {SFX_SWAY, {0, 160, 38, 214}, {'L', 3000, 11, 260, 50, 90, 63}, 0, 0, 0, 0},
        // stars twinkle (no meteors here)
        {SFX_SKY, {30, 10, 220, 135}, {3000, 0, 71, 24, 100, 226, 118, 60, 100, 10, 20, 1},
         kOceanStars, (int)(sizeof(kOceanStars) / sizeof(kOceanStars[0])), 0, 0},
        // breathing: back and flank only, head and front paws stay still
        {SFX_BREATH, {262, 232, 322, 296}, {293, 243, 14, 470, 4300, 262, 279, 304, 321, 600, 2600, 410, 10500, 3500, 614},
         0, 0, 0, 0},
        // face: entrance timeline
        {SFX_FACE, {178, 239, 246, 281}, {14000}, 0, 0,
         kSleepFace, (int)(sizeof(kSleepFace) / sizeof(kSleepFace[0]))},
    },
};

const sfx_scene_t* sfx_scene_ocean(void) {
    return &kOcean;
}

static const sfx_scene_t kPurr = {
    "purr",
    11,
    {
        // 0 curtain hem sways (top fixed, flowers and vase in front stay put)
        {SFX_CURTAIN, {38, 40, 112, 250}, {420, 6500, 3, 110, 236, 6, 71}, 0, 0, 0, 0},
        // 1 bedside lamp: slow light change in a ring around it, the lamp itself unchanged
        {SFX_HALO, {0, 110, 125, 260}, {22, 172, 30, 100, 26, 300, 72}, 0, 0, 0, 0},
        // 2 all the clouds keep drifting slowly left to right (the moon stays where it is)
        {SFX_CLOUD, {106, 8, 298, 114}, {0, 1, 236, 240, 256, 1, 1, 720, 1}, 0, 0, 0, 0},
        // 3 a small cloud drifts across now and then, hiding the moon for a while, then it shows again
        {SFX_VEIL, {140, 30, 296, 96}, {32000, 1700, 116, 42, 265, 58, 18, 245, 200, 176, 188, 240, 2500, 4000},
         0, 0, 0, 0},
        // 4 the trees across the water sway in the wind, tops most (the city lights stay still)
        {SFX_SWAY, {106, 96, 296, 206}, {'T', 4200, 9, 460, 50, 110, 64}, 0, 0, 0, 0},
        // 5 the sheet under the cat's back gives a little with each breath
        {SFX_SHEET, {160, 272, 342, 326}, {420, 4300, 600, 2600, 410, 10500, 3500, 614, 40}, 0, 0, 0, 0},
        // 6 breathing: back and flank, 1.5 px; head and paws outside
        {SFX_BREATH, {275, 226, 334, 296}, {292, 240, 14, 384, 4300, 275, 290, 318, 333, 600, 2600, 410, 10500, 3500, 614},
         0, 0, 0, 0},
        // 7 purr: the chest between head and body swells with the purr's loudness (after the entrance)
        {SFX_PURR, {254, 255, 276, 289}, {265, 272, 10, 16, 640, 50, 14000, 2000}, 0, 0, 0, 0},
        // 8 face: entrance timeline
        {SFX_FACE, {181, 234, 256, 283}, {14000}, 0, 0,
         kSleepFace, (int)(sizeof(kSleepFace) / sizeof(kSleepFace[0]))},
        // 9 right ear, 10 left ear: an occasional twitch once asleep, back to rest
        {SFX_BEND, {222, 172, 262, 222}, {238, 214, 246, 182, 4000, 13000, 800, 23, 8, 14, 38, 230, 269, 333, 340, 14000},
         0, 0, 0, 0},
        {SFX_BEND, {144, 200, 190, 244}, {180, 236, 154, 213, 3500, 19000, 800, 41, 8, 13, 38, 230, 269, 333, 340, 14000},
         0, 0, 0, 0},
    },
};

const sfx_scene_t* sfx_scene_purr(void) {
    return &kPurr;
}

static const sfx_scene_t kCafe = {
    "cafe",
    10,
    {
        // 0 the man and 1 the woman at the back: each makes one movement (nod, head turn, shoulders in
        //   turn), then keeps still for 3 s; the woman moves in the man's pauses, never together
        {SFX_PERSON, {76, 150, 122, 218}, {104, 188, 103, 173, 12, 14, 102, 203, 20, 11, 4600, 340, 256, 13500, 0, 'M'},
         0, 0, 0, 0},
        {SFX_PERSON, {126, 150, 166, 222}, {140, 190, 139, 175, 11, 14, 143, 205, 15, 12, -4200, -320, 240, 13500, 11250, 'W'},
         0, 0, 0, 0},
        // 2 candle between them: flame sways, glow on faces and table follows it
        {SFX_LAMP, {112, 184, 138, 212}, {124, 204, 12, 280, 14, 34, 5, 198}, 0, 0, 0, 0},
        // 3, 4 pendant lamps: the shades fixed, the glow around them changes very slightly
        {SFX_HALO, {200, 30, 320, 130}, {258, 73, 20, 52, 9, 220, 81}, 0, 0, 0, 0},
        {SFX_HALO, {280, 55, 352, 140}, {318, 93, 15, 40, 9, 200, 82}, 0, 0, 0, 0},
        // 5 steam from the cup: rises slowly, curls, spreads and thins out as it goes up (painted steam replaced)
        {SFX_STEAM, {34, 168, 96, 241}, {420, 40, 1300, 238, 110, 255, 235, 215, 83}, 0, 0, 0, 0},
        // 6 breathing: back and flank only, head, paws and table contact stay put
        {SFX_BREATH, {262, 228, 334, 294}, {291, 241, 14, 420, 4300, 262, 279, 314, 333, 600, 2600, 410, 10500, 3500, 614},
         0, 0, 0, 0},
        // 7 face: entrance timeline
        {SFX_FACE, {184, 233, 255, 279}, {14000}, 0, 0,
         kSleepFace, (int)(sizeof(kSleepFace) / sizeof(kSleepFace[0]))},
        // 8 right ear, 9 left ear: an occasional twitch once asleep
        {SFX_BEND, {220, 170, 262, 222}, {236, 214, 247, 183, 4000, 14000, 800, 25, 8, 14, 38, 230, 269, 333, 340, 14000},
         0, 0, 0, 0},
        {SFX_BEND, {146, 200, 192, 246}, {182, 236, 157, 213, 3500, 21000, 800, 43, 8, 13, 38, 230, 269, 333, 340, 14000},
         0, 0, 0, 0},
    },
};

const sfx_scene_t* sfx_scene_cafe(void) {
    return &kCafe;
}

// Forest: the stream flows towards the viewer (south) and a little left, the plants sway, the
// clouds keep drifting left, the fireflies wander and blink; the cat falls asleep like on the other dials.
static const sfx_star_t kForestFireflies[] = {
    // painted fireflies: home x, y, (unused), (unused), peak brightness
    {301, 146, 0, 0, 230}, {335, 183, 0, 0, 220}, {277, 191, 0, 0, 210},
    {329, 214, 0, 0, 220}, {288, 232, 0, 0, 230}, {77, 300, 0, 0, 230},
};

static const sfx_scene_t kForest = {
    "forest",
    9,
    {
        // 0 the stream: ripples flow from the far bank (north) towards the front (south), slightly left
        {SFX_WATER, {40, 198, 182, 296}, {198, 292, 120, 520, 40, 22, 1300, 160, 70, 600, 380}, 0, 0, 0, 0},
        // 1 the clouds keep drifting left (wrap round outside the window of sky), moon and leaves in front
        {SFX_CLOUD, {96, 2, 332, 142}, {0, 1, 210, 222, 256, 1, 1, 700}, 0, 0, 0, 0},
        // 2-5 plants sway left and right, each group in its own rhythm
        {SFX_WIND, {214, 0, 336, 112}, {'A', 5200, 9, 520, 120, 91}, 0, 0, 0, 0},
        {SFX_WIND, {268, 140, 352, 272}, {'B', 4300, 13, 400, 110, 92}, 0, 0, 0, 0},
        {SFX_WIND, {4, 170, 124, 302}, {'C', 4700, 11, 440, 120, 93}, 0, 0, 0, 0},
        {SFX_WIND, {40, 284, 262, 352}, {'D', 6100, 7, 520, 100, 94}, 0, 0, 0, 0},
        // 6 fireflies: wander around where they were painted and blink irregularly
        {SFX_FIREFLY, {60, 120, 352, 320}, {9, 3, 255, 236, 140, 260, 900, 95, 138},
         kForestFireflies, (int)(sizeof(kForestFireflies) / sizeof(kForestFireflies[0])), 0, 0},
        // 7 breathing: back and flank only, head and paws stay put
        {SFX_BREATH, {275, 226, 334, 296}, {292, 240, 14, 384, 4300, 275, 290, 318, 333, 600, 2600, 410, 10500, 3500, 614},
         0, 0, 0, 0},
        // 8 face: the sleeping-cat timeline of the 20-keyframe master
        {SFX_FACE, {181, 235, 257, 283}, {14000}, 0, 0,
         kSleepFace, (int)(sizeof(kSleepFace) / sizeof(kSleepFace[0]))},
    },
};

const sfx_scene_t* sfx_scene_forest(void) {
    return &kForest;
}

// Rainy window: drops run down the glass, the city lights' reflections shimmer on the lake, the
// lamp next to the cat flickers softly and its reflection on the wooden sill follows; the cat falls asleep.
static const sfx_scene_t kRain = {
    "rain",
    8,
    {
        // 0 the lake behind the glass: small ripples, the lights' reflections break up and reform
        {SFX_WATER, {60, 180, 346, 252}, {182, 250, 60, 180, 70, 40, 500, 170, 70, 500, 0}, 0, 0, 0, 0},
        // 1 the lamp by the window: a soft, slow change of its light
        {SFX_HALO, {0, 170, 90, 290}, {16, 226, 0, 64, 14, 260, 101}, 0, 0, 0, 0},
        // 2 its reflection on the wooden sill follows the same kind of flicker
        {SFX_FLOOR, {24, 250, 312, 306}, {300, 40, 18, 240, 160}, 0, 0, 0, 0},
        // 3 the drops painted on the glass slide slowly down, each trail at its own pace, stopping
        //   and going; at the sill they fade and come round again from the top
        {SFX_TRAIL, {52, 8, 348, 252}, {640, 2200, 10, 250, 18, 41, 1600, 200}, 0, 0, 0, 0},
        // 4 more raindrops run down the glass in fits and starts
        {SFX_RAIN, {52, 8, 348, 252}, {22, 14, 48, 760, 18, 150, 102, 14, 246, 60, 344, 600, 5000, 34}, 0, 0, 0, 0},
        // 5 lightning outside the window every 6 s: the view lights up (the drops on the glass too),
        //   a new bolt each time
        {SFX_FLASH, {52, 8, 348, 252}, {6000, 230, 57, 112, 236, 18, 100, 116, 270}, 0, 0, 0, 0},
        // 6 breathing: back and flank only, head and paws stay put
        {SFX_BREATH, {265, 232, 325, 296}, {293, 243, 14, 470, 4300, 265, 282, 307, 324, 600, 2600, 410, 10500, 3500, 614},
         0, 0, 0, 0},
        // 7 face: the sleeping-cat timeline of the 20-keyframe master
        {SFX_FACE, {177, 238, 247, 283}, {14000}, 0, 0,
         kSleepFace, (int)(sizeof(kSleepFace) / sizeof(kSleepFace[0]))},
    },
};

const sfx_scene_t* sfx_scene_rain(void) {
    return &kRain;
}
