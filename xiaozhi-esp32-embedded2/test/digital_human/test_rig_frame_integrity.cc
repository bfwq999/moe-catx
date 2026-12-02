// test_rig_frame_integrity.cc — 渲染帧完整性回归锁（2026-11-03「底图丢失」缺陷驱动）。
//
// 缺陷复盘：懒展开（rig_image_pixels）在 PSRAM 紧张时可能返回 NULL；原实现里该失败发生在
// 「acc 已清零、逐层合成途中」，blit 对 NULL 像素静默跳过 → 半成品（缺底图）被量化提交 →
// 底图整块变黑、只剩眼嘴（REPL 连续切表情下必现）。修复为两阶段取像：清底前取齐本帧全部
// 像素，任一失败整帧放弃（返回 -1、脏区置空），acc/stage/prev 快照均未触碰。
//
// 本测试用「对大小恰为某素材展开字节数的分配返回失败」的内存钩子，在 host 上精确复现
// 「部分素材展开失败」场景，锁死三条契约：
//   UT1 淘汰正确性：小预算下 LRU 逐出 + 重展开，像素与全量展开参考逐字节一致；
//   UT2 失败如实上报：展开失败返回 NULL（不再吞错）；
//   UT3 整帧放弃：任一素材展开失败 → rig_render_clip 返回 -1，目标画布**一字节不动**；
//   UT4 切表情增量帧放弃（用户场景复现）：失败帧不破坏上一完整帧，恢复后正常出帧。
//
// 运行：ctest --test-dir <build> -R rig_frame_integrity --output-on-failure

#define UNITY_INCLUDE_DOUBLE
#include "unity.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

namespace {

// ── 内存钩子：可精确对「大小 == 某素材展开字节数」的分配制造失败 ──────────────
bool g_fail_image_allocs = false;
std::vector<size_t> g_fail_sizes;

void* test_alloc(size_t n) {
    if (g_fail_image_allocs) {
        for (const size_t s : g_fail_sizes) {
            if (s == n) return nullptr;  // 恰为素材展开大小 → 模拟 PSRAM 拿不到该大块
        }
    }
    return malloc(n);
}
void test_free(void* p) { free(p); }

struct ThemeDeleter {
    void operator()(RigTheme* t) const { rig_theme_free(t); }
};

using ThemePtr = std::unique_ptr<RigTheme, ThemeDeleter>;

ThemePtr load_theme() {
    FILE* f = fopen(kThemeBin, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "主题包打不开：" kThemeBin);
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> buf(static_cast<size_t>(n));
    TEST_ASSERT_EQUAL_UINT(n, static_cast<long>(fread(buf.data(), 1, buf.size(), f)));
    fclose(f);
    char err[192] = {0};
    RigTheme* t = nullptr;
    TEST_ASSERT_EQUAL_INT(RIG_OK, rig_pack_load(buf.data(), buf.size(), &t, err, sizeof(err)));
    return ThemePtr(t);
}

// 收集全部素材的展开字节数（分配失败钩子的命中集合）。
std::vector<size_t> collect_image_sizes(const RigTheme* t) {
    std::vector<size_t> sizes;
    for (int i = 0; i < t->image_count; ++i) {
        const size_t need = static_cast<size_t>(t->images[i].w) * t->images[i].h * 4u;
        if (need > 0) sizes.push_back(need);
    }
    return sizes;
}

// 选一个「画布字节数不在素材大小集合里」的边长，保证失败钩子不误伤合成累积缓冲。
int pick_canvas_dim(const std::vector<size_t>& image_sizes) {
    for (int d = 16; d < 512; ++d) {
        const size_t acc = static_cast<size_t>(d) * d * 4u;
        bool collide = false;
        for (const size_t s : image_sizes) {
            if (s == acc) { collide = true; break; }
        }
        if (!collide) return d;
    }
    return -1;
}

}  // namespace

// UT1：小预算下 LRU 淘汰 + 重展开，展开结果与全量展开参考逐字节一致。
void ut1_lru_evict_reexpand_matches_reference(void) {
    ThemePtr ref = load_theme();
    TEST_ASSERT_TRUE_MESSAGE(rig_theme_materialize_all(ref.get()), "参考主题全量展开失败");
    ThemePtr t = load_theme();
    // 64KB 预算 << 任一大素材：逐素材取像必然边取边淘汰，覆盖「逐出→再展开」全路径。
    rig_theme_set_pixel_cache_budget(t.get(), 64u * 1024u);
    for (int i = 0; i < t->image_count; ++i) {
        const uint8_t* px = rig_image_pixels(t.get(), i);
        TEST_ASSERT_NOT_NULL_MESSAGE(px, "小预算下取像不应失败（淘汰兜底）");
        const size_t need = static_cast<size_t>(t->images[i].w) * t->images[i].h * 4u;
        TEST_ASSERT_EQUAL_MEMORY(ref->images[i].rgba, px, need);
    }
}

// UT2：分配失败时 rig_image_pixels 如实返回 NULL（不吞错、不返回野指针）。
void ut2_alloc_failure_returns_null(void) {
    ThemePtr t = load_theme();
    g_fail_sizes = collect_image_sizes(t.get());
    g_fail_image_allocs = true;
    // 任取若干素材：其展开分配恰好命中失败集合 → 必须返回 NULL。
    for (int i = 0; i < t->image_count; i += 7) {
        const uint8_t* px = rig_image_pixels(t.get(), i);
        TEST_ASSERT_NULL_MESSAGE(px, "分配被钩子拒绝时应返回 NULL");
    }
    g_fail_image_allocs = false;
}

// UT3：任一素材展开失败 → 整帧放弃（返回 -1、脏区空），目标画布一字节不动。
void ut3_full_frame_aborted_canvas_untouched(void) {
    ThemePtr t = load_theme();
    g_fail_sizes = collect_image_sizes(t.get());
    const int dim = pick_canvas_dim(g_fail_sizes);
    TEST_ASSERT_TRUE_MESSAGE(dim > 0, "找不到不与素材大小冲突的画布边长");

    RigSurface surf;
    std::vector<uint8_t> fb(static_cast<size_t>(dim) * dim * 2u, 0x5A);  // 哨兵填充
    surf.pixels = fb.data();
    surf.width = dim;
    surf.height = dim;
    surf.stride_bytes = dim * 2;
    surf.format = RIG_FMT_RGB565_LE;

    RigRule* rule = rig_rule_new(t.get());
    TEST_ASSERT_NOT_NULL(rule);
    RigScratch* sc = rig_scratch_new(t.get());
    TEST_ASSERT_NOT_NULL(sc);
    rig_rule_update(rule, 16);
    const double* v = rig_rule_update(rule, 16);

    g_fail_image_allocs = true;   // 所有素材展开必失败
    RigClipRect dirty{};
    const int rc = rig_render_clip(t.get(), sc, v, &surf, nullptr, true, &dirty);
    g_fail_image_allocs = false;
    TEST_ASSERT_EQUAL_INT(-1, rc);
    TEST_ASSERT_EQUAL_INT(0, dirty.w);
    TEST_ASSERT_EQUAL_INT(0, dirty.h);
    for (const uint8_t b : fb) {
        if (b != 0x5A) {
            TEST_FAIL_MESSAGE("帧放弃后目标画布被改写（半成品上屏回归）");
            break;
        }
    }
    rig_scratch_free(sc);
    rig_rule_free(rule);
}

// UT4：切表情后的增量帧遇展开失败 → 整帧放弃，上一完整帧原样保留（用户场景复现）；
//      钩子解除后恢复出帧。
void ut4_incremental_switch_failure_keeps_last_good_frame(void) {
    ThemePtr t = load_theme();
    TEST_ASSERT_TRUE(t->expr_count > 0);
    g_fail_sizes = collect_image_sizes(t.get());
    const int dim = pick_canvas_dim(g_fail_sizes);
    TEST_ASSERT_TRUE_MESSAGE(dim > 0, "找不到不与素材大小冲突的画布边长");

    RigSurface surf;
    std::vector<uint8_t> fb(static_cast<size_t>(dim) * dim * 2u, 0);
    surf.pixels = fb.data();
    surf.width = dim;
    surf.height = dim;
    surf.stride_bytes = dim * 2;
    surf.format = RIG_FMT_RGB565_LE;

    RigRule* rule = rig_rule_new(t.get());
    TEST_ASSERT_NOT_NULL(rule);
    RigScratch* sc = rig_scratch_new(t.get());
    TEST_ASSERT_NOT_NULL(sc);

    // ① 基线：中性整帧成功出帧。
    rig_rule_update(rule, 16);
    const double* v = rig_rule_update(rule, 16);
    TEST_ASSERT_TRUE_MESSAGE(rig_render_clip(t.get(), sc, v, &surf, nullptr, true, nullptr) > 0,
                             "中性整帧应成功");
    const std::vector<uint8_t> baseline = fb;  // 上一完整帧快照

    // ② 切表情（用户 REPL 连续切表情的引擎层等价动作）→ 失败帧不得破坏基线。
    TEST_ASSERT_TRUE(rig_rule_play(rule, t->exprs[0].name, nullptr));
    rig_rule_update(rule, 16);
    v = rig_rule_update(rule, 16);
    g_fail_image_allocs = true;
    RigClipRect dirty{};
    const int rc = rig_render_clip(t.get(), sc, v, &surf, nullptr, false, &dirty);
    g_fail_image_allocs = false;
    TEST_ASSERT_EQUAL_INT(-1, rc);
    TEST_ASSERT_EQUAL_INT(0, dirty.w);
    TEST_ASSERT_EQUAL_MEMORY(baseline.data(), fb.data(), fb.size());

    // ③ 恢复：淘汰腾出空间后重展开，下一帧正常出帧且画面确实变化。
    const int rc2 = rig_render_clip(t.get(), sc, v, &surf, nullptr, false, &dirty);
    TEST_ASSERT_TRUE_MESSAGE(rc2 >= 0 && dirty.w > 0, "恢复后应成功出帧");
    TEST_ASSERT_NOT_EQUAL_MESSAGE(0, memcmp(baseline.data(), fb.data(), fb.size()),
                                  "恢复帧应与失败前基线不同（表情切换生效）");

    rig_scratch_free(sc);
    rig_rule_free(rule);
}

extern "C" void setUp(void) {
    g_fail_image_allocs = false;
    g_fail_sizes.clear();
}
extern "C" void tearDown(void) {
    g_fail_image_allocs = false;
    g_fail_sizes.clear();
}

int main(void) {
    // 内存钩子全程接管（含主题装载；失败谓词仅命中「恰为素材展开大小」的分配）。
    rig_mem_set(test_alloc, test_free);
    UNITY_BEGIN();
    RUN_TEST(ut1_lru_evict_reexpand_matches_reference);
    RUN_TEST(ut2_alloc_failure_returns_null);
    RUN_TEST(ut3_full_frame_aborted_canvas_untouched);
    RUN_TEST(ut4_incremental_switch_failure_keeps_last_good_frame);
    return UNITY_END();
}
