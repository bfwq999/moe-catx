// test_rig_render.cc — 合成器像素级断言（AC-52 / 55）。
//
// 纯 host 测试：把一块 malloc 内存包成 RigSurface（与 QEMU 离屏 stage 同格式同代码路径），
// 对渲染结果逐像素断言：
//   ① 中性帧与底图 skin 的差异集中在「应被上层部件覆盖」的像素上（皮肤被正确绘制）；
//   ② 遮罩部件被 clip 的图层按形状裁剪（闭上时该列不合成，睁开时合成）；
//   ③ 表达式改变画面（眨眼 / 表情切换产生可测差异）；
//   ④ 缩放正确（画布为逻辑空间一半时，有效像素落在左上四分之一区域）。

#define UNITY_INCLUDE_DOUBLE  // 参数边界断言需要双精度

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif
#ifndef kFixtures
#define kFixtures DH_FIXTURES_DIR
#endif

static uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = (uint8_t*)malloc((size_t)n);
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return nullptr; }
    fclose(f);
    *out_size = (size_t)n;
    return buf;
}

static RigTheme* load(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, size, &t, err, sizeof(err)) != RIG_OK) {
        printf("  加载 %s 失败：%s\n", path, err);
        free(buf);
        return nullptr;
    }
    free(buf);
    // 懒展开（20261102_dh-lazy-pixel / AC-83）后装载期 images[].rgba 为 NULL；
    // 本组测试直接按 im->rgba 采样底图做像素级对照，故先全量展开（host 内存充裕）。
    if (!rig_theme_materialize_all(t)) {
        printf("  展开 %s 像素失败\n", path);
        rig_theme_free(t);
        return nullptr;
    }
    return t;
}

static uint16_t rgb565_of(const uint8_t* rgba) {
    return (uint16_t)(((rgba[0] >> 3) << 11) | ((rgba[1] >> 2) << 5) | (rgba[2] >> 3));
}

/** 与底图同位置像素的差异数（采样；用于衡量上层部件覆盖范围）。 */
static int diff_against_image(const RigTheme* t, const uint16_t* fb, int W, int H, int img) {
    const RigImageDef* im = &t->images[img];
    int diff = 0;
    for (int y = 0; y < H; y += 3)
        for (int x = 0; x < W; x += 3) {
            const uint8_t* p = im->rgba + ((size_t)y * im->w + x) * 4;
            if (fb[y * W + x] != rgb565_of(p)) ++diff;
        }
    return diff;
}

void setUp(void) {}
void tearDown(void) {}

// AC-52.1：中性帧——皮肤被完整绘制（绝大多数采样点与底图一致），
// 且上层部件在眼/嘴等区域产生差异（否则说明只画了底图、部件没合成）。
static void test_neutral_frame_composes(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    const int skin = rig_theme_find_image(t, "assets/face/skin.png");
    TEST_ASSERT_TRUE(skin >= 0);

    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }

    const int W = 360, H = 360;
    static uint16_t fb[360 * 360];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};
    const double* v = rig_rule_update(r, 16);
    const int drawn = rig_render(t, sc, v, &surf, true);
    TEST_ASSERT_TRUE(drawn > 0);

    int same = 0, total = 0;
    for (int y = 0; y < H; y += 3)
        for (int x = 0; x < W; x += 3) {
            const uint8_t* p = t->images[skin].rgba + ((size_t)y * 360 + x) * 4;
            ++total;
            if (fb[y * W + x] == rgb565_of(p)) ++same;
        }
    printf("  中性帧：绘制 %d 个部件，与底图一致 %d/%d\n", drawn, same, total);
    // 皮肤占画面绝大多数：一致率应很高（上层部件只覆盖小面积）
    TEST_ASSERT_TRUE_MESSAGE(same > total * 0.8, "皮肤未被正确绘制");
    // 但必须存在差异（眼/嘴/眉等上层部件真的合成了）
    TEST_ASSERT_TRUE_MESSAGE(total - same > 50, "上层部件没有产生任何差异");

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-52.2：眨眼（Blink=1）应改变眼部像素；解除后应还原（帧内容回到接近中性）。
static void test_blink_changes_eye_pixels(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    const int skin = rig_theme_find_image(t, "assets/face/skin.png");
    TEST_ASSERT_TRUE(skin >= 0);

    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }

    const int W = 360, H = 360;
    static uint16_t fb[360 * 360];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};

    const double* v = rig_rule_update(r, 16);
    rig_render(t, sc, v, &surf, true);
    static uint16_t neutral[360 * 360];
    memcpy(neutral, fb, sizeof(fb));

    rig_rule_set_manual(r, "Blink", 1.0);
    v = rig_rule_update(r, 16);
    rig_render(t, sc, v, &surf, true);
    int diff = diff_against_image(t, fb, W, H, skin);
    int diff_neutral = diff_against_image(t, neutral, W, H, skin);
    printf("  闭眼帧与底图差异 %d，中性帧差异 %d\n", diff, diff_neutral);
    TEST_ASSERT_TRUE_MESSAGE(diff != diff_neutral, "眨眼没有改变画面");

    rig_rule_clear_manual(r, "Blink");
    v = rig_rule_update(r, 16);
    rig_render(t, sc, v, &surf, true);
    TEST_ASSERT_EQUAL_INT(0, memcmp(fb, neutral, sizeof(fb)));  // 完全还原

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-52.3：切换表情产生可测差异（且每个表情都能跑完一整帧渲染）。
static void test_expressions_change_frame(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }

    const int W = 360, H = 360;
    static uint16_t fb[360 * 360];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};

    const double* v = rig_rule_update(r, 16);
    rig_render(t, sc, v, &surf, true);
    static uint16_t neutral[360 * 360];
    memcpy(neutral, fb, sizeof(fb));

    int changed = 0;
    for (int i = 0; i < t->expr_count; ++i) {
        TEST_ASSERT_TRUE(rig_rule_play(r, t->exprs[i].name, nullptr));
        for (int k = 0; k < 40; ++k) rig_rule_update(r, 16);
        v = rig_rule_update(r, 16);
        TEST_ASSERT_TRUE(rig_render(t, sc, v, &surf, true) > 0);
        if (memcmp(fb, neutral, sizeof(fb)) != 0) ++changed;
    }
    printf("  %d/%d 个表情的最终帧与中性帧不同\n", changed, t->expr_count);
    TEST_ASSERT_TRUE_MESSAGE(changed >= t->expr_count - 1, "多数表情应产生可见差异");

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-52.4：缩放正确——半尺寸画布的每个采样点应等于全尺寸画布对应点的像素
// （点采样最近邻；允许上层部件边界处少量差异，一致率应极高）。
static void test_half_size_canvas(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }

    static uint16_t full[360 * 360];
    const RigSurface full_surf = {full, 360, 360, 720, RIG_FMT_RGB565_LE};
    const double* v = rig_rule_update(r, 16);
    TEST_ASSERT_TRUE(rig_render(t, sc, v, &full_surf, true) > 0);

    const int W = 180, H = 180;
    static uint16_t fb[180 * 180];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};
    v = rig_rule_update(r, 16);
    TEST_ASSERT_TRUE(rig_render(t, sc, v, &surf, true) > 0);

    int same = 0, total = 0, nonblack = 0;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            ++total;
            if (fb[y * W + x] == full[y * 2 * 360 + x * 2]) ++same;
            if (fb[y * W + x] != 0) ++nonblack;
        }
    printf("  半尺寸画布：与全尺寸降采样一致 %d/%d，非黑 %d\n", same, total, nonblack);
    TEST_ASSERT_TRUE_MESSAGE(same > total * 0.9, "缩放映射不正确");
    TEST_ASSERT_TRUE(nonblack > 1000);

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-52.5：夹具主题的遮罩裁剪语义——被 clip 的图层只在遮罩列区间内可见。
// min.bin：逻辑 64×64；遮罩 columns x0=8/step=1/n=16（列区间 x∈[8,23]），base 形状
// open: top=16/bot=48；被裁剪的 pupil 铺在 [16,24,32,16]，素材是蓝紫棋盘格
// （B 通道显著高于 R 通道，可与灰色底图区分）。
static void test_mask_clip_with_fixture(void) {
    std::string p(kFixtures);
    p += "/min.bin";
    RigTheme* t = load(p.c_str());
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    TEST_ASSERT_EQUAL_DOUBLE(64, t->logic_w);
    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }

    const int W = 64, H = 64;
    static uint16_t fb[64 * 64];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};
    const double* v = rig_rule_update(r, 16);
    TEST_ASSERT_TRUE(rig_render(t, sc, v, &surf, true) > 0);

    // pupil 特征：蓝色通道显著高于红色通道
    auto is_pupil = [](uint16_t c) {
        return (int)(c & 0x1F) > (int)((c >> 11) & 0x1F) + 5;
    };
    int inside = 0, outside = 0;
    for (int y = 24; y < 40; ++y)          // pupil 的纵向范围
        for (int x = 16; x < 48; ++x) {    // pupil 的横向范围
            if (!is_pupil(fb[y * W + x])) continue;
            if (x <= 23) ++inside;         // 遮罩列区间内
            else ++outside;                // 列区间外应被裁掉
        }
    printf("  遮罩列内 pupil 像素 %d，列外 %d\n", inside, outside);
    TEST_ASSERT_TRUE_MESSAGE(inside > 0, "遮罩列内应看到被裁剪的图层内容");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, outside, "遮罩列外不应有图层内容");

    // 闭嘴（OpenAmt=0 → shape 权重推向 shut：top=bot=32，该列不合成）后 pupil 应整体消失
    rig_rule_set_manual(r, "OpenAmt", 0.0);
    v = rig_rule_update(r, 16);
    TEST_ASSERT_TRUE(rig_render(t, sc, v, &surf, true) > 0);
    int shut_inside = 0;
    for (int y = 24; y < 40; ++y)
        for (int x = 16; x < 48; ++x)
            if (is_pupil(fb[y * W + x])) ++shut_inside;
    printf("  闭嘴后 pupil 像素 %d\n", shut_inside);
    TEST_ASSERT_EQUAL_INT(0, shut_inside);

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

// AC-52.6 / V20-3：第二个主题（部件名 / 参数名 / 素材名全部不同）**不改一行代码**即可
// 加载并合成出非空画面——这是「形象完全由资源描述驱动」的直接证据。
static void test_second_theme_renders(void) {
    std::string p(kFixtures);
    p += "/alt.bin";
    RigTheme* t = load(p.c_str());
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    TEST_ASSERT_EQUAL_STRING("rigtest-alt", t->theme_id);
    TEST_ASSERT_EQUAL_DOUBLE(32, t->logic_w);   // 逻辑尺寸也随主题而变
    RigRule* r = rig_rule_new(t);
    RigScratch* sc = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_NOT_NULL(sc);
    if (!r || !sc) { rig_theme_free(t); return; }

    // alt 主题的表达式 SOAR/H
    TEST_ASSERT_TRUE(rig_rule_play(r, "SOAR", "H"));
    const int W = 32, H = 32;
    static uint16_t fb[32 * 32];
    const RigSurface surf = {fb, W, H, W * 2, RIG_FMT_RGB565_LE};
    const double* v = rig_rule_update(r, 16);
    const int drawn = rig_render(t, sc, v, &surf, true);
    TEST_ASSERT_TRUE(drawn > 0);
    int nonblack = 0;
    for (int i = 0; i < W * H; ++i) if (fb[i] != 0) ++nonblack;
    printf("  第二主题（rigtest-alt，逻辑 32×32）：绘制 %d 个部件，非黑像素 %d\n", drawn, nonblack);
    TEST_ASSERT_TRUE(nonblack > 100);

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_neutral_frame_composes);
    RUN_TEST(test_blink_changes_eye_pixels);
    RUN_TEST(test_expressions_change_frame);
    RUN_TEST(test_half_size_canvas);
    RUN_TEST(test_mask_clip_with_fixture);
    RUN_TEST(test_second_theme_renders);
    return UNITY_END();
}
