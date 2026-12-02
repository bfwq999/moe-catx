// test_digital_human_expressions.cc — 全部表情系统性回归（防「头痛医头」）。
//
// 每个主题声明的表情都经真实引擎路径（rig_rule_play，与设备 PlayByName 同源）+ 真实
// REPL 映射（human_map_resolve）验证：① 命令被引擎接受；② 稳定后参数逼近主题定义目标；
// ③ 渲染帧与中性不同且彼此有区分度（不会渲染成一样）；④ REPL 所有已知输入落到存在的表情名。
// 这替代原先只覆盖下行口型的单维测试，构成 12 表情的回归基线。

#define UNITY_INCLUDE_DOUBLE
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
#include "human_command_map.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

namespace {

uint8_t* read_all(const char* path, size_t* out_size) {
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

RigTheme* load(const char* path) {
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
    return t;
}

// 帧指纹：抽样异或 + FNV 混合（仅用于区分度判定，非加密）。
uint32_t frame_fingerprint(const uint16_t* fb, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i += 7) {
        uint16_t v = fb[i];
        h ^= static_cast<uint32_t>(v * 2654435761u);
        h *= 16777619u;
    }
    return h;
}

// 真实 REPL 已知输入（英文同义词 + 中文名），验证映射表落到主题存在的表情。
const char* kReplInputs[] = {
    "happy", "wink", "heart_eyes", "star_eyes", "shy", "wronged", "cute_angry", "daze",
    "drowsy", "sleep", "listening", "low_battery", "smile", "laughing", "adoring", "kiss",
    "playful", "sad", "crying", "angry", "confident", "blink", "love", "surprise", "blush",
    "naughty", "joy", "cheer", "stareyes", "hearteyes",
    "开心", "眨眼", "爱心眼", "星星眼", "害羞", "委屈", "生气", "发呆", "困倦", "睡觉", "倾听", "低电量",
};

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// [AC-32] 表情表按主题包声明数量动态建立：逐表情经真实引擎 API（PlayByName 同源）播放并匹配主题定义目标（参数逼近 + 帧变化 + 帧区分度）。
static void test_all_expressions_play_and_match_theme(void) {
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

    // 中性帧（默认表情），作为「变化」基准。
    const double* v0 = rig_rule_update(r, 16);
    rig_render(t, sc, v0, &surf, true);
    static uint16_t neutral[360 * 360];
    memcpy(neutral, fb, sizeof(fb));

    uint32_t fps[64];
    int nfps = 0;
    int accepted = 0, changed = 0, matched = 0;
    const double kTol = 0.15;  // 参数逼近容差（补间/派生余量）

    // 排除受 pulse/sequence/audio 行为驱动的动态参数（如 Blink 受全局眨眼 pulse 覆盖，
    // 其值由行为决定、不应与表情 level 静态目标比较；否则会因采样相位不同产生假阳性）。
    bool excluded[512] = {false};
    for (int b = 0; b < t->behavior_count; ++b) {
        const RigBehaviorType bt = t->behaviors[b].type;
        if (bt != RIG_BEHAVIOR_PULSE && bt != RIG_BEHAVIOR_SEQUENCE && bt != RIG_BEHAVIOR_AUDIO)
            continue;
        const int pidx = t->behaviors[b].param;
        if (pidx >= 0 && pidx < 512) excluded[pidx] = true;
    }

    for (int i = 0; i < t->expr_count; ++i) {
        const char* name = t->exprs[i].name;
        const bool ok = rig_rule_play(r, name, nullptr);  // 真实引擎 API（PlayByName 同源）
        if (ok) ++accepted;
        TEST_ASSERT_TRUE_MESSAGE(ok, "表情命令被引擎拒绝（未声明？）");

        // 推进到稳定：in 结束 + hold 中段（避开 out 回中性阶段）。
        const double in_ms = t->exprs[i].has_in ? t->exprs[i].in_ms : 0;
        const double hold_ms = t->exprs[i].has_hold ? t->exprs[i].hold_ms : 0;
        const int in_steps = static_cast<int>(in_ms / 16) + 1;
        const int hold_steps = t->exprs[i].has_hold ? static_cast<int>(hold_ms / 16 / 2) : 2;
        const double* v = nullptr;
        for (int s = 0; s < in_steps + hold_steps; ++s) v = rig_rule_update(r, 16);
        rig_render(t, sc, v, &surf, true);

        const bool differs = memcmp(fb, neutral, sizeof(fb)) != 0;
        if (differs) ++changed;

        // 参数逼近主题定义目标（最强档 = 最后一档 levels[level_count-1]）。
        bool param_ok = true;
        double worst_dev = 0.0;
        const char* worst_name = "?";
        double worst_target = 0.0, worst_actual = 0.0;
        if (t->exprs[i].level_count > 0) {
            const RigExprLevel* lvl = &t->exprs[i].levels[t->exprs[i].level_count - 1];
            for (int p = 0; p < t->param_count; ++p) {
                if (excluded[p]) continue;  // 动态行为参数：跳过静态目标断言
                const double target = lvl->params[p];
                const double actual = v[p];
                const double dev = (target != 0.0)
                    ? std::fabs(actual - target) / (std::fabs(target) + 1e-6)
                    : std::fabs(actual);
                if (dev > worst_dev) {
                    worst_dev = dev; worst_name = t->params[p].name;
                    worst_target = target; worst_actual = actual;
                }
                if (dev > kTol) { param_ok = false; }
            }
        }
        if (!param_ok)
            printf("    [参数偏差] %s: 目标=%.3f 实际=%.3f 偏差=%.2f\n",
                   worst_name, worst_target, worst_actual, worst_dev);
        if (param_ok) ++matched;

        printf("  表情 %-12s 接受=%d 帧变化=%d 参数匹配=%d\n",
               name, ok ? 1 : 0, differs ? 1 : 0, param_ok ? 1 : 0);

        TEST_ASSERT_TRUE_MESSAGE(nfps < 64, "表情数量超出指纹缓冲");
        const uint32_t fp = frame_fingerprint(fb, W * H);
        for (int k = 0; k < nfps; ++k)
            TEST_ASSERT_TRUE_MESSAGE(fps[k] != fp, "两个表情渲染帧指纹相同（渲染成一样）");
        fps[nfps++] = fp;

        rig_rule_reset(r, 0);  // 回中性，准备下一个
        for (int s = 0; s < 4; ++s) rig_rule_update(r, 16);
    }

    printf("  汇总：接受 %d/%d，帧变化 %d/%d，参数匹配 %d/%d\n",
           accepted, t->expr_count, changed, t->expr_count, matched, t->expr_count);
    TEST_ASSERT_EQUAL_INT(t->expr_count, accepted);
    TEST_ASSERT_EQUAL_INT(t->expr_count, changed);
    TEST_ASSERT_EQUAL_INT(t->expr_count, matched);

    rig_scratch_free(sc);
    rig_rule_free(r);
    rig_theme_free(t);
}

// REPL 映射表：所有已知输入都落到「主题确实存在」的表情名（不落空、不映射到不存在的表情）。
static void test_repl_map_resolves_to_existing_expression(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    int checked = 0, good = 0;
    const int n = static_cast<int>(sizeof(kReplInputs) / sizeof(kReplInputs[0]));
    for (int i = 0; i < n; ++i) {
        const char* resolved = human_map_resolve(kReplInputs[i]);
        TEST_ASSERT_NOT_NULL(resolved);
        const bool exists = rig_theme_find_expression(t, resolved) >= 0;
        if (exists) ++good;
        else printf("  [WARN] REPL %s -> %s 在主题不存在\n", kReplInputs[i], resolved);
        ++checked;
    }
    printf("  REPL 映射检查 %d 项，落到存在表情 %d 项\n", checked, good);
    TEST_ASSERT_EQUAL_INT(checked, good);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_all_expressions_play_and_match_theme);
    RUN_TEST(test_repl_map_resolves_to_existing_expression);
    return UNITY_END();
}
