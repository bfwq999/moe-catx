// rig_types.c — 主题容器的生命周期与按名查找（specs/digital-human design §18.4）。
//
// 不含 ESP 头：内存分配走可替换的钩子（默认为 libc malloc/free），固件侧在 Start 时
// 换成 PSRAM 优先的分配器（design §18.8），host 测试用默认即可。

#include "rig_types.h"

#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

static void* (*s_alloc)(size_t) = malloc;
static void (*s_free)(void*) = free;

void rig_mem_set(void* (*alloc)(size_t), void (*free_fn)(void*)) {
    if (alloc) s_alloc = alloc;
    if (free_fn) s_free = free_fn;
}

void* rig_alloc(size_t n) { return s_alloc(n); }
void rig_free(void* p) { if (p) s_free(p); }

/* 释放 cJSON 树：与 rig_pack.c 的解析（json_parse_with_rig_hooks）对称——窗口内临时把
 * hooks 指向 rig 分配器，保证树以同一套分配器配对释放（固件侧 PSRAM；host 侧 libc malloc），
 * 离开窗口立即恢复默认 hooks。 */
static void json_delete_with_rig_hooks(cJSON* root) {
    if (!root) return;
    cJSON_Hooks h;
    h.malloc_fn = rig_alloc;
    h.free_fn = rig_free;
    cJSON_InitHooks(&h);
    cJSON_Delete(root);
    cJSON_InitHooks(NULL);
}

/* 装载路径入口：结构解析完成后即刻归还 cJSON 树（AC-85）。薄封装，不复制 hooks 逻辑。 */
void rig_json_delete(void* json_root) {
    json_delete_with_rig_hooks((cJSON*)json_root);
}

int rig_theme_find_param(const RigTheme* t, const char* name) {
    if (!t || !name) return -1;
    for (int i = 0; i < t->param_count; ++i)
        if (t->params[i].name && strcmp(t->params[i].name, name) == 0) return i;
    for (int i = 0; i < t->derived_count; ++i)
        if (t->derived[i].name && strcmp(t->derived[i].name, name) == 0)
            return t->param_count + i;
    return -1;
}

int rig_theme_find_part(const RigTheme* t, const char* id) {
    if (!t || !id) return -1;
    for (int i = 0; i < t->part_count; ++i)
        if (t->parts[i].id && strcmp(t->parts[i].id, id) == 0) return i;
    return -1;
}

int rig_theme_find_expression(const RigTheme* t, const char* name) {
    if (!t || !name) return -1;
    for (int i = 0; i < t->expr_count; ++i)
        if (t->exprs[i].name && strcmp(t->exprs[i].name, name) == 0) return i;
    return -1;
}

int rig_theme_find_card(const RigTheme* t, const char* name) {
    if (!t || !name) return -1;
    for (int i = 0; i < t->card_count; ++i)
        if (t->cards[i].name[0] && strcmp(t->cards[i].name, name) == 0) return i;
    return -1;
}

int rig_theme_find_behavior(const RigTheme* t, const char* id) {
    if (!t || !id) return -1;
    for (int i = 0; i < t->behavior_count; ++i)
        if (t->behaviors[i].id && strcmp(t->behaviors[i].id, id) == 0) return i;
    return -1;
}

int rig_theme_find_motion(const RigTheme* t, const char* name) {
    if (!t || !name) return -1;
    for (int i = 0; i < t->motion_count; ++i)
        if (t->motions[i].name && strcmp(t->motions[i].name, name) == 0) return i;
    return -1;
}

int rig_theme_find_image(const RigTheme* t, const char* name) {
    if (!t || !name) return -1;
    for (int i = 0; i < t->image_count; ++i)
        if (t->images[i].name && strcmp(t->images[i].name, name) == 0) return i;
    return -1;
}

int rig_theme_find_frame(const RigPartDef* p, const char* name) {
    if (!p || !name) return -1;
    for (int i = 0; i < p->frame_count; ++i)
        if (p->frames[i].name && strcmp(p->frames[i].name, name) == 0) return i;
    return -1;
}

void rig_theme_free(RigTheme* t) {
    if (!t) return;
    for (int i = 0; i < t->param_count; ++i) { rig_free(t->params[i].name); rig_free(t->params[i].group); }
    rig_free(t->params);
    for (int i = 0; i < t->derived_count; ++i) {
        rig_free(t->derived[i].name); rig_free(t->derived[i].of_index); rig_free(t->derived[i].of_invert);
    }
    rig_free(t->derived);
    for (int i = 0; i < t->part_count; ++i) {
        RigPartDef* p = &t->parts[i];
        rig_free(p->id); rig_free(p->image);
        for (int k = 0; k < p->frame_count; ++k) rig_free(p->frames[k].name);
        rig_free(p->frames); rig_free(p->frame_default);
        for (int k = 0; k < p->shape_count; ++k) {
            rig_free(p->shapes[k].name); rig_free(p->shapes[k].top); rig_free(p->shapes[k].bot);
        }
        rig_free(p->shapes);
    }
    rig_free(t->parts);
    for (int i = 0; i < t->binding_count; ++i) {
        rig_free(t->bindings[i].targets); rig_free(t->bindings[i].curve);
        rig_free(t->bindings[i].map);
    }
    rig_free(t->bindings);
    for (int i = 0; i < t->expr_count; ++i) {
        RigExpressionDef* e = &t->exprs[i];
        rig_free(e->name);
        for (int k = 0; k < e->level_count; ++k) { rig_free(e->levels[k].name); rig_free(e->levels[k].params); }
        rig_free(e->levels);
        for (int k = 0; k < e->group_offset_count; ++k) rig_free(e->group_offsets[k].group);
        rig_free(e->group_offsets);
        for (int k = 0; k < e->behavior_override_count; ++k) rig_free(e->behavior_overrides[k].id);
        rig_free(e->behavior_overrides);
        for (int k = 0; k < e->motion_count; ++k) rig_free(e->motions[k]);
        rig_free(e->motions);
    }
    rig_free(t->exprs);
    // 表情卡（AC-105）：定长字段内嵌于元素、整个 cards 表单块分配，整块释放即可
    // （解析侧 rig_pack.c parse_cards 拒包路径同样经 rig_theme_free 走到这里）。
    rig_free(t->cards);
    for (int i = 0; i < t->motion_count; ++i) {
        RigMotionDef* m = &t->motions[i];
        rig_free(m->name);
        for (int k = 0; k < m->track_count; ++k) rig_free(m->tracks[k].keys);
        rig_free(m->tracks);
    }
    rig_free(t->motions);
    for (int i = 0; i < t->behavior_count; ++i) {
        RigBehaviorDef* b = &t->behaviors[i];
        rig_free(b->id); rig_free(b->sequence); rig_free(b->idle_values);
        rig_free(b->bands); rig_free(b->band_values);
    }
    rig_free(t->behaviors);
    for (int i = 0; i < t->command_count; ++i) rig_free(t->commands[i].name);
    rig_free(t->commands);
    // 分段流式装载（AC-70）+ 懒展开（20261102_dh-lazy-pixel）：先释放各素材已展开的
    // 像素缓存（pix_bufs，未展开为 NULL），再释放指针数组本身。
    // 注意：装载若在像素循环前失败，pix_bufs/comp_bufs 仍为 NULL、comp_borrowed 仍为默认
    // false，故逐块释放须先判指针非空，否则 NULL 解引用崩溃（坏包拒绝路径）。
    if (t->pix_bufs) {
        for (int i = 0; i < t->pix_buf_count; ++i) rig_free(t->pix_bufs[i]);
    }
    rig_free(t->pix_bufs);
    rig_free(t->pix_stamp);
    // 压缩字节流常驻：流式模式逐块 rig_alloc 持有、须逐块 free（comp_borrowed=false）；
    // 内存模式指针落在 pack_buf 内、随下方 pack_buf 一并释放，不得单独 free。
    if (t->comp_bufs && !t->comp_borrowed) {
        for (int i = 0; i < t->image_count; ++i) rig_free(t->comp_bufs[i]);
    }
    rig_free(t->comp_bufs);
    rig_free(t->comp_sizes);
    for (int i = 0; i < t->image_count; ++i) rig_free(t->images[i].name);
    rig_free(t->images);
    rig_free(t->theme_id);
    rig_free(t->pack_buf);
    if (t->json) json_delete_with_rig_hooks((cJSON*)t->json);
    rig_free(t);
}
