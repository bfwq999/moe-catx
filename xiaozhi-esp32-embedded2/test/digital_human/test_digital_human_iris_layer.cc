// test_digital_human_iris_layer.cc — 回归锁：遮罩图层必须绘制 frames 部件（虹膜）。
//
// 背景（2026-10-24 设备 bug）：rig_render.c 遮罩离屏图层曾按 image_index<0 跳过
// frames 部件，导致 iris_l/iris_r（frames 类型，图在 frames[].image）从不进遮罩图层、
// 直画路径又因 clip>=0 被跳过——虹膜层从未被绘制，画面虹膜全靠中性底图的烘焙虹膜补位。
// 稳态（遮罩全开）看不出来；眨眼遮罩收窄时缝内只剩白眼球层，即「白眼无虹膜」。
// 全部既有 UT 未覆盖：渲染类 UT 均禁用眨眼 + 稳定帧，从不触发遮罩收窄。
//
// 断言（修复前后实测，WRONGED + 眨眼开启 + dt=33ms 增量渲染）：
//   ① 稳态虹膜暗像素：修复前 262（仅底图烘焙虹膜）→ 修复后 1885（真实虹膜层）。
//      阈值 800：锁「frames 部件被遮罩图层真实绘制」，且修复前必挂。
//   ② 眨眼全程虹膜暗像素无塌陷：修复前半闭帧塌至 0 → 阈值 150：修复后最低 369（全闭睫毛线）。

#define UNITY_INCLUDE_DOUBLE
#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

static uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
        free(buf); fclose(f); return nullptr;
    }
    fclose(f);
    *out_size = static_cast<size_t>(n);
    return buf;
}

static const int W = 360, H = 360;
static uint16_t fb[W * H];

// 虹膜存在性：bbox 内暗像素（亮度 < 120）计数。真实虹膜层绘制后计数远高于仅底图烘焙虹膜。
static int dark_in(const uint16_t* f, int x0, int y0, int x1, int y1) {
    int cnt = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const uint16_t px = f[y * W + x];
            const int r = ((px >> 11) & 0x1F) << 3;
            const int g = ((px >> 5) & 0x3F) << 2;
            const int b = (px & 0x1F) << 3;
            if ((r * 299 + g * 587 + b * 114) / 1000 < 120) ++cnt;
        }
    return cnt;
}

void setUp(void) {}
void tearDown(void) {}

static void test_iris_drawn_in_mask_layer(void) {
    size_t size = 0;
    uint8_t* buf = read_all(kThemeBin, &size);
    TEST_ASSERT_NOT_NULL_MESSAGE(buf, "主题包读取失败");
    if (!buf) return;
    char err[192] = {0};
    RigTheme* t = nullptr;
    TEST_ASSERT_EQUAL_MESSAGE(RIG_OK, rig_pack_load(buf, size, &t, err, sizeof(err)), err);
    if (!t) { free(buf); return; }
    free(buf);

    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};

    // ① 稳态：WRONGED 最强档（与设备 PlayByName 同源路径），眨眼禁用，虹膜层必须真实绘制。
    rig_rule_set_enabled(r, "blink", false);
    rig_rule_reset(r, 0);
    for (int s = 0; s < 4; ++s) rig_rule_update(r, 16);
    TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, "WRONGED", nullptr), "WRONGED 被引擎拒绝");
    for (int s = 0; s < 50; ++s) {
        const double* v = rig_rule_update(r, 33);
        rig_render(t, sc, v, &surf, true);
    }
    const int steady_l = dark_in(fb, 97, 167, 156, 232);
    const int steady_r = dark_in(fb, 203, 167, 261, 229);
    printf("  稳态虹膜暗像素 L=%d R=%d\n", steady_l, steady_r);
    TEST_ASSERT_TRUE_MESSAGE(steady_l > 800, "左虹膜未由遮罩图层绘制（仅底图烘焙虹膜补位）");
    TEST_ASSERT_TRUE_MESSAGE(steady_r > 800, "右虹膜未由遮罩图层绘制（仅底图烘焙虹膜补位）");

    // ② 眨眼全程：真实 dt + 增量渲染，遮罩收窄的每一帧虹膜不得消失。
    rig_rule_set_enabled(r, "blink", true);
    rig_rule_reset(r, 0);
    for (int s = 0; s < 4; ++s) rig_rule_update(r, 16);
    rig_rule_play(r, "WRONGED", nullptr);
    int min_l = 1 << 30;
    int min_r = 1 << 30;
    const int steps = static_cast<int>(12000 / 33.0);   // 12s，必然覆盖多次眨眼（间隔 2.4~5.2s）
    for (int s = 0; s < steps; ++s) {
        const double* v = rig_rule_update(r, 33);
        rig_render(t, sc, v, &surf, false);
        const int dl = dark_in(fb, 97, 167, 156, 232);
        const int dr = dark_in(fb, 203, 167, 261, 229);
        if (dl < min_l) min_l = dl;
        if (dr < min_r) min_r = dr;
    }
    printf("  眨眼全程虹膜暗像素最低 L=%d R=%d\n", min_l, min_r);
    TEST_ASSERT_TRUE_MESSAGE(min_l > 150, "眨眼过程左虹膜丢失（遮罩半闭帧白眼）");
    TEST_ASSERT_TRUE_MESSAGE(min_r > 150, "眨眼过程右虹膜丢失（遮罩半闭帧白眼）");

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_iris_drawn_in_mask_layer);
    return UNITY_END();
}
