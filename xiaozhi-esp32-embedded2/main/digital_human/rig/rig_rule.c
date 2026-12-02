// rig_rule.c — 运行时求值（design §18.5）。
//
// 语义与预览侧 rig.ts 严格对齐：
//   ① 表情补间（in_ms，按 group 施加 group_offset_ms 延迟）
//   ② 动作关键帧叠加
//   ③ pulse 驱动器取较大值
//   ④ sequence / audio 驱动器覆盖
//   ⑤ 手动值覆盖
//   ⑥ 限幅 [min,max]
//   ⑦ 派生参数
// 离散参数不补间：到点直接取目标值。

#include "rig_rule.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define clamp(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

typedef struct {
    const RigBehaviorDef* def;
    bool active;          // session 型（sequence / audio）：start 后计时
    double elapsed;       // session 型已运行时间
    double wait;          // pulse：下一次触发等待
    double cur;           // pulse：当前脉冲已进行时间（-1 = 未激活）
    double last;          // pulse：本次脉冲目标值（用于 in/out 包络）
    double hold;          // sequence：当前值保持剩余时间
    int seq_index;        // sequence：当前取值下标
    double last_switch;   // audio：上次切换时间
    int band_index;       // audio：当前档位，-1 = 无
    double audio_rms;     // audio：平滑后的 RMS（连续映射用）
} BehaviorState;

typedef struct {
    int motion;           // 动作下标
    double elapsed;
    bool active;
} MotionState;

struct RigRule {
    const RigTheme* t;
    int value_count;      // param_count + derived_count
    double* values;       // 当前参数值
    double* manual;       // 手动值（NaN = 未设置）
    bool* manual_set;

    // 表情
    int expr;             // -1 = 无
    int level;
    double expr_t;        // 已进入时间
    bool expr_in_done;
    double* from;         // 起始快照
    double* target;       // 目标快照（档位值）
    double out_ms;        // >0 表示处于回中性
    bool returning;
    double* out_from;

    // 动作
    MotionState* motions;
    int motion_count;

    BehaviorState* behaviors;
    int behavior_count;

    int* cmd_count_dummy;
    double now;
};

static int is_nan_d(double v) { return v != v; }

RigRule* rig_rule_new(const RigTheme* theme) {
    if (!theme) return NULL;
    RigRule* r = (RigRule*)rig_alloc(sizeof(RigRule));
    if (!r) return NULL;
    memset(r, 0, sizeof(*r));
    r->t = theme;
    r->value_count = theme->param_count + theme->derived_count;
    r->values = (double*)rig_alloc(sizeof(double) * (r->value_count ? r->value_count : 1));
    r->manual = (double*)rig_alloc(sizeof(double) * (r->value_count ? r->value_count : 1));
    r->manual_set = (bool*)rig_alloc(sizeof(bool) * (r->value_count ? r->value_count : 1));
    r->from = (double*)rig_alloc(sizeof(double) * (r->value_count ? r->value_count : 1));
    r->target = (double*)rig_alloc(sizeof(double) * (r->value_count ? r->value_count : 1));
    r->out_from = (double*)rig_alloc(sizeof(double) * (r->value_count ? r->value_count : 1));
    if (!r->values || !r->manual || !r->manual_set || !r->from || !r->target || !r->out_from) {
        rig_rule_free(r);
        return NULL;
    }
    memset(r->manual_set, 0, sizeof(bool) * (r->value_count ? r->value_count : 1));
    for (int i = 0; i < theme->param_count; ++i) r->values[i] = theme->params[i].neutral;
    r->expr = -1;
    r->level = -1;

    if (theme->motion_count > 0) {
        r->motions = (MotionState*)rig_alloc(sizeof(MotionState) * theme->motion_count);
        if (!r->motions) { rig_rule_free(r); return NULL; }
        memset(r->motions, 0, sizeof(MotionState) * theme->motion_count);
        r->motion_count = theme->motion_count;
    }
    if (theme->behavior_count > 0) {
        r->behaviors = (BehaviorState*)rig_alloc(sizeof(BehaviorState) * theme->behavior_count);
        if (!r->behaviors) { rig_rule_free(r); return NULL; }
        memset(r->behaviors, 0, sizeof(BehaviorState) * theme->behavior_count);
        r->behavior_count = theme->behavior_count;
        for (int i = 0; i < theme->behavior_count; ++i) {
            r->behaviors[i].def = &theme->behaviors[i];
            r->behaviors[i].cur = -1;
            r->behaviors[i].band_index = -1;
            r->behaviors[i].wait = theme->behaviors[i].interval_lo;
        }
    }
    return r;
}

void rig_rule_free(RigRule* r) {
    if (!r) return;
    rig_free(r->values); rig_free(r->manual); rig_free(r->manual_set);
    rig_free(r->from); rig_free(r->target); rig_free(r->out_from);
    rig_free(r->motions); rig_free(r->behaviors); rig_free(r->cmd_count_dummy);
    rig_free(r);
}

int rig_rule_value_count(const RigRule* r) { return r ? r->value_count : 0; }
double rig_rule_now(const RigRule* r) { return r ? r->now : 0; }

double rig_rule_get_index(const RigRule* r, int index) {
    if (!r || index < 0 || index >= r->value_count) return 0;
    return r->values[index];
}

double rig_rule_get(const RigRule* r, const char* name) {
    if (!r || !name) return 0;
    const int idx = rig_theme_find_param(r->t, name);
    if (idx < 0) return 0;
    return r->values[idx];
}

// ─────────────────────────── 播放 / 复位 / 命令 ───────────────────────────
bool rig_rule_play(RigRule* r, const char* expression, const char* level) {
    if (!r || !expression) return false;
    const int ei = rig_theme_find_expression(r->t, expression);
    if (ei < 0) return false;
    const RigExpressionDef* e = &r->t->exprs[ei];
    int li = e->level_count - 1;
    if (level) {
        int found = -1;
        for (int i = 0; i < e->level_count; ++i)
            if (strcmp(e->levels[i].name, level) == 0) found = i;
        if (found < 0) return false;
        li = found;
    }
    memcpy(r->from, r->values, sizeof(double) * r->value_count);
    memcpy(r->target, e->levels[li].params, sizeof(double) * r->t->param_count);
    for (int i = r->t->param_count; i < r->value_count; ++i) r->target[i] = r->values[i];
    r->expr = ei;
    r->level = li;
    r->expr_t = 0;
    r->returning = false;
    r->out_ms = 0;
    // 表情附带动作
    for (int i = 0; i < r->motion_count; ++i) { r->motions[i].active = false; r->motions[i].elapsed = 0; }
    for (int i = 0; i < e->motion_count; ++i) {
        const int mi = rig_theme_find_motion(r->t, e->motions[i]);
        if (mi >= 0) { r->motions[mi].active = true; r->motions[mi].elapsed = 0; }
    }
    // 表情期间停用/启用的驱动器
    for (int i = 0; i < e->behavior_override_count; ++i) {
        const int bi = rig_theme_find_behavior(r->t, e->behavior_overrides[i].id);
        if (bi >= 0 && e->behavior_overrides[i].disable) {
            r->behaviors[bi].active = false;
            r->behaviors[bi].cur = -1;
        }
    }
    return true;
}

void rig_rule_reset(RigRule* r, double out_ms) {
    if (!r) return;
    if (out_ms <= 0) {
        for (int i = 0; i < r->t->param_count; ++i) r->values[i] = r->t->params[i].neutral;
        r->expr = -1; r->level = -1; r->returning = false; r->out_ms = 0;
        for (int i = 0; i < r->motion_count; ++i) r->motions[i].active = false;
        return;
    }
    memcpy(r->out_from, r->values, sizeof(double) * r->value_count);
    r->returning = true;
    r->out_ms = out_ms;
    r->expr_t = 0;
    for (int i = 0; i < r->motion_count; ++i) r->motions[i].active = false;
}

bool rig_rule_command(RigRule* r, const char* cmd) {
    if (!r || !cmd) return false;
    for (int i = 0; i < r->t->command_count; ++i) {
        const RigCommandDef* c = &r->t->commands[i];
        if (strcmp(c->name, cmd) != 0) continue;
        if (c->expression >= 0) {
            const RigExpressionDef* e = &r->t->exprs[c->expression];
            rig_rule_play(r, e->name, c->level >= 0 ? e->levels[c->level].name : NULL);
        }
        if (c->behavior >= 0) {
            const RigBehaviorDef* b = &r->t->behaviors[c->behavior];
            if (c->behavior_action == 1) rig_rule_stop_behavior(r, b->id);
            else rig_rule_start_behavior(r, b->id);
        }
        if (c->motion >= 0) {
            const RigMotionDef* m = &r->t->motions[c->motion];
            const int mi = rig_theme_find_motion(r->t, m->name);
            if (mi >= 0) { r->motions[mi].active = true; r->motions[mi].elapsed = 0; }
        }
        return true;
    }
    return false;
}

int rig_rule_command_count(const RigRule* r) { return r ? r->t->command_count : 0; }

void rig_rule_set_manual(RigRule* r, const char* name, double v) {
    if (!r || !name) return;
    const int idx = rig_theme_find_param(r->t, name);
    if (idx < 0) return;
    r->manual[idx] = v;
    r->manual_set[idx] = true;
}

void rig_rule_clear_manual(RigRule* r, const char* name) {
    if (!r || !name) return;
    const int idx = rig_theme_find_param(r->t, name);
    if (idx >= 0) r->manual_set[idx] = false;
}

void rig_rule_clear_all_manual(RigRule* r) {
    if (!r) return;
    memset(r->manual_set, 0, sizeof(bool) * r->value_count);
}

bool rig_rule_start_behavior(RigRule* r, const char* id) {
    if (!r || !id) return false;
    const int bi = rig_theme_find_behavior(r->t, id);
    if (bi < 0) return false;
    BehaviorState* s = &r->behaviors[bi];
    s->active = true;
    s->elapsed = 0;
    s->hold = 0;
    s->seq_index = 0;
    s->last_switch = 0;
    s->band_index = -1;
    return true;
}

void rig_rule_stop_behavior(RigRule* r, const char* id) {
    if (!r || !id) return;
    const int bi = rig_theme_find_behavior(r->t, id);
    if (bi < 0) return;
    BehaviorState* s = &r->behaviors[bi];
    s->active = false;
    s->elapsed = 0;
    s->band_index = -1;
}

void rig_rule_trigger(RigRule* r, const char* id) {
    if (!r || !id) return;
    const int bi = rig_theme_find_behavior(r->t, id);
    if (bi < 0) return;
    BehaviorState* s = &r->behaviors[bi];
    s->cur = 0;
    s->last = 1;
}

void rig_rule_set_enabled(RigRule* r, const char* id, bool on) {
    if (!r || !id) return;
    const int bi = rig_theme_find_behavior(r->t, id);
    if (bi < 0) return;
    BehaviorState* s = &r->behaviors[bi];
    s->active = on && s->def->type != RIG_BEHAVIOR_PULSE;
    if (!on) { s->cur = -1; s->band_index = -1; }
}

bool rig_rule_is_active(const RigRule* r, const char* id) {
    if (!r || !id) return false;
    const int bi = rig_theme_find_behavior(r->t, id);
    if (bi < 0) return false;
    return r->behaviors[bi].active;
}

void rig_rule_feed_audio(RigRule* r, double rms, double dt_ms) {
    if (!r) return;
    for (int i = 0; i < r->behavior_count; ++i) {
        BehaviorState* s = &r->behaviors[i];
        if (s->def->type != RIG_BEHAVIOR_AUDIO) continue;
        s->elapsed += dt_ms;
        // 包络平滑（attack 快 / release 慢）：先过包络再映射，避免逐块抖动（对齐 manifest
        // speech.voice.envelope）。非有限值按 0 处理。
        if (!isfinite(rms)) rms = 0.0;
        const RigBehaviorDef* b = s->def;
        const double tau = (rms > s->audio_rms) ? b->attack_ms : b->release_ms;
        s->audio_rms += (rms - s->audio_rms) * (dt_ms / (tau + dt_ms));
        if (!s->active) { s->band_index = -1; continue; }
        // 连续模式（声明显式 rms_min/rms_max）：取值在 update 里按区间映射，这里只更新平滑能量。
        if (b->rms_max > b->rms_min) continue;
        // 兼容回退：离散 bands 选档（旧主题未声明 rms 区间时使用）。
        const double e = s->audio_rms;
        int cand = -1;
        for (int bi = 0; bi < b->band_count; ++bi) {
            const RigBand* bd = &b->bands[bi];
            const bool ok = (bd->has_lt && e < bd->lt) || (bd->has_ge && e >= bd->ge);
            if (ok) cand = bi;
        }
        if (s->band_index >= 0 && s->band_index < b->band_count) {
            const RigBand* cur = &b->bands[s->band_index];
            if (cur->has_hyst && e >= cur->hyst_lo && e < cur->hyst_hi && cand <= s->band_index)
                cand = s->band_index;
        }
        if (cand < 0 || cand == s->band_index) continue;
        if (s->elapsed - s->last_switch < b->min_switch_ms) continue;
        s->band_index = cand;
        s->last_switch = s->elapsed;
    }
}

// ─────────────────────────── 每帧求值 ───────────────────────────
/** 表达式里某个 group 的延迟（未列出则用 default）。 */
static double group_offset_ms(const RigExpressionDef* e, const RigParamDef* p) {
    if (p->group) {
        for (int i = 0; i < e->group_offset_count; ++i)
            if (e->group_offsets[i].group && strcmp(e->group_offsets[i].group, p->group) == 0)
                return e->group_offsets[i].ms;
    }
    return e->group_offset_default;
}

/** 动作关键帧总时长（非循环动作到点即停）。 */
static double motion_total_ms(const RigMotionDef* m) {
    double total = 0;
    for (int k = 0; k < m->track_count; ++k)
        for (int i = 0; i < m->tracks[k].key_count; ++i)
            if (m->tracks[k].keys[i].t > total) total = m->tracks[k].keys[i].t;
    return total;
}

static void step_motions(RigRule* r, double dt) {
    for (int i = 0; i < r->motion_count; ++i) {
        MotionState* ms = &r->motions[i];
        if (!ms->active) continue;
        const RigMotionDef* m = &r->t->motions[i];
        ms->elapsed += dt;
        if (!m->loop && ms->elapsed >= motion_total_ms(m)) { ms->active = false; }
    }
}

static double motion_value(const RigMotionDef* m, int track, double elapsed) {
    const RigMotionTrack* tk = &m->tracks[track];
    const int n = tk->key_count;
    double total = 0;
    for (int i = 0; i < n; ++i) total = total > tk->keys[i].t ? total : tk->keys[i].t;
    if (total <= 0) return tk->keys[0].v;
    const double t = m->loop ? fmod(elapsed, total) : (elapsed > total ? total : elapsed);
    for (int i = 0; i < n - 1; ++i) {
        if (t <= tk->keys[i + 1].t) {
            const double span = tk->keys[i + 1].t - tk->keys[i].t;
            if (span <= 0) return tk->keys[i + 1].v;
            const double k = (t - tk->keys[i].t) / span;
            return tk->keys[i].v + k * (tk->keys[i + 1].v - tk->keys[i].v);
        }
    }
    return tk->keys[n - 1].v;
}

const double* rig_rule_update(RigRule* r, double dt_ms) {
    if (!r) return NULL;
    r->now += dt_ms;
    const RigTheme* t = r->t;
    const int pc = t->param_count;

    // ① 表情补间（离散参数到点直接取值；其余按 in_ms 线性补间，按 group 施加延迟）
    // 先把本帧时长计入 expr_t 再求值（否则首帧补间恒为 0，出现"慢一帧"的观感）
    r->expr_t += dt_ms;
    if (r->returning) {
        const double k = clamp(r->expr_t / (r->out_ms > 0 ? r->out_ms : 1), 0, 1);
        for (int i = 0; i < pc; ++i)
            r->values[i] = r->out_from[i] + (t->params[i].neutral - r->out_from[i]) * k;
        if (k >= 1) { r->returning = false; r->expr = -1; r->expr_t = 0; }
    } else if (r->expr >= 0) {
        const RigExpressionDef* e = &t->exprs[r->expr];
        for (int i = 0; i < pc; ++i) {
            const RigParamDef* p = &t->params[i];
            if (p->discrete) { r->values[i] = r->target[i]; continue; }
            const double dur = e->in_ms;
            if (dur <= 0) { r->values[i] = r->target[i]; continue; }
            const double tt = r->expr_t - group_offset_ms(e, p);
            const double k = clamp(tt / dur, 0, 1);
            r->values[i] = r->from[i] + (r->target[i] - r->from[i]) * k;
        }
    } else {
        for (int i = 0; i < pc; ++i) r->values[i] = t->params[i].neutral;
    }

    // ② 动作叠加
    step_motions(r, dt_ms);
    for (int i = 0; i < r->motion_count; ++i) {
        MotionState* ms = &r->motions[i];
        if (!ms->active) continue;
        const RigMotionDef* m = &t->motions[i];
        for (int k = 0; k < m->track_count; ++k) {
            const int pi = m->tracks[k].param;
            if (pi < 0 || pi >= pc) continue;
            r->values[pi] += motion_value(m, k, ms->elapsed);
        }
    }

    // ③ ④ 驱动器
    for (int i = 0; i < r->behavior_count; ++i) {
        BehaviorState* s = &r->behaviors[i];
        const RigBehaviorDef* b = s->def;
        const int pi = b->param;
        if (pi < 0 || pi >= pc) continue;
        if (b->type == RIG_BEHAVIOR_PULSE) {
            if (!b->enabled) continue;
            if (s->cur >= 0) {
                s->cur += dt_ms;
                const double dur = b->dur_ms > 0 ? b->dur_ms : 1;
                const double half = dur * b->rise;
                double v;
                if (s->cur <= half) v = half <= 0 ? 1 : s->cur / half;
                else v = 1 - (s->cur - half) / (dur - half > 0 ? dur - half : 1);
                v = clamp(v, 0, 1);
                if (v > r->values[pi]) r->values[pi] = v;
                if (s->cur >= dur) { s->cur = -1; s->wait = b->interval_lo; }
            } else {
                s->wait -= dt_ms;
                if (s->wait <= 0) {
                    s->cur = 0;
                    s->wait = b->interval_lo + (b->interval_hi - b->interval_lo) * 0.5;
                }
            }
        } else if (b->type == RIG_BEHAVIOR_SEQUENCE) {
            if (!s->active) continue;
            s->elapsed += dt_ms;
            if (s->hold > 0) {
                s->hold -= dt_ms;
            } else {
                if (b->sequence_count > 0) {
                    s->seq_index = (s->seq_index + 1) % b->sequence_count;
                    r->values[pi] = b->sequence[s->seq_index];
                }
                s->hold = b->hold_lo + (b->hold_hi - b->hold_lo) * 0.5;
            }
            if (b->duration_ms > 0 && s->elapsed > b->duration_ms) s->active = false;
        } else if (b->type == RIG_BEHAVIOR_AUDIO) {
            if (!s->active) continue;
            if (b->rms_max > b->rms_min) {
                // 连续开合映射：平滑 RMS 映射到参数 [min, max]（开合度 ∝ 能量）。
                const double open = clamp((s->audio_rms - b->rms_min) / (b->rms_max - b->rms_min), 0.0, 1.0);
                const RigParamDef* p = &t->params[pi];
                r->values[pi] = p->min + open * (p->max - p->min);
            } else if (s->band_index >= 0 && s->band_index < b->band_count) {
                // 兼容回退：离散档位值。
                r->values[pi] = b->band_values[s->band_index];
            }
        }
    }

    // ⑤ 手动值覆盖
    for (int i = 0; i < r->value_count; ++i)
        if (r->manual_set[i]) r->values[i] = r->manual[i];

    // ⑥ 限幅
    for (int i = 0; i < pc; ++i) {
        const RigParamDef* p = &t->params[i];
        if (is_nan_d(r->values[i])) r->values[i] = p->neutral;
        r->values[i] = clamp(r->values[i], p->min, p->max);
    }

    // ⑦ 派生参数
    for (int i = 0; i < t->derived_count; ++i) {
        const RigDerivedDef* d = &t->derived[i];
        double v;
        if (d->op == RIG_OP_MUL) v = 1;
        else if (d->op == RIG_OP_ADD) v = 0;
        else if (d->op == RIG_OP_MIN) v = 1e30;
        else v = -1e30;
        for (int k = 0; k < d->of_count; ++k) {
            double x = r->values[d->of_index[k]];
            if (d->of_invert && d->of_invert[k]) x = 1 - x;
            switch (d->op) {
                case RIG_OP_MUL: v *= x; break;
                case RIG_OP_ADD: v += x; break;
                case RIG_OP_MIN: v = x < v ? x : v; break;
                case RIG_OP_MAX: v = x > v ? x : v; break;
            }
        }
        r->values[pc + i] = v;
    }
    return r->values;
}

RigActiveExpr rig_rule_active(const RigRule* r) {
    RigActiveExpr a = {NULL, NULL, false};
    if (!r || r->expr < 0) return a;
    a.name = r->t->exprs[r->expr].name;
    a.level = r->level >= 0 ? r->t->exprs[r->expr].levels[r->level].name : NULL;
    a.returning = r->returning;
    return a;
}
