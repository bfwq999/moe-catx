// test_rig_render_incremental_preview.cc — 增量脏矩形渲染 vs 预览 golden（design §19.5，T-IR2b）。
//
// 与 test_digital_human_render_consistency 的关系：后者守护「rig_render 整帧 == 预览 golden」，
// 本测试守护「**增量路径** rig_render_clip 累积结果 == 预览 golden」——即每个表情在
// ①静止跳过 + ②脏区送显 + ③局部重绘 全开的真实运行路径下，画面仍与预览器逐帧一致。
// 判据沿用同口径：整屏 / 眼区 / 眉区 / 嘴区差异占比阈值 + 身份检查（自身 < 其他表情最小×1.5），
// 阈值依据同 render_consistency（两种渲染管线的固有采样差，非结构性错误）。
#ifndef UNITY_INCLUDE_DOUBLE
#define UNITY_INCLUDE_DOUBLE
#endif
#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif
#ifndef kRefDir
#define kRefDir DH_REF_DIR
#endif

namespace {

const int W = 360, H = 360;

uint8_t* read_all(const char* path, size_t* out) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t* b = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!b || fread(b, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) { free(b); fclose(f); return nullptr; }
    fclose(f); *out = static_cast<size_t>(n); return b;
}

RigTheme* load(const char* path) {
    size_t n = 0; uint8_t* b = read_all(path, &n); if (!b) return nullptr;
    char err[192] = {0}; RigTheme* t = nullptr;
    if (rig_pack_load(b, n, &t, err, sizeof(err)) != RIG_OK) printf("  加载失败：%s\n", err);
    free(b); return t;
}

// 读 24bpp BMP（自下而上），返回 RGB888 平面（与 render_consistency 同口径）。
struct RefImg { int w, h; uint8_t* rgb; };
RefImg load_ref(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    TEST_ASSERT_NOT_NULL_MESSAGE(buf, "参考帧读取失败（确认 DH_REF_DIR 指向 data/）");
    int w = 0, h = 0, off = 0;
    memcpy(&off, buf + 10, 4);
    memcpy(&w, buf + 18, 4);
    memcpy(&h, buf + 22, 4);
    h = h < 0 ? -h : h;
    const int row = (w * 3 + 3) & ~3;
    RefImg r{w, h, static_cast<uint8_t*>(malloc(static_cast<size_t>(w) * h * 3))};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int src = off + ((h - 1 - y) * row) + x * 3;
            const int dst = (y * w + x) * 3;
            r.rgb[dst] = buf[src + 2]; r.rgb[dst + 1] = buf[src + 1]; r.rgb[dst + 2] = buf[src];
        }
    free(buf);
    return r;
}

// C 565 帧解包到 888 与参考比较，返回差异像素占比（逐通道容差 8/255）。
double diff_region(const uint16_t* fb, const uint8_t* ref, int rw,
                   int x0, int y0, int x1, int y1) {
    int cnt = 0, den = 0;
    for (int y = y0; y < y1 && y < H; ++y)
        for (int x = x0; x < x1 && x < W && x < rw; ++x) {
            const uint16_t px = fb[y * W + x];
            const int r = ((px >> 11) & 0x1F) << 3;
            const int g = ((px >> 5) & 0x3F) << 2;
            const int b = (px & 0x1F) << 3;
            const int i = (y * rw + x) * 3;
            const int dr = r > ref[i] ? r - ref[i] : ref[i] - r;
            const int dg = g > ref[i + 1] ? g - ref[i + 1] : ref[i + 1] - g;
            const int db = b > ref[i + 2] ? b - ref[i + 2] : ref[i + 2] - b;
            int m = dr > dg ? dr : dg; m = m > db ? m : db;
            if (m > 8) ++cnt;
            ++den;
        }
    return den ? cnt * 100.0 / den : 0.0;
}

// 阈值与 ROI：与 render_consistency 完全一致（同口径、同依据）。
const double kTolWhole = 20.0;
const double kTolEye = 12.0;
const double kTolEyeSub = 18.0;
const double kTolBrow = 8.0;
const double kTolMouth = 20.0;
const int EYE[4] = {60, 300, 60, 180};
const int EYE_L[4] = {110, 185, 115, 170};
const int EYE_R[4] = {215, 290, 115, 170};
const int BROW[4] = {60, 300, 60, 110};
const int MOUTH[4] = {60, 300, 190, 305};

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// 每个表情：首帧整帧（中性）→ 之后全部走 rig_render_clip 增量脏矩形路径 → 稳定帧 vs 预览 golden。
static void test_incremental_matches_preview_reference(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }
    rig_rule_set_enabled(r, "blink", false);   // 隔离眨眼脉冲（与导出工具/参考帧同口径）

    static uint16_t fb[W * H];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};
    memset(fb, 0, sizeof(fb));

    // 预加载全部参考帧（按表情名，与主题声明一致）。
    RefImg* refs = static_cast<RefImg*>(malloc(sizeof(RefImg) * t->expr_count));
    for (int i = 0; i < t->expr_count; ++i) {
        char p[512];
        snprintf(p, sizeof(p), "%s/%s.bmp", kRefDir, t->exprs[i].name);
        refs[i] = load_ref(p);
    }

    int ok = 0;
    for (int i = 0; i < t->expr_count; ++i) {
        const char* name = t->exprs[i].name;
        // ① 首帧整帧：回中性并全画一次（等同 PresentFrame 的 need_clear_ 首帧路径）。
        rig_rule_reset(r, 0);
        const double* v = rig_rule_update(r, 16);
        rig_render_clip(t, sc, v, &surf, nullptr, true, nullptr);

        // ② 播放该表情，之后每一帧都走**增量**路径（clip=NULL，内部脏区驱动）。
        TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, name, nullptr), "表情被引擎拒绝");
        const double in_ms = t->exprs[i].has_in ? t->exprs[i].in_ms : 0;
        const double hold_ms = t->exprs[i].has_hold ? t->exprs[i].hold_ms : 0;
        const int in_steps = static_cast<int>(in_ms / 16) + 1;
        const int hold_steps = t->exprs[i].has_hold ? static_cast<int>(hold_ms / 16 / 2) : 2;
        for (int s = 0; s < in_steps + hold_steps; ++s) {
            v = rig_rule_update(r, 16);
            RigClipRect dirty{};
            rig_render_clip(t, sc, v, &surf, nullptr, false, &dirty);   // 增量
        }

        const double dw = diff_region(fb, refs[i].rgb, refs[i].w, 0, 0, W, H);
        const double de = diff_region(fb, refs[i].rgb, refs[i].w, EYE[0], EYE[2], EYE[1], EYE[3]);
        const double de_l = diff_region(fb, refs[i].rgb, refs[i].w, EYE_L[0], EYE_L[2], EYE_L[1], EYE_L[3]);
        const double de_r = diff_region(fb, refs[i].rgb, refs[i].w, EYE_R[0], EYE_R[2], EYE_R[1], EYE_R[3]);
        const double dbrow = diff_region(fb, refs[i].rgb, refs[i].w, BROW[0], BROW[2], BROW[1], BROW[3]);
        const double dm = diff_region(fb, refs[i].rgb, refs[i].w, MOUTH[0], MOUTH[2], MOUTH[1], MOUTH[3]);

        // 身份检查：与自身参考的差异须明显小于与「其他表情」参考的最小差异。
        double other_min = 100.0;
        for (int j = 0; j < t->expr_count; ++j) {
            if (j == i) continue;
            const double d = diff_region(fb, refs[j].rgb, refs[j].w, 0, 0, W, H);
            if (d < other_min) other_min = d;
        }
        printf("  %-12s 整屏=%5.2f%% 眼区=%5.2f%%(L=%5.2f%% R=%5.2f%%) 眉=%5.2f%% 嘴区=%5.2f%% (自身vs其他最小=%5.2f%%)\n",
               name, dw, de, de_l, de_r, dbrow, dm, other_min);
        TEST_ASSERT_TRUE_MESSAGE(dw < other_min * 1.5, "增量渲染结果更接近其他表情（身份错乱）");
        TEST_ASSERT_TRUE_MESSAGE(de < kTolEye, "增量：整眼区与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(de_l < kTolEyeSub, "增量：左眼与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(de_r < kTolEyeSub, "增量：右眼与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(dbrow < kTolBrow, "增量：眉区与预览参考不一致");
        TEST_ASSERT_TRUE_MESSAGE(dm < kTolMouth, "增量：嘴区与预览参考不一致");
        ++ok;

        rig_rule_reset(r, 0);   // 回中性，准备下一个表情
    }

    printf("  增量 vs 预览：%d/%d 表情一致\n", ok, t->expr_count);
    TEST_ASSERT_EQUAL_INT(t->expr_count, ok);

    for (int i = 0; i < t->expr_count; ++i) free(refs[i].rgb);
    free(refs);
    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_incremental_matches_preview_reference);
    return UNITY_END();
}
