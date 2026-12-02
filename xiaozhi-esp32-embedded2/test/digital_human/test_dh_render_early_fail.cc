// test_dh_render_early_fail.cc — 合成器早退路径的**失败语义**回归锁
// （20261101 真机 175C 现场：「唤醒后没有显示小智数字人」缺陷驱动）。
//
// 缺陷现象（真机日志）：接管日志齐全（"[dhuman] 接管画面: presenting=1"、"play WRONGED"），
// 但**没有** "[dhuman] render loop: 首帧已提交"，且 Unload 时报「渲染任务未确认空闲，2s 超时」。
//
// 根因之一（引擎侧）：rig_render_clip 的两个早退分支
//   ① 入参非法（theme / scratch / values / dst->pixels 为空）；
//   ② 888 累积缓冲 acc 分配失败（360×360×4 = 518,400B **连续块**；8MB PSRAM 上被主题像素
//      与画布挤占后常拿不到）；
// 既**不写 out_dirty**、又**返回 0**（与「静止帧无变化」同值）→ 调用方（数字人渲染任务）
// 按静止帧跳过送显：**每帧都跳过、屏幕永远没有数字人、且没有任何告警日志**。
//
// 修复契约（本测试锁死）：
//   ① 早退一律返回**负值**，并把 out_dirty **显式置零**（调用方据此识别失败并告警）；
//   ② 正常路径返回值 ≥ 0 且 out_dirty 非零（证明 ① 不是恒成立，测试本身有效）。
//
// 断言风格：同时证明「旧实现为何出错」（失败被当成 0/无变化）与「新实现为何正确」
// （负值 + 脏区清零 → 调用方可区分）。

#include "unity.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "rig/rig_pack.h"
#include "rig/rig_render.h"
#include "rig/rig_rule.h"
#include "rig/rig_surface.h"
#include "rig/rig_types.h"

#ifndef DH_THEME_BIN
#define DH_THEME_BIN "../../main/assets/xiaozhi/0/emote.bin"
#endif

namespace {

constexpr int kStageW = 360;
constexpr int kStageH = 360;

uint8_t* read_all(const char* path, size_t* out_size) {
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

RigTheme* load_theme() {
    size_t size = 0;
    uint8_t* buf = read_all(DH_THEME_BIN, &size);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, size, &t, err, sizeof(err)) != RIG_OK) {
        printf("  加载 %s 失败：%s\n", DH_THEME_BIN, err);
        free(buf);
        return nullptr;
    }
    free(buf);
    return t;
}

// 失败注入分配器：模拟「PSRAM 连续块拿不到」（acc 分配失败分支）。
void* failing_alloc(size_t) { return nullptr; }
void plain_free(void* p) { free(p); }

}  // namespace

void setUp(void) {}
void tearDown(void) { rig_mem_set(malloc, free); }

// ① 入参非法 → 返回负值 + out_dirty 显式置零。
static void test_invalid_args_report_failure(void) {
    RigTheme* t = load_theme();
    TEST_ASSERT_NOT_NULL_MESSAGE(t, "主题包加载失败（DH_THEME_BIN）");
    if (!t) return;

    RigScratch* scratch = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(scratch);
    RigRule* rule = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(rule);
    const double* values = rig_rule_update(rule, 16.0);
    TEST_ASSERT_NOT_NULL(values);

    std::vector<uint16_t> px((size_t)kStageW * kStageH, 0);
    RigSurface surf = {};
    surf.pixels = px.data();
    surf.width = kStageW;
    surf.height = kStageH;
    surf.stride_bytes = kStageW * (int)sizeof(uint16_t);
    surf.format = RIG_FMT_RGB565_LE;

    // 预置一个「非空脏区」：若早退分支不写 out_dirty，调用方会拿着这份脏区去送显
    // （旧实现的真实风险：脏区是上一帧残留值 → 送显错位画面）。
    RigClipRect dirty = {7, 9, 11, 13};

    // 主题为空
    int ret = rig_render_clip(nullptr, scratch, values, &surf, nullptr, true, &dirty);
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(0, ret, "主题为空时必须返回失败（负值），不得与「无变化」同值");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.x0, "失败时 out_dirty.x0 必须被显式置零");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.y0, "失败时 out_dirty.y0 必须被显式置零");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.w, "失败时 out_dirty.w 必须被显式置零（否则拿残留脏区送显）");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.h, "失败时 out_dirty.h 必须被显式置零");

    // 参数快照为空
    dirty = {7, 9, 11, 13};
    ret = rig_render_clip(t, scratch, nullptr, &surf, nullptr, true, &dirty);
    TEST_ASSERT_LESS_THAN_INT(0, ret);
    TEST_ASSERT_EQUAL_INT(0, dirty.w);
    TEST_ASSERT_EQUAL_INT(0, dirty.h);

    // 画布为空
    dirty = {7, 9, 11, 13};
    RigSurface empty = {};
    empty.pixels = nullptr;
    empty.width = kStageW;
    empty.height = kStageH;
    ret = rig_render_clip(t, scratch, values, &empty, nullptr, true, &dirty);
    TEST_ASSERT_LESS_THAN_INT(0, ret);
    TEST_ASSERT_EQUAL_INT(0, dirty.w);
    TEST_ASSERT_EQUAL_INT(0, dirty.h);

    rig_rule_free(rule);
    rig_scratch_free(scratch);
    rig_theme_free(t);
}

// ② acc（888 累积缓冲）分配失败 → 返回负值 + out_dirty 显式置零。
static void test_acc_alloc_failure_report_failure(void) {
    RigTheme* t = load_theme();
    TEST_ASSERT_NOT_NULL_MESSAGE(t, "主题包加载失败（DH_THEME_BIN）");
    if (!t) return;

    RigScratch* scratch = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(scratch);
    RigRule* rule = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(rule);
    const double* values = rig_rule_update(rule, 16.0);
    TEST_ASSERT_NOT_NULL(values);

    std::vector<uint16_t> px((size_t)kStageW * kStageH, 0);
    RigSurface surf = {};
    surf.pixels = px.data();
    surf.width = kStageW;
    surf.height = kStageH;
    surf.stride_bytes = kStageW * (int)sizeof(uint16_t);
    surf.format = RIG_FMT_RGB565_LE;

    // 主题与 scratch 已建好（其内存已分配），此后再让分配器失败 → 命中 acc 分配分支。
    rig_mem_set(failing_alloc, plain_free);
    RigClipRect dirty = {5, 6, 7, 8};
    const int ret = rig_render_clip(t, scratch, values, &surf, nullptr, true, &dirty);
    TEST_ASSERT_LESS_THAN_INT_MESSAGE(0, ret, "acc 分配失败必须返回失败（负值），不得静默当「无变化」");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.w, "失败时 out_dirty.w 必须被显式置零");
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.h, "失败时 out_dirty.h 必须被显式置零");

    rig_mem_set(malloc, free);
    rig_rule_free(rule);
    rig_scratch_free(scratch);
    rig_theme_free(t);
}

// ③ 正常路径：返回值 ≥ 0 且脏区非零（证明 ①② 不是恒成立，断言本身有区分力）。
static void test_normal_path_still_renders(void) {
    RigTheme* t = load_theme();
    TEST_ASSERT_NOT_NULL_MESSAGE(t, "主题包加载失败（DH_THEME_BIN）");
    if (!t) return;

    rig_mem_set(malloc, free);
    RigScratch* scratch = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(scratch);
    RigRule* rule = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(rule);
    const double* values = rig_rule_update(rule, 16.0);
    TEST_ASSERT_NOT_NULL(values);

    std::vector<uint16_t> px((size_t)kStageW * kStageH, 0);
    RigSurface surf = {};
    surf.pixels = px.data();
    surf.width = kStageW;
    surf.height = kStageH;
    surf.stride_bytes = kStageW * (int)sizeof(uint16_t);
    surf.format = RIG_FMT_RGB565_LE;

    RigClipRect dirty = {};
    const int ret = rig_render_clip(t, scratch, values, &surf, nullptr, true, &dirty);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, ret, "正常合成必须成功（返回值 ≥ 0）");
    TEST_ASSERT_GREATER_THAN_INT_MESSAGE(0, dirty.w, "整帧合成的脏区必须覆盖整画布");
    TEST_ASSERT_GREATER_THAN_INT(0, dirty.h);

    rig_rule_free(rule);
    rig_scratch_free(scratch);
    rig_theme_free(t);
}

// ④ AC-97（20261109_dh-render-uaf）：主题/暂存区结构不一致时，必须在解引用
// t->parts 之前返回负值并清零脏区，且不得写入画布。构造的是真实主题包的内存副本，
// 用于模拟「主题对象被释放后堆复用」时的垃圾结构（UAF 的最后一道防线）。
static void test_AC97_structure_mismatch_report_failure(void) {
    RigTheme* t = load_theme();
    TEST_ASSERT_NOT_NULL_MESSAGE(t, "主题包加载失败（DH_THEME_BIN）");
    if (!t) return;

    rig_mem_set(malloc, free);
    RigScratch* scratch = rig_scratch_new(t);
    TEST_ASSERT_NOT_NULL(scratch);
    RigRule* rule = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(rule);
    const double* values = rig_rule_update(rule, 16.0);
    TEST_ASSERT_NOT_NULL(values);

    std::vector<uint16_t> px((size_t)kStageW * kStageH, 0x5a5a);
    RigSurface surf = {};
    surf.pixels = px.data();
    surf.width = kStageW;
    surf.height = kStageH;
    surf.stride_bytes = kStageW * (int)sizeof(uint16_t);
    surf.format = RIG_FMT_RGB565_LE;

    const int origin_parts = t->part_count;
    RigPartDef* origin_part_ptr = t->parts;
    const int origin_bindings = t->binding_count;
    RigBindingDef* origin_binding_ptr = t->bindings;

    auto expect_failure = [&](const char* what) {
        RigClipRect dirty = {7, 9, 11, 13};
        const int ret = rig_render_clip(t, scratch, values, &surf, nullptr, true, &dirty);
        TEST_ASSERT_LESS_THAN_INT_MESSAGE(0, ret, what);
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.x0, "失败时脏区 x0 必须置零");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.y0, "失败时脏区 y0 必须置零");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.w, "失败时脏区宽度必须置零");
        TEST_ASSERT_EQUAL_INT_MESSAGE(0, dirty.h, "失败时脏区高度必须置零");
        for (size_t i = 0; i < px.size(); ++i) {
            if (px[i] != 0x5a5a) {
                TEST_FAIL_MESSAGE("结构校验失败时不得写入画布（画面须保持上一帧）");
            }
        }
    };

    // ① 部件表为空
    t->parts = nullptr;
    expect_failure("部件表为空必须返回负值");
    t->parts = origin_part_ptr;

    // ② 暂存区部件数与主题声明不一致（模拟释放后 part_count 被堆复用改写）
    t->part_count = origin_parts + 1;
    expect_failure("部件数与暂存区不一致必须返回负值");
    t->part_count = 0;
    expect_failure("部件数非法（0）必须返回负值");
    t->part_count = origin_parts;

    // ③ 绑定表为空但声明了绑定
    if (origin_bindings > 0) {
        t->bindings = nullptr;
        expect_failure("绑定表为空必须返回负值");
        t->bindings = origin_binding_ptr;
    }

    // ④ 遮罩关键形状索引越界
    bool injected = false;
    for (int bi = 0; bi < origin_bindings && !injected; ++bi) {
        RigBindingDef* b = &t->bindings[bi];
        if (b->prop != RIG_PROP_SHAPE || b->target_count <= 0) continue;
        const int pi = b->targets[0];
        if (pi < 0 || pi >= origin_parts) continue;
        const int saved = b->key_shape;
        b->key_shape = t->parts[pi].shape_count + 16;
        expect_failure("遮罩形状索引越界必须返回负值");
        b->key_shape = saved;
        injected = true;
    }
    TEST_ASSERT_TRUE_MESSAGE(injected, "真实主题包应含 SHAPE 绑定，否则本用例失去覆盖力");

    // 恢复后正常路径仍可渲染（证明校验没有把合法主题一刀切）
    t->part_count = origin_parts;
    t->parts = origin_part_ptr;
    t->binding_count = origin_bindings;
    t->bindings = origin_binding_ptr;
    RigClipRect dirty = {};
    const int ret = rig_render_clip(t, scratch, values, &surf, nullptr, true, &dirty);
    TEST_ASSERT_GREATER_OR_EQUAL_INT_MESSAGE(0, ret, "结构恢复后正常合成必须成功");

    rig_rule_free(rule);
    rig_scratch_free(scratch);
    rig_theme_free(t);
}

int main(void) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    UNITY_BEGIN();
    RUN_TEST(test_invalid_args_report_failure);
    RUN_TEST(test_acc_alloc_failure_report_failure);
    RUN_TEST(test_normal_path_still_renders);
    RUN_TEST(test_AC97_structure_mismatch_report_failure);
    return UNITY_END();
}
