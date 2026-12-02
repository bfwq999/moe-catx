// test_rig_render_incremental.cc — rig_render_clip 增量脏矩形渲染正确性（design §19.5，T-IR2）。
//
// 铁律断言：同一参数序列下，rig_render_clip（首帧整帧 + 后续 clip=NULL 内部脏区增量）的累积
// 结果，与 rig_render（每帧整帧）逐帧**逐像素一致**——证明脏区完整覆盖所有变化、无漏检残留
// （含 clip→mask 等易漏场景，漏则本测试 memcmp 失败）。
// 辅助：静止帧 out_dirty 为空（①静止跳过）、变化帧 out_dirty 非空（②③脏区非整帧时更小）。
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

struct Seq {
    RigTheme* t; RigRule* r; RigScratch* sa; RigScratch* sb;
    uint16_t* A; uint16_t* B;
    double* prev; size_t vsz;
    bool first; bool have_prev;
    int total, static_frames, nonstatic_frames;
};

// 推进一步：整帧基准 A（rig_render clear=true）与增量 B（rig_render_clip，首帧整帧）逐像素对齐；
// 并按「values 是否与上帧相同」校验 out_dirty（相同→空，不同→非空）。
void step(Seq* s) {
    const double* v = rig_rule_update(s->r, 16);
    const bool same = s->have_prev && memcmp(s->prev, v, sizeof(double) * s->vsz) == 0;
    RigSurface sA = {s->A, W, H, W * 2, RIG_FMT_RGB565_LE};
    RigSurface sB = {s->B, W, H, W * 2, RIG_FMT_RGB565_LE};
    rig_render(s->t, s->sa, v, &sA, true);
    RigClipRect dirty{0, 0, 0, 0};
    rig_render_clip(s->t, s->sb, v, &sB, nullptr, s->first, &dirty);
    // 铁律：增量累积结果 == 整帧结果（逐像素）。
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, memcmp(s->A, s->B, sizeof(uint16_t) * W * H),
                                  "增量累积 != 整帧（脏区漏检/残留）");
    if (same) {
        TEST_ASSERT_TRUE_MESSAGE(dirty.w == 0 || dirty.h == 0, "静止帧 out_dirty 应为空");
        s->static_frames++;
    } else {
        TEST_ASSERT_TRUE_MESSAGE(dirty.w > 0 && dirty.h > 0, "变化帧 out_dirty 不应为空");
        s->nonstatic_frames++;
    }
    memcpy(s->prev, v, sizeof(double) * s->vsz);
    s->have_prev = true; s->first = false; s->total++;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

static void test_incremental_equals_full(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    RigScratch* sa = rig_scratch_new(t);
    RigScratch* sb = rig_scratch_new(t);
    TEST_ASSERT_TRUE(r && sa && sb);
    if (!r || !sa || !sb) { rig_theme_free(t); return; }
    rig_rule_set_enabled(r, "blink", false);   // 隔离眨眼脉冲，序列确定性

    static uint16_t A[W * H];
    static uint16_t B[W * H];
    Seq s{t, r, sa, sb, A, B,
          static_cast<double*>(malloc(sizeof(double) * rig_rule_value_count(r))),
          static_cast<size_t>(rig_rule_value_count(r)), true, false, 0, 0, 0};

    // ① 中性静止（首帧整帧 + 后续静止 → out_dirty 空）
    for (int k = 0; k < 4; ++k) step(&s);
    // ② 切表情（补间 in→hold→out，覆盖眼/嘴/眉/遮罩联动）
    if (t->expr_count > 0) rig_rule_play(r, t->exprs[0].name, nullptr);
    for (int k = 0; k < 34; ++k) step(&s);
    // ③ 表情稳态后再静止
    for (int k = 0; k < 8; ++k) step(&s);
    // ④ 局部位移（set_manual 一个 TX 绑定参数 → 单部件动 → 局部脏区）
    const char* disp = nullptr;
    for (int bi = 0; bi < t->binding_count; ++bi)
        if (t->bindings[bi].prop == RIG_PROP_TX) { disp = t->params[t->bindings[bi].param].name; break; }
    if (disp) {
        rig_rule_set_manual(r, disp, 40.0);
        for (int k = 0; k < 4; ++k) step(&s);
        rig_rule_set_manual(r, disp, -20.0);
        for (int k = 0; k < 4; ++k) step(&s);
        rig_rule_clear_manual(r, disp);
        for (int k = 0; k < 6; ++k) step(&s);
    }
    // ⑤ 收尾静止
    for (int k = 0; k < 10; ++k) step(&s);

    printf("  增量==整帧：%d 帧（静止 %d / 变化 %d），位移参数=%s\n",
           s.total, s.static_frames, s.nonstatic_frames, disp ? disp : "(无TX参数)");
    TEST_ASSERT_TRUE(s.total > 50);
    TEST_ASSERT_TRUE(s.static_frames > 0);     // 确有静止帧且 out_dirty 为空
    TEST_ASSERT_TRUE(s.nonstatic_frames > 0);  // 确有变化帧

    free(s.prev);
    rig_scratch_free(sa); rig_scratch_free(sb); rig_rule_free(r); rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_incremental_equals_full);
    return UNITY_END();
}
