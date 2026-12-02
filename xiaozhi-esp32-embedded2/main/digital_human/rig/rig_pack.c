// rig_pack.c — 单文件资源包解析与主题结构构建（design §18.3 / §18.4）。
//
// 与工具侧 pack_rig.py 是同一份格式契约的两侧实现：字段偏移、单位、校验口径必须一致。
// 主题描述原文放进包里，故此处解析出的形态与预览/Web 侧完全一致（REQ-24.3）。

#include "rig_pack.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "miniz.h"   // esp_rom：芯片 ROM 内置 tinfl 解压（零额外 flash；TINFL_FLAG_PARSE_ZLIB_HEADER 兼容标准 zlib 流）
#else
#include <zlib.h>    // host 测试：标准 zlib
#endif

#include "cJSON.h"

#define MAGIC "XZRG"
#define VERSION 3
#define HEADER_SIZE 64
#define ENTRY_SIZE 32
#define ALIGN 4
#define FLAG_HAS_CRC (1u << 0)
#define FORMAT_RGBA8888 0   // 旧 XZRG v2 像素格式（XZRG v3 起不再产出，加载期拒绝）
#define FORMAT_RGB565A8 1   // XZRG v3：RGB565(小端 2B) + A8(1B) 紧凑 3B/px，zlib 压缩

const char* rig_err_str(RigErr e) {
    switch (e) {
        case RIG_OK: return "ok";
        case RIG_ERR_ARG: return "参数非法";
        case RIG_ERR_MAGIC: return "资源包标识不匹配";
        case RIG_ERR_VERSION: return "资源包版本不支持";
        case RIG_ERR_TRUNCATED: return "资源包被截断或段越界";
        case RIG_ERR_CRC: return "资源包内容校验不一致";
        case RIG_ERR_FORMAT: return "不支持的像素格式";
        case RIG_ERR_JSON: return "主题描述无法解析";
        case RIG_ERR_STRUCT: return "主题描述结构非法";
        case RIG_ERR_IMAGE: return "素材与主题引用不一致";
        case RIG_ERR_NOMEM: return "内存不足";
        default: return "未知错误";
    }
}

static uint32_t rd_u32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void set_err(char* buf, size_t sz, const char* fmt, ...) {
    if (!buf || sz == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sz, fmt, ap);
    va_end(ap);
}

// ─────────────────────────── 结构校验（加载期） ───────────────────────────
typedef struct {
    RigTheme* t;
    char* err;
    size_t errsz;
} Ctx;

static int fail(Ctx* c, const char* fmt, ...) {
    if (c->err && c->errsz) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(c->err, c->errsz, fmt, ap);
        va_end(ap);
    }
    return 0;  // 便于 return fail(...) 的写法
}

/* cJSON 默认分配器直连 libc malloc（片内 RAM）：主题树数千节点常驻会吃掉片内堆大头
 * （片内总预算 ~365KB，真机上还要让给 WiFi/BT/音频），UT 里更是导致后续任务创建 -1。
 * 解析窗口内临时把 cJSON hooks 指向 rig 分配器（与主题容器同源：固件侧 PSRAM 优先、
 * 片内兜底；host 测试侧仍为 libc malloc），树随主题常驻 PSRAM。ESP-IDF 的 malloc/free/
 * heap_caps_* 同属一个多堆分配器（指针可互释放），窗口与其它 cJSON 使用方并发也安全；
 * 离开窗口立即恢复默认 hooks（cJSON_InitHooks(NULL)）。释放侧对称见 rig_types.c。 */
static cJSON* json_parse_with_rig_hooks(const char* text, size_t len) {
    cJSON_Hooks h;
    h.malloc_fn = rig_alloc;
    h.free_fn = rig_free;
    cJSON_InitHooks(&h);
    cJSON* root = cJSON_ParseWithLength(text, len);
    cJSON_InitHooks(NULL);
    return root;
}

static char* dup_str(const char* s) {
    if (!s) return NULL;
    const size_t n = strlen(s) + 1;
    char* d = (char*)rig_alloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static double json_num(const cJSON* o, const char* key, double defv, bool* has) {
    const cJSON* v = o ? cJSON_GetObjectItemCaseSensitive(o, key) : NULL;
    if (cJSON_IsNumber(v)) { if (has) *has = true; return v->valuedouble; }
    if (has) *has = false;
    return defv;
}

static bool parse_parameters(Ctx* c, const cJSON* root) {
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(root, "parameters");
    if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) == 0)
        return fail(c, "缺少 parameters");
    const int n = cJSON_GetArraySize(arr);
    RigTheme* t = c->t;
    t->params = (RigParamDef*)rig_alloc(sizeof(RigParamDef) * n);
    if (!t->params) return fail(c, "parameters 分配失败");
    memset(t->params, 0, sizeof(RigParamDef) * n);
    t->param_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, arr) {
        RigParamDef* p = &t->params[i++];
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(it, "name");
        if (!cJSON_IsString(name)) return fail(c, "parameter 缺少 name");
        p->name = dup_str(name->valuestring);
        p->min = json_num(it, "min", 0, NULL);
        p->max = json_num(it, "max", 1, NULL);
        bool has_neutral = false;
        p->neutral = json_num(it, "neutral", p->min, &has_neutral);
        if (!has_neutral) return fail(c, "参数 %s 缺少 neutral", p->name ? p->name : "?");
        if (!(p->min <= p->neutral && p->neutral <= p->max))
            return fail(c, "参数 %s 的 neutral 不在 [min,max] 内", p->name);
        const cJSON* g = cJSON_GetObjectItemCaseSensitive(it, "group");
        if (cJSON_IsString(g)) p->group = dup_str(g->valuestring);
        const cJSON* d = cJSON_GetObjectItemCaseSensitive(it, "discrete");
        p->discrete = cJSON_IsTrue(d);
    }
    return 1;
}

static bool parse_derived(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(root, "derived");
    if (!arr) return 1;
    if (!cJSON_IsArray(arr)) return fail(c, "derived 不是数组");
    const int n = cJSON_GetArraySize(arr);
    t->derived = (RigDerivedDef*)rig_alloc(sizeof(RigDerivedDef) * (n ? n : 1));
    if (!t->derived) return fail(c, "derived 分配失败");
    memset(t->derived, 0, sizeof(RigDerivedDef) * (n ? n : 1));
    t->derived_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, arr) {
        RigDerivedDef* d = &t->derived[i++];
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(it, "name");
        if (!cJSON_IsString(name)) return fail(c, "derived 缺少 name");
        d->name = dup_str(name->valuestring);
        const cJSON* op = cJSON_GetObjectItemCaseSensitive(it, "op");
        const char* ops = cJSON_IsString(op) ? op->valuestring : "mul";
        if (strcmp(ops, "mul") == 0) d->op = RIG_OP_MUL;
        else if (strcmp(ops, "min") == 0) d->op = RIG_OP_MIN;
        else if (strcmp(ops, "max") == 0) d->op = RIG_OP_MAX;
        else if (strcmp(ops, "add") == 0) d->op = RIG_OP_ADD;
        else return fail(c, "derived %s 的 op 非法", d->name);
        const cJSON* of = cJSON_GetObjectItemCaseSensitive(it, "of");
        if (!cJSON_IsArray(of) || cJSON_GetArraySize(of) == 0)
            return fail(c, "derived %s 缺少 of", d->name);
        const int m = cJSON_GetArraySize(of);
        d->of_index = (int*)rig_alloc(sizeof(int) * m);
        d->of_invert = (bool*)rig_alloc(sizeof(bool) * m);
        if (!d->of_index || !d->of_invert) return fail(c, "derived of 分配失败");
        memset(d->of_invert, 0, sizeof(bool) * m);
        d->of_count = m;
        int k = 0;
        const cJSON* oi = NULL;
        cJSON_ArrayForEach(oi, of) {
            const char* pname = NULL;
            if (cJSON_IsString(oi)) pname = oi->valuestring;
            else {
                const cJSON* pn = cJSON_GetObjectItemCaseSensitive(oi, "param");
                if (!cJSON_IsString(pn)) return fail(c, "derived %s 的 of 项非法", d->name);
                pname = pn->valuestring;
                const cJSON* inv = cJSON_GetObjectItemCaseSensitive(oi, "invert");
                d->of_invert[k] = cJSON_IsTrue(inv);
            }
            const int idx = rig_theme_find_param(t, pname);
            if (idx < 0) return fail(c, "derived %s 引用了不存在的参数 %s", d->name, pname);
            d->of_index[k++] = idx;
        }
    }
    return 1;
}

static bool parse_part_place(const cJSON* obj, double out[4], bool required, const char* what,
                             Ctx* c) {
    const cJSON* pl = cJSON_GetObjectItemCaseSensitive(obj, "place");
    if (!cJSON_IsArray(pl) || cJSON_GetArraySize(pl) != 4) {
        if (required) fail(c, "%s 缺少 place", what);
        return !required;
    }
    int k = 0;
    const cJSON* v = NULL;
    cJSON_ArrayForEach(v, pl) {
        if (!cJSON_IsNumber(v)) return fail(c, "%s 的 place 含非数值", what);
        out[k++] = v->valuedouble;
    }
    return 1;
}

static bool parse_parts(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(root, "parts");
    if (!cJSON_IsArray(arr) || cJSON_GetArraySize(arr) == 0) return fail(c, "缺少 parts");
    const int n = cJSON_GetArraySize(arr);
    t->parts = (RigPartDef*)rig_alloc(sizeof(RigPartDef) * n);
    if (!t->parts) return fail(c, "parts 分配失败");
    memset(t->parts, 0, sizeof(RigPartDef) * n);
    t->part_count = n;

    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, arr) {
        RigPartDef* p = &t->parts[i++];
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(it, "id");
        if (!cJSON_IsString(id)) return fail(c, "part 缺少 id");
        p->id = dup_str(id->valuestring);
        const cJSON* image = cJSON_GetObjectItemCaseSensitive(it, "image");
        const cJSON* frames = cJSON_GetObjectItemCaseSensitive(it, "frames");
        const cJSON* shapes = cJSON_GetObjectItemCaseSensitive(it, "shapes");
        const char* ty = NULL;
        const cJSON* tys = cJSON_GetObjectItemCaseSensitive(it, "type");
        if (cJSON_IsString(tys)) ty = tys->valuestring;
        if (ty) {
            if (strcmp(ty, "image") == 0) p->kind = RIG_PART_IMAGE;
            else if (strcmp(ty, "frames") == 0) p->kind = RIG_PART_FRAMES;
            else if (strcmp(ty, "mask") == 0) p->kind = RIG_PART_MASK;
            else p->kind = RIG_PART_GROUP;
        } else {
            p->kind = shapes ? RIG_PART_MASK : frames ? RIG_PART_FRAMES
                      : image ? RIG_PART_IMAGE : RIG_PART_GROUP;
        }
        p->image_index = -1;
        p->parent = -1;
        p->clip = -1;
        p->follow_mask = -1;
        p->base_shape = -1;
        p->frame_default_index = -1;
        p->alpha = 1.0;
        p->z = 0.0;
        p->fade_ms = 0.0;
        bool has_alpha = false;
        p->alpha = json_num(it, "alpha", 1.0, &has_alpha);
        (void)has_alpha;
        p->z = json_num(it, "z", 0.0, NULL);
        p->fade_ms = json_num(it, "fade_ms", 0.0, NULL);
        p->locked = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(it, "locked"));

        if (cJSON_IsString(image)) {
            p->image = dup_str(image->valuestring);
            p->image_index = rig_theme_find_image(t, p->image);
            if (p->image_index < 0) return fail(c, "部件 %s 的素材 %s 不在资源包里", p->id, p->image);
        }
        // place / pivot
        char what[160];
        snprintf(what, sizeof(what), "部件 %s", p->id ? p->id : "?");
        if (!parse_part_place(it, p->place, false, what, c)) return 0;
        const cJSON* pv = cJSON_GetObjectItemCaseSensitive(it, "pivot");
        if (cJSON_IsArray(pv) && cJSON_GetArraySize(pv) == 2) {
            int k = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, pv) { p->pivot[k++] = v->valuedouble; }
            p->has_pivot = true;
        }

        // frames
        if (cJSON_IsObject(frames)) {
            const int fc = cJSON_GetArraySize(frames);
            p->frames = (RigFrameDef*)rig_alloc(sizeof(RigFrameDef) * (fc ? fc : 1));
            if (!p->frames) return fail(c, "frames 分配失败");
            memset(p->frames, 0, sizeof(RigFrameDef) * (fc ? fc : 1));
            p->frame_count = fc;
            int k = 0;
            const cJSON* f = NULL;
            cJSON_ArrayForEach(f, frames) {
                RigFrameDef* fd = &p->frames[k++];
                fd->name = dup_str(f->string);
                fd->image = -1;
                if (cJSON_IsString(f)) {
                    fd->image = rig_theme_find_image(t, f->valuestring);
                } else {
                    const cJSON* fi = cJSON_GetObjectItemCaseSensitive(f, "image");
                    if (cJSON_IsString(fi)) fd->image = rig_theme_find_image(t, fi->valuestring);
                    char fw[200];
                    snprintf(fw, sizeof(fw), "部件 %s 的帧 %s", p->id, f->string);
                    if (!parse_part_place(f, fd->place, false, fw, c)) return 0;
                }
                if (fd->image < 0) return fail(c, "部件 %s 的帧 %s 素材缺失", p->id, f->string);
                if (fd->place[2] <= 0 && fd->place[3] <= 0) {
                    memcpy(fd->place, p->place, sizeof(fd->place));
                }
            }
            const cJSON* fdef = cJSON_GetObjectItemCaseSensitive(it, "frame");
            if (cJSON_IsString(fdef)) {
                p->frame_default = dup_str(fdef->valuestring);
                p->frame_default_index = rig_theme_find_frame(p, p->frame_default);
                if (p->frame_default_index < 0)
                    return fail(c, "部件 %s 的默认帧 %s 不存在", p->id, p->frame_default);
            }
        }

        // mask
        if (cJSON_IsObject(shapes)) {
            const cJSON* cols = cJSON_GetObjectItemCaseSensitive(it, "columns");
            if (!cJSON_IsObject(cols)) return fail(c, "遮罩 %s 缺少 columns", p->id);
            p->columns.x0 = json_num(cols, "x0", 0, NULL);
            p->columns.step = json_num(cols, "step", 1, NULL);
            p->columns.n = (int)json_num(cols, "n", 0, NULL);
            if (p->columns.n <= 0 || p->columns.step == 0)
                return fail(c, "遮罩 %s 的 columns 非法", p->id);
            const int sc = cJSON_GetArraySize(shapes);
            p->shapes = (RigMaskShape*)rig_alloc(sizeof(RigMaskShape) * (sc ? sc : 1));
            if (!p->shapes) return fail(c, "shapes 分配失败");
            memset(p->shapes, 0, sizeof(RigMaskShape) * (sc ? sc : 1));
            p->shape_count = sc;
            int k = 0;
            const cJSON* s = NULL;
            cJSON_ArrayForEach(s, shapes) {
                RigMaskShape* ms = &p->shapes[k++];
                ms->name = dup_str(s->string);
                ms->top = (float*)rig_alloc(sizeof(float) * p->columns.n);
                ms->bot = (float*)rig_alloc(sizeof(float) * p->columns.n);
                if (!ms->top || !ms->bot) return fail(c, "形状数组分配失败");
                const cJSON* top = cJSON_GetObjectItemCaseSensitive(s, "top");
                const cJSON* bot = cJSON_GetObjectItemCaseSensitive(s, "bot");
                if (!cJSON_IsArray(top) || cJSON_GetArraySize(top) != p->columns.n ||
                    !cJSON_IsArray(bot) || cJSON_GetArraySize(bot) != p->columns.n)
                    return fail(c, "遮罩 %s 的形状 %s 列数不是 %d", p->id, ms->name, p->columns.n);
                int m = 0;
                const cJSON* v = NULL;
                cJSON_ArrayForEach(v, top) ms->top[m++] = (float)v->valuedouble;
                m = 0;
                cJSON_ArrayForEach(v, bot) ms->bot[m++] = (float)v->valuedouble;
            }
            const cJSON* bs = cJSON_GetObjectItemCaseSensitive(it, "base");
            if (!cJSON_IsString(bs)) return fail(c, "遮罩 %s 缺少 base", p->id);
            for (int q = 0; q < p->shape_count; ++q)
                if (p->shapes[q].name && strcmp(p->shapes[q].name, bs->valuestring) == 0)
                    p->base_shape = q;
            if (p->base_shape < 0) return fail(c, "遮罩 %s 的 base 形状不存在", p->id);
            p->feather = json_num(it, "feather", 0.0, NULL);
        }
    }

    // 第二遍：解析 parent / clip / follow 的名字引用
    i = 0;
    cJSON_ArrayForEach(it, arr) {
        RigPartDef* p = &t->parts[i++];
        const cJSON* par = cJSON_GetObjectItemCaseSensitive(it, "parent");
        if (cJSON_IsString(par)) {
            const int idx = rig_theme_find_part(t, par->valuestring);
            if (idx < 0) return fail(c, "部件 %s 的 parent 不存在", p->id);
            p->parent = idx;
        }
        const cJSON* cl = cJSON_GetObjectItemCaseSensitive(it, "clip");
        if (cJSON_IsString(cl)) {
            const int idx = rig_theme_find_part(t, cl->valuestring);
            if (idx < 0 || t->parts[idx].kind != RIG_PART_MASK)
                return fail(c, "部件 %s 的 clip 不是遮罩部件", p->id);
            p->clip = idx;
        }
        const cJSON* fo = cJSON_GetObjectItemCaseSensitive(it, "follow");
        if (cJSON_IsObject(fo)) {
            const cJSON* mk = cJSON_GetObjectItemCaseSensitive(fo, "mask");
            const cJSON* eg = cJSON_GetObjectItemCaseSensitive(fo, "edge");
            if (!cJSON_IsString(mk)) return fail(c, "部件 %s 的 follow 缺少 mask", p->id);
            const int idx = rig_theme_find_part(t, mk->valuestring);
            if (idx < 0 || t->parts[idx].kind != RIG_PART_MASK)
                return fail(c, "部件 %s 跟随的不是遮罩部件", p->id);
            p->follow_mask = idx;
            p->follow_edge = (cJSON_IsString(eg) && strcmp(eg->valuestring, "bot") == 0) ? 1 : 0;
        }
        // 父链成环检查
        int steps = 0, q = p->parent;
        while (q >= 0 && steps++ <= t->part_count) {
            if (q == (int)(p - t->parts)) return fail(c, "部件 %s 的父链成环", p->id);
            q = t->parts[q].parent;
        }
        if (q >= 0) return fail(c, "部件 %s 的父链成环", p->id);
    }
    return 1;
}

static int locked_root(const RigTheme* t, int idx) {
    int guard = 0;
    while (idx >= 0 && guard++ <= t->part_count) {
        if (t->parts[idx].locked) return idx;
        idx = t->parts[idx].parent;
    }
    return -1;
}

static bool parse_bindings(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(root, "bindings");
    if (!arr) return 1;
    if (!cJSON_IsArray(arr)) return fail(c, "bindings 不是数组");
    const int n = cJSON_GetArraySize(arr);
    t->bindings = (RigBindingDef*)rig_alloc(sizeof(RigBindingDef) * (n ? n : 1));
    if (!t->bindings) return fail(c, "bindings 分配失败");
    memset(t->bindings, 0, sizeof(RigBindingDef) * (n ? n : 1));
    t->binding_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, arr) {
        RigBindingDef* b = &t->bindings[i++];
        b->key_shape = -1;
        const cJSON* pn = cJSON_GetObjectItemCaseSensitive(it, "param");
        if (!cJSON_IsString(pn)) return fail(c, "绑定缺少 param");
        b->param = rig_theme_find_param(t, pn->valuestring);
        if (b->param < 0) return fail(c, "绑定引用了不存在的参数 %s", pn->valuestring);
        const cJSON* pr = cJSON_GetObjectItemCaseSensitive(it, "prop");
        const char* ps = cJSON_IsString(pr) ? pr->valuestring : "";
        if (strcmp(ps, "tx") == 0) b->prop = RIG_PROP_TX;
        else if (strcmp(ps, "ty") == 0) b->prop = RIG_PROP_TY;
        else if (strcmp(ps, "rot") == 0) b->prop = RIG_PROP_ROT;
        else if (strcmp(ps, "sx") == 0) b->prop = RIG_PROP_SX;
        else if (strcmp(ps, "sy") == 0) b->prop = RIG_PROP_SY;
        else if (strcmp(ps, "alpha") == 0) b->prop = RIG_PROP_ALPHA;
        else if (strcmp(ps, "frame") == 0) b->prop = RIG_PROP_FRAME;
        else if (strcmp(ps, "shape") == 0) b->prop = RIG_PROP_SHAPE;
        else return fail(c, "绑定的 prop 非法：%s", ps);

        // 目标部件
        const cJSON* parts = cJSON_GetObjectItemCaseSensitive(it, "parts");
        const cJSON* part = cJSON_GetObjectItemCaseSensitive(it, "part");
        int cnt = cJSON_IsArray(parts) ? cJSON_GetArraySize(parts) : (cJSON_IsString(part) ? 1 : 0);
        if (cnt <= 0) return fail(c, "绑定未指定部件");
        b->targets = (int*)rig_alloc(sizeof(int) * cnt);
        if (!b->targets) return fail(c, "绑定目标分配失败");
        b->target_count = cnt;
        int k = 0;
        if (cJSON_IsArray(parts)) {
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, parts) {
                if (!cJSON_IsString(v)) return fail(c, "绑定的 parts 含非字符串");
                const int idx = rig_theme_find_part(t, v->valuestring);
                if (idx < 0) return fail(c, "绑定引用的部件 %s 不存在", v->valuestring);
                b->targets[k++] = idx;
            }
        } else {
            const int idx = rig_theme_find_part(t, part->valuestring);
            if (idx < 0) return fail(c, "绑定引用的部件 %s 不存在", part->valuestring);
            b->targets[k++] = idx;
        }
        // 锁定部件只允许 alpha / frame
        if (b->prop != RIG_PROP_ALPHA && b->prop != RIG_PROP_FRAME) {
            for (int q = 0; q < b->target_count; ++q) {
                const int lk = locked_root(t, b->targets[q]);
                if (lk >= 0)
                    return fail(c, "部件 %s 属于锁定部件 %s，不允许移动",
                                t->parts[b->targets[q]].id, t->parts[lk].id);
            }
        }
        // 取值方式：curve / scale / map
        const cJSON* cv = cJSON_GetObjectItemCaseSensitive(it, "curve");
        if (cJSON_IsArray(cv) && cJSON_GetArraySize(cv) > 0) {
            const int cc = cJSON_GetArraySize(cv);
            b->curve = (RigCurvePoint*)rig_alloc(sizeof(RigCurvePoint) * cc);
            if (!b->curve) return fail(c, "curve 分配失败");
            b->curve_count = cc;
            b->has_curve = true;
            int m = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, cv) {
                if (!cJSON_IsArray(v) || cJSON_GetArraySize(v) != 2)
                    return fail(c, "curve 的项必须是 [x, y]");
                const cJSON* x0 = cJSON_GetArrayItem(v, 0);
                const cJSON* y0 = cJSON_GetArrayItem(v, 1);
                if (!cJSON_IsNumber(x0)) return fail(c, "curve 的 x 必须是数值");
                b->curve[m].x = x0->valuedouble;
                b->curve[m].name_index = -1;
                b->curve[m].y = 0;
                if (cJSON_IsNumber(y0)) b->curve[m].y = y0->valuedouble;
                else {
                    if (!cJSON_IsString(y0)) return fail(c, "curve 的 y 只能是数值或字符串");
                    if (b->prop != RIG_PROP_FRAME)
                        return fail(c, "只有 frame 绑定允许字符串型 curve 值");
                    const RigPartDef* p = &t->parts[b->targets[0]];
                    const int fi = rig_theme_find_frame(p, y0->valuestring);
                    if (fi < 0) return fail(c, "帧 %s 不在部件 %s 里", y0->valuestring, p->id);
                    b->curve[m].name_index = fi;
                }
                ++m;
            }
        }
        bool has_scale = false;
        b->scale = json_num(it, "scale", 1.0, &has_scale);
        b->has_scale = has_scale;
        const cJSON* mp = cJSON_GetObjectItemCaseSensitive(it, "map");
        if (cJSON_IsArray(mp)) {
            if (b->prop != RIG_PROP_FRAME) return fail(c, "map 只能用于 frame 绑定");
            const int mc = cJSON_GetArraySize(mp);
            b->map = (int*)rig_alloc(sizeof(int) * (mc ? mc : 1));
            if (!b->map) return fail(c, "map 分配失败");
            b->map_count = mc;
            int m = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, mp) {
                if (cJSON_IsNull(v)) { b->map[m++] = -1; continue; }
                if (!cJSON_IsString(v)) return fail(c, "map 项只能是字符串或 null");
                const int fi = rig_theme_find_frame(&t->parts[b->targets[0]], v->valuestring);
                if (fi < 0) return fail(c, "帧 %s 不在部件里", v->valuestring);
                b->map[m++] = fi;
            }
        }
        if (b->prop == RIG_PROP_SHAPE) {
            const cJSON* key = cJSON_GetObjectItemCaseSensitive(it, "key");
            for (int q = 0; q < b->target_count; ++q) {
                const RigPartDef* p = &t->parts[b->targets[q]];
                if (p->kind != RIG_PART_MASK || !cJSON_IsString(key))
                    return fail(c, "shape 绑定需要遮罩部件与 key");
                int found = -1;
                for (int s = 0; s < p->shape_count; ++s)
                    if (strcmp(p->shapes[s].name, key->valuestring) == 0) found = s;
                if (found < 0) return fail(c, "形状 %s 不在遮罩 %s 里", key->valuestring, p->id);
                b->key_shape = found;
            }
        }
        if (b->prop != RIG_PROP_FRAME && !b->has_curve && !b->has_scale)
            return fail(c, "绑定缺少 curve 或 scale");
    }
    return 1;
}

static bool parse_expressions(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* obj = cJSON_GetObjectItemCaseSensitive(root, "expressions");
    if (!cJSON_IsObject(obj) || cJSON_GetArraySize(obj) == 0) return fail(c, "缺少 expressions");
    const int n = cJSON_GetArraySize(obj);
    t->exprs = (RigExpressionDef*)rig_alloc(sizeof(RigExpressionDef) * n);
    if (!t->exprs) return fail(c, "expressions 分配失败");
    memset(t->exprs, 0, sizeof(RigExpressionDef) * n);
    t->expr_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, obj) {
        RigExpressionDef* e = &t->exprs[i++];
        e->name = dup_str(it->string);
        const cJSON* lv = cJSON_GetObjectItemCaseSensitive(it, "levels");
        if (!cJSON_IsObject(lv) || cJSON_GetArraySize(lv) == 0)
            return fail(c, "表情 %s 缺少 levels", e->name);
        const int lc = cJSON_GetArraySize(lv);
        e->levels = (RigExprLevel*)rig_alloc(sizeof(RigExprLevel) * lc);
        if (!e->levels) return fail(c, "levels 分配失败");
        memset(e->levels, 0, sizeof(RigExprLevel) * lc);
        e->level_count = lc;
        int k = 0;
        const cJSON* l = NULL;
        cJSON_ArrayForEach(l, lv) {
            RigExprLevel* le = &e->levels[k++];
            le->name = dup_str(l->string);
            le->params = (double*)rig_alloc(sizeof(double) * (t->param_count ? t->param_count : 1));
            if (!le->params) return fail(c, "params 分配失败");
            for (int q = 0; q < t->param_count; ++q) le->params[q] = t->params[q].neutral;
            const cJSON* ps = cJSON_GetObjectItemCaseSensitive(l, "params");
            if (!cJSON_IsObject(ps)) return fail(c, "表情 %s/%s 缺少 params", e->name, le->name);
            const cJSON* pv = NULL;
            cJSON_ArrayForEach(pv, ps) {
                const int pi = rig_theme_find_param(t, pv->string);
                if (pi < 0 || pi >= t->param_count)
                    return fail(c, "表情 %s/%s 引用了不存在的参数 %s", e->name, le->name, pv->string);
                if (!cJSON_IsNumber(pv))
                    return fail(c, "表情 %s/%s 的 %s 不是数值", e->name, le->name, pv->string);
                if (pv->valuedouble < t->params[pi].min || pv->valuedouble > t->params[pi].max)
                    return fail(c, "表情 %s/%s 的 %s 超出范围", e->name, le->name, pv->string);
                le->params[pi] = pv->valuedouble;
            }
        }
        const cJSON* tm = cJSON_GetObjectItemCaseSensitive(it, "timing");
        if (tm) {
            e->in_ms = json_num(tm, "in_ms", 0, &e->has_in);
            e->hold_ms = json_num(tm, "hold_ms", 0, &e->has_hold);
            e->out_ms = json_num(tm, "out_ms", 0, &e->has_out);
            const cJSON* go = cJSON_GetObjectItemCaseSensitive(tm, "group_offset_ms");
            if (cJSON_IsObject(go)) {
                const int gc = cJSON_GetArraySize(go);
                e->group_offsets = (RigGroupOffset*)rig_alloc(sizeof(RigGroupOffset) * gc);
                if (!e->group_offsets) return fail(c, "group_offset_ms 分配失败");
                const cJSON* gv = NULL;
                cJSON_ArrayForEach(gv, go) {
                    if (!cJSON_IsNumber(gv)) return fail(c, "group_offset_ms 含非数值");
                    if (strcmp(gv->string, "default") == 0) e->group_offset_default = gv->valuedouble;
                    else {
                        e->group_offsets[e->group_offset_count].group = dup_str(gv->string);
                        e->group_offsets[e->group_offset_count].ms = gv->valuedouble;
                        ++e->group_offset_count;
                    }
                }
            }
        }
        const cJSON* bh = cJSON_GetObjectItemCaseSensitive(it, "behaviors");
        if (cJSON_IsObject(bh)) {
            const int bc = cJSON_GetArraySize(bh);
            e->behavior_overrides = (RigBehaviorOverride*)rig_alloc(
                sizeof(RigBehaviorOverride) * (bc ? bc : 1));
            if (!e->behavior_overrides) return fail(c, "behaviors 分配失败");
            const cJSON* bv = NULL;
            cJSON_ArrayForEach(bv, bh) {
                e->behavior_overrides[e->behavior_override_count].id = dup_str(bv->string);
                e->behavior_overrides[e->behavior_override_count].disable = cJSON_IsFalse(bv);
                e->behavior_overrides[e->behavior_override_count].override_index = -1;
                ++e->behavior_override_count;
            }
        }
        const cJSON* mo = cJSON_GetObjectItemCaseSensitive(it, "motions");
        if (cJSON_IsArray(mo)) {
            const int mc = cJSON_GetArraySize(mo);
            e->motions = (char**)rig_alloc(sizeof(char*) * (mc ? mc : 1));
            if (!e->motions) return fail(c, "motions 分配失败");
            e->motion_count = mc;
            int m = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, mo) {
                if (!cJSON_IsString(v)) return fail(c, "motions 含非字符串");
                if (rig_theme_find_motion(t, v->valuestring) < 0)
                    return fail(c, "表情 %s 的动作 %s 不存在", e->name, v->valuestring);
                e->motions[m++] = dup_str(v->valuestring);
            }
        }
    }
    return 1;
}

static bool parse_motions(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* obj = cJSON_GetObjectItemCaseSensitive(root, "motions");
    if (!obj) return 1;
    if (!cJSON_IsObject(obj)) return fail(c, "motions 不是对象");
    const int n = cJSON_GetArraySize(obj);
    t->motions = (RigMotionDef*)rig_alloc(sizeof(RigMotionDef) * (n ? n : 1));
    if (!t->motions) return fail(c, "motions 分配失败");
    memset(t->motions, 0, sizeof(RigMotionDef) * (n ? n : 1));
    t->motion_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, obj) {
        RigMotionDef* m = &t->motions[i++];
        m->name = dup_str(it->string);
        m->loop = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(it, "loop"));
        const cJSON* ks = cJSON_GetObjectItemCaseSensitive(it, "keys");
        if (!cJSON_IsObject(ks)) return fail(c, "动作 %s 缺少 keys", m->name);
        const int tc = cJSON_GetArraySize(ks);
        m->tracks = (RigMotionTrack*)rig_alloc(sizeof(RigMotionTrack) * (tc ? tc : 1));
        if (!m->tracks) return fail(c, "keys 分配失败");
        memset(m->tracks, 0, sizeof(RigMotionTrack) * (tc ? tc : 1));
        m->track_count = tc;
        int k = 0;
        const cJSON* kv = NULL;
        cJSON_ArrayForEach(kv, ks) {
            if (!cJSON_IsArray(kv) || cJSON_GetArraySize(kv) == 0)
                return fail(c, "动作 %s 的关键帧必须是非空 [[t,v]...]", m->name);
            const int pi = rig_theme_find_param(t, kv->string);
            if (pi < 0) return fail(c, "动作 %s 引用了不存在的参数 %s", m->name, kv->string);
            m->tracks[k].param = pi;
            m->tracks[k].key_count = cJSON_GetArraySize(kv);
            m->tracks[k].keys = (RigKey*)rig_alloc(
                sizeof(RigKey) * m->tracks[k].key_count);
            if (!m->tracks[k].keys) return fail(c, "关键帧分配失败");
            int q = 0;
            const cJSON* pair = NULL;
            cJSON_ArrayForEach(pair, kv) {
                if (!cJSON_IsArray(pair) || cJSON_GetArraySize(pair) != 2)
                    return fail(c, "动作 %s 的关键帧项必须是 [t, v]", m->name);
                m->tracks[k].keys[q].t = cJSON_GetArrayItem(pair, 0)->valuedouble;
                m->tracks[k].keys[q].v = cJSON_GetArrayItem(pair, 1)->valuedouble;
                ++q;
            }
            ++k;
        }
    }
    return 1;
}

static bool parse_behaviors(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(root, "behaviors");
    if (!arr) return 1;
    if (!cJSON_IsArray(arr)) return fail(c, "behaviors 不是数组");
    const int n = cJSON_GetArraySize(arr);
    t->behaviors = (RigBehaviorDef*)rig_alloc(sizeof(RigBehaviorDef) * (n ? n : 1));
    if (!t->behaviors) return fail(c, "behaviors 分配失败");
    memset(t->behaviors, 0, sizeof(RigBehaviorDef) * (n ? n : 1));
    t->behavior_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, arr) {
        RigBehaviorDef* b = &t->behaviors[i++];
        const cJSON* id = cJSON_GetObjectItemCaseSensitive(it, "id");
        if (!cJSON_IsString(id)) return fail(c, "驱动器缺少 id");
        b->id = dup_str(id->valuestring);
        const cJSON* ty = cJSON_GetObjectItemCaseSensitive(it, "type");
        const char* ts = cJSON_IsString(ty) ? ty->valuestring : "pulse";
        if (strcmp(ts, "pulse") == 0) b->type = RIG_BEHAVIOR_PULSE;
        else if (strcmp(ts, "sequence") == 0) b->type = RIG_BEHAVIOR_SEQUENCE;
        else if (strcmp(ts, "audio") == 0) b->type = RIG_BEHAVIOR_AUDIO;
        else return fail(c, "驱动器 %s 的 type 非法：%s", b->id, ts);
        const cJSON* pn = cJSON_GetObjectItemCaseSensitive(it, "param");
        if (!cJSON_IsString(pn)) return fail(c, "驱动器 %s 缺少 param", b->id);
        b->param = rig_theme_find_param(t, pn->valuestring);
        if (b->param < 0) return fail(c, "驱动器 %s 的参数不存在", b->id);
        b->enabled = !cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(it, "enabled"));
        const cJSON* iv = cJSON_GetObjectItemCaseSensitive(it, "interval_ms");
        if (cJSON_IsArray(iv) && cJSON_GetArraySize(iv) == 2) {
            b->interval_lo = cJSON_GetArrayItem(iv, 0)->valuedouble;
            b->interval_hi = cJSON_GetArrayItem(iv, 1)->valuedouble;
        }
        b->dur_ms = json_num(it, "dur_ms", 0, NULL);
        b->rise = json_num(it, "rise", 0.5, NULL);
        const cJSON* sq = cJSON_GetObjectItemCaseSensitive(it, "sequence");
        if (cJSON_IsArray(sq)) {
            b->sequence_count = cJSON_GetArraySize(sq);
            b->sequence = (double*)rig_alloc(sizeof(double) * (b->sequence_count ? b->sequence_count : 1));
            if (!b->sequence) return fail(c, "sequence 分配失败");
            int k = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, sq) b->sequence[k++] = v->valuedouble;
        }
        const cJSON* hd = cJSON_GetObjectItemCaseSensitive(it, "hold_ms");
        if (cJSON_IsObject(hd)) {
            b->hold_lo = json_num(hd, "min", 0, NULL);
            b->hold_hi = json_num(hd, "max", 0, NULL);
        }
        const cJSON* idlv = cJSON_GetObjectItemCaseSensitive(it, "idle_values");
        if (cJSON_IsArray(idlv)) {
            b->idle_value_count = cJSON_GetArraySize(idlv);
            b->idle_values = (double*)rig_alloc(sizeof(double) * (b->idle_value_count ? b->idle_value_count : 1));
            if (!b->idle_values) return fail(c, "idle_values 分配失败");
            int k = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, idlv) b->idle_values[k++] = v->valuedouble;
        }
        b->idle_hold_ms = json_num(it, "idle_hold_ms", 0, &b->has_idle_hold);
        b->duration_ms = json_num(it, "duration_ms", 0, NULL);
        b->min_switch_ms = json_num(it, "min_switch_ms", 0, NULL);
        const cJSON* env = cJSON_GetObjectItemCaseSensitive(it, "envelope");
        if (cJSON_IsObject(env)) {
            b->attack_ms = json_num(env, "attack_ms", 0, NULL);
            b->release_ms = json_num(env, "release_ms", 0, NULL);
        }
        // 连续开合映射区间（声明显式 rms_min/rms_max 时启用；缺省 0/0 → 退回离散 bands）。
        b->rms_min = json_num(it, "rms_min", 0, NULL);
        b->rms_max = json_num(it, "rms_max", 0, NULL);
        const cJSON* bs = cJSON_GetObjectItemCaseSensitive(it, "bands");
        if (cJSON_IsArray(bs)) {
            b->band_count = cJSON_GetArraySize(bs);
            b->bands = (RigBand*)rig_alloc(sizeof(RigBand) * (b->band_count ? b->band_count : 1));
            b->band_values = (double*)rig_alloc(sizeof(double) * (b->band_count ? b->band_count : 1));
            if (!b->bands || !b->band_values) return fail(c, "bands 分配失败");
            memset(b->bands, 0, sizeof(RigBand) * (b->band_count ? b->band_count : 1));
            int k = 0;
            const cJSON* v = NULL;
            cJSON_ArrayForEach(v, bs) {
                bool has_ge = false, has_lt = false;
                b->bands[k].ge = json_num(v, "energy_ge", 0, &has_ge);
                b->bands[k].has_ge = has_ge;
                b->bands[k].lt = json_num(v, "energy_lt", 0, &has_lt);
                b->bands[k].has_lt = has_lt;
                const cJSON* hy = cJSON_GetObjectItemCaseSensitive(v, "hysteresis");
                if (cJSON_IsArray(hy) && cJSON_GetArraySize(hy) == 2) {
                    b->bands[k].hyst_lo = cJSON_GetArrayItem(hy, 0)->valuedouble;
                    b->bands[k].hyst_hi = cJSON_GetArrayItem(hy, 1)->valuedouble;
                    b->bands[k].has_hyst = true;
                }
                const cJSON* val = cJSON_GetObjectItemCaseSensitive(v, "value");
                b->band_values[k] = cJSON_IsNumber(val) ? val->valuedouble : 0;
                b->bands[k].value_index = k;
                ++k;
            }
        }
    }
    return 1;
}

static bool parse_commands(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* obj = cJSON_GetObjectItemCaseSensitive(root, "commands");
    if (!obj) return 1;
    if (!cJSON_IsObject(obj)) return fail(c, "commands 不是对象");
    const int n = cJSON_GetArraySize(obj);
    t->commands = (RigCommandDef*)rig_alloc(sizeof(RigCommandDef) * n);
    if (!t->commands) return fail(c, "commands 分配失败");
    memset(t->commands, 0, sizeof(RigCommandDef) * n);
    t->command_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, obj) {
        RigCommandDef* cd = &t->commands[i++];
        cd->name = dup_str(it->string);
        cd->expression = -1; cd->level = -1; cd->behavior = -1; cd->motion = -1;
        const cJSON* ex = cJSON_GetObjectItemCaseSensitive(it, "expression");
        if (cJSON_IsString(ex)) {
            cd->expression = rig_theme_find_expression(t, ex->valuestring);
            if (cd->expression < 0) return fail(c, "指令 %s 的表情不存在", cd->name);
            cd->level = t->exprs[cd->expression].level_count - 1;  // 未声明时取最后一档
            const cJSON* lv = cJSON_GetObjectItemCaseSensitive(it, "level");
            if (cJSON_IsString(lv)) {
                int found = -1;
                for (int q = 0; q < t->exprs[cd->expression].level_count; ++q)
                    if (strcmp(t->exprs[cd->expression].levels[q].name, lv->valuestring) == 0)
                        found = q;
                if (found < 0) return fail(c, "指令 %s 的档位不存在", cd->name);
                cd->level = found;
            }
        }
        const cJSON* bh = cJSON_GetObjectItemCaseSensitive(it, "behavior");
        if (cJSON_IsString(bh)) {
            cd->behavior = rig_theme_find_behavior(t, bh->valuestring);
            if (cd->behavior < 0) return fail(c, "指令 %s 的驱动器不存在", cd->name);
            const cJSON* ac = cJSON_GetObjectItemCaseSensitive(it, "action");
            cd->behavior_action = (cJSON_IsString(ac) && strcmp(ac->valuestring, "stop") == 0) ? 1 : 0;
        }
        const cJSON* mo = cJSON_GetObjectItemCaseSensitive(it, "motion");
        if (cJSON_IsString(mo)) {
            cd->motion = rig_theme_find_motion(t, mo->valuestring);
            if (cd->motion < 0) return fail(c, "指令 %s 的动作不存在", cd->name);
        }
    }
    return 1;
}

// ─────────────────────────── 表情卡（20261116_standard-emotion-set / AC-105）───────────────────────────
// 主题顶层 cards[]：{symbol,name,desc,expr,standard}，卡与形象多对一（expr → expressions key）。
// 装载期校验（任一不满足 → 整包判非法，走既有 RIG_ERR_STRUCT 失败路径，调用方保留旧主题）：
//   · symbol/name/desc 必填且非空；expr 必填且必须命中 expressions 键集合；
//   · symbol 主题内唯一；
//   · standard 不校验（服务端侧标注，设备端不透明字符串，缺省空串）；
//   · 字段超容量即拒包（定长内嵌数组，见 rig_types.h RigCardDef），不静默截断。
// 缺 cards 键 / 空数组 → 无卡放行（既有主题零影响）。
static bool card_field_copy(Ctx* c, char* dst, size_t cap, const cJSON* obj, const char* key,
                            bool required, const char* label) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (!cJSON_IsString(v) || v->valuestring[0] == '\0') {
        if (required) return fail(c, "表情卡 %s 缺少 %s 或为空", label, key);
        return 1;   // 可缺省：保持空串
    }
    const size_t need = strlen(v->valuestring) + 1;
    if (need > cap)
        return fail(c, "表情卡 %s 的 %s 超长（%uB > 容量 %uB）", label, key,
                    (unsigned)need, (unsigned)cap);
    memcpy(dst, v->valuestring, need);
    return 1;
}

static bool parse_cards(Ctx* c, const cJSON* root) {
    RigTheme* t = c->t;
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(root, "cards");
    if (!arr) return 1;               // 缺键：无卡主题，放行
    if (!cJSON_IsArray(arr)) return fail(c, "cards 不是数组");
    const int n = cJSON_GetArraySize(arr);
    if (n <= 0) return 1;             // 空数组视同无卡
    t->cards = (RigCardDef*)rig_alloc(sizeof(RigCardDef) * n);
    if (!t->cards) return fail(c, "cards 分配失败");
    memset(t->cards, 0, sizeof(RigCardDef) * n);
    t->card_count = n;
    int i = 0;
    const cJSON* it = NULL;
    cJSON_ArrayForEach(it, arr) {
        RigCardDef* cd = &t->cards[i++];
        // 失败信息用卡标识定位：symbol 优先，退而 name，再退序号
        char label[RIG_CARD_SYMBOL_MAX + 16];
        const cJSON* sym = cJSON_GetObjectItemCaseSensitive(it, "symbol");
        if (cJSON_IsString(sym) && sym->valuestring[0])
            snprintf(label, sizeof(label), "%s", sym->valuestring);
        else {
            const cJSON* nm = cJSON_GetObjectItemCaseSensitive(it, "name");
            if (cJSON_IsString(nm) && nm->valuestring[0])
                snprintf(label, sizeof(label), "%s", nm->valuestring);
            else
                snprintf(label, sizeof(label), "#%d", i - 1);
        }
        if (!card_field_copy(c, cd->symbol, sizeof(cd->symbol), it, "symbol", true, label)) return 0;
        if (!card_field_copy(c, cd->name, sizeof(cd->name), it, "name", true, label)) return 0;
        if (!card_field_copy(c, cd->desc, sizeof(cd->desc), it, "desc", true, label)) return 0;
        if (!card_field_copy(c, cd->expr, sizeof(cd->expr), it, "expr", true, label)) return 0;
        if (!card_field_copy(c, cd->standard, sizeof(cd->standard), it, "standard", false, label)) return 0;
        // expr 必须指向本主题已声明的形象（expressions 键，parse_expressions 已先行解析）
        if (rig_theme_find_expression(t, cd->expr) < 0)
            return fail(c, "表情卡 %s 的 expr %s 不是已声明的形象", cd->symbol, cd->expr);
        // symbol 主题内唯一（与此前已解析的卡两两比对）
        for (int j = 0; j + 1 < i; ++j)
            if (strcmp(t->cards[j].symbol, cd->symbol) == 0)
                return fail(c, "表情卡 symbol 重复：%s", cd->symbol);
    }
    return 1;
}

// ─────────────────────────── 入口 ───────────────────────────
// 段读取源（20261026 / AC-70）：
//   · 内存模式 raw != NULL：整包已在一块连续缓冲里，直接指针访问（既有路径，零行为变化）；
//   · 流模式 raw == NULL：段数据经 reader 按 offset 现读，包不必整体驻留。
typedef struct {
    uint8_t* raw;        // 内存模式：整包缓冲
    rig_read_fn reader;  // 流模式：段读取器
    void* ctx;           // 流模式读取上下文
} RigSrc;

// 从源读 [off, off+len) 到 dst：成功 true，越界 / 读取失败 false。
// 调用方一律按「段」请求，流式实现者因此不必缓冲整个包（这是免除单一连续大块的关键）。
static bool src_read(const RigSrc* s, size_t off, void* dst, size_t len) {
    if (len == 0) return true;
    if (s->raw != NULL) {
        memcpy(dst, s->raw + off, len);
        return true;
    }
    return s->reader(s->ctx, off, (uint8_t*)dst, len) == len;
}

// 把一个素材的压缩数据解压并展开为 RGBA8888（20261028 / XZRG v3）。
// comp/comp_size：zlib 流（与 Python zlib.compress 同格式）；out_rgba/rgba_size：w*h*4。
// 成功返回 0；解压失败或尺寸不符返回 -1（调用方以 RIG_ERR_IMAGE 终止）。
//
// 2026-11-03 原位展开修复：不再先分配独立的 3B/px 中间缓冲 tmp（底图需 388KB）——
// 运行时 PSRAM 余量不足以同时容纳「缓存工作集 + tmp + rgba」双缓冲，切表情淘汰底图后
// 重展开必现 tmp 静默分配失败（曾以「inflate 失败」文案误导排查）。现改为 zlib/tinfl
// **直接解压进 out_rgba 的前 px*3 字节**，随后**从尾向前**原位把 3B/px 展开为 4B/px：
// 目标写位 4i ≥ 源读位 3i+2（i≥1 时严格大于），反向遍历不会破坏未处理的源字节，
// 双端（ESP tinfl / host zlib）同一实现，展开结果与原两缓冲版本逐字节一致。
static int inflate_to_rgba8888(const uint8_t* comp, uint32_t comp_size,
                               uint8_t* out_rgba, uint32_t rgba_size) {
    const uint32_t px = rgba_size / 4;
    const uint32_t packed = px * 3;  // RGB565+A8 紧凑 3B/px（解压目标 = out_rgba 前段）
#ifdef ESP_PLATFORM
    // ROM tinfl：解压完整 zlib 流（TINFL_FLAG_PARSE_ZLIB_HEADER，含 adler32 校验）。
    // 成功返回解压字节数，失败返回 TINFL_STATUS_FAILED（(size_t)-1）——统一以「解压字节数
    // == 紧凑尺寸」判定，与 host 侧 zlib uncompress 同口径。
    const size_t n = tinfl_decompress_mem_to_mem(out_rgba, (size_t)packed, comp, comp_size,
                                                 TINFL_FLAG_PARSE_ZLIB_HEADER);
    if (n != (size_t)packed) {
        return -1;
    }
#else
    uLongf dest = (uLongf)packed;
    if (uncompress(out_rgba, &dest, comp, comp_size) != Z_OK || dest != packed) {
        return -1;
    }
#endif
    // RGB565(小端 2B) + A8(1B) → RGBA8888（与 pack_rig 量化逆运算；与送显 RGB565 同字节序）。
    // 原位、从尾向前：4i > 3i+2 恒成立（i≥1），写不破坏未读源；i=0 时 4i=0>3i+2=2 不成立，
    // 但 i=0 写 [0..3] 读 [0..2]，写 [0..2] 覆盖源 [0..2] 前已读入寄存器，安全。
    for (uint32_t i = px; i > 0; --i) {
        const uint32_t j = i - 1;
        const uint8_t lo = out_rgba[3 * j], hi = out_rgba[3 * j + 1], a = out_rgba[3 * j + 2];
        const uint16_t c = (uint16_t)lo | ((uint16_t)hi << 8);
        const uint8_t r5 = c & 0x1F, g6 = (c >> 5) & 0x3F, b5 = (c >> 11) & 0x1F;
        out_rgba[4 * j]     = (uint8_t)((r5 << 3) | (r5 >> 2));
        out_rgba[4 * j + 1] = (uint8_t)((g6 << 2) | (g6 >> 4));
        out_rgba[4 * j + 2] = (uint8_t)((b5 << 3) | (b5 >> 2));
        out_rgba[4 * j + 3] = a;
    }
    return 0;
}

static RigErr parse_check(const RigSrc* src, size_t size, bool take_ownership, RigTheme** out,
                          char* errbuf, size_t errbufsz) {
    uint8_t* raw = src->raw;
    if (size < HEADER_SIZE) {
        set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_ARG));
        return RIG_ERR_ARG;
    }
    // 头部（64B）：两种模式都经 src_read 取，保证后续字段 judge 不依赖 raw 指针。
    uint8_t hdr[HEADER_SIZE];
    if (!src_read(src, 0, hdr, sizeof(hdr))) {
        set_err(errbuf, errbufsz, "%s（头部读取失败）", rig_err_str(RIG_ERR_TRUNCATED));
        return RIG_ERR_TRUNCATED;
    }
    if (memcmp(hdr, MAGIC, 4) != 0) {
        set_err(errbuf, errbufsz, "%s（magic=%4.4s，旧 dhpack 已不再支持）",
                rig_err_str(RIG_ERR_MAGIC), (const char*)hdr);
        return RIG_ERR_MAGIC;
    }
    const uint32_t version = rd_u32(hdr + 4);
    if (version != VERSION) {
        set_err(errbuf, errbufsz, "%s（version=%lu）", rig_err_str(RIG_ERR_VERSION),
                (unsigned long)version);
        return RIG_ERR_VERSION;
    }
    const uint32_t flags = rd_u32(hdr + 8);
    const uint32_t crc = rd_u32(hdr + 12);
    const uint32_t json_off = rd_u32(hdr + 16), json_size = rd_u32(hdr + 20);
    const uint32_t entry_off = rd_u32(hdr + 24), entry_count = rd_u32(hdr + 28);
    const uint32_t pool_off = rd_u32(hdr + 32), pool_size = rd_u32(hdr + 36);
    const uint32_t blob_off = rd_u32(hdr + 40), blob_size = rd_u32(hdr + 44);

    if (json_off + json_size > size || entry_off + ENTRY_SIZE * entry_count > size ||
        pool_off + pool_size > size || blob_off + blob_size > size) {
        set_err(errbuf, errbufsz, "%s（段超出文件长度 %lu）", rig_err_str(RIG_ERR_TRUNCATED),
                (unsigned long)size);
        return RIG_ERR_TRUNCATED;
    }
    if (flags & FLAG_HAS_CRC) {
        // 流式模式下不做整段缓冲：按 1KiB 分块读并累加（AC-70 免除单一连续大块）。
        const struct { uint32_t off; uint32_t n; } segs[4] = {
            {json_off, json_size},
            {entry_off, ENTRY_SIZE * entry_count},
            {pool_off, pool_size},
            {blob_off, blob_size},
        };
        uint8_t block[1024];
        uint32_t crc_ctx = 0xFFFFFFFFu;
        for (int s = 0; s < 4; ++s) {
            uint32_t done = 0;
            while (done < segs[s].n) {
                const uint32_t left = segs[s].n - done;
                const size_t want = left < sizeof(block) ? left : sizeof(block);
                if (!src_read(src, segs[s].off + done, block, want)) {
                    set_err(errbuf, errbufsz, "%s（校验段读取失败）", rig_err_str(RIG_ERR_TRUNCATED));
                    return RIG_ERR_TRUNCATED;
                }
                for (size_t i = 0; i < want; ++i) {
                    crc_ctx ^= block[i];
                    for (int k = 0; k < 8; ++k)
                        crc_ctx = (crc_ctx >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc_ctx & 1)));
                }
                done += (uint32_t)want;
            }
        }
        const uint32_t acc = ~crc_ctx;
        if (acc != crc) {
            set_err(errbuf, errbufsz, "%s（包内 %08lX，实算 %08lX）", rig_err_str(RIG_ERR_CRC),
                    (unsigned long)crc, (unsigned long)acc);
            return RIG_ERR_CRC;
        }
    }

    RigTheme* t = (RigTheme*)rig_alloc(sizeof(RigTheme));
    if (!t) { set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM)); return RIG_ERR_NOMEM; }
    memset(t, 0, sizeof(*t));

    // 图片表
    if (entry_count > 0) {
        t->images = (RigImageDef*)rig_alloc(sizeof(RigImageDef) * entry_count);
        if (!t->images) { rig_free(t); set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM)); return RIG_ERR_NOMEM; }
        memset(t->images, 0, sizeof(RigImageDef) * entry_count);
        t->image_count = (int)entry_count;
        uint8_t e32[ENTRY_SIZE];   // 逐条读：流式下不假设整表连续可读
        for (uint32_t i = 0; i < entry_count; ++i) {
            if (!src_read(src, entry_off + i * ENTRY_SIZE, e32, sizeof(e32))) {
                rig_theme_free(t);
                set_err(errbuf, errbufsz, "%s（素材表第 %lu 项读取失败）",
                        rig_err_str(RIG_ERR_TRUNCATED), (unsigned long)i);
                return RIG_ERR_TRUNCATED;
            }
            const uint8_t* e = e32;
            const uint32_t nb_off = rd_u32(e), nb_len = rd_u32(e + 4);
            const uint32_t data_off = rd_u32(e + 8), dsize = rd_u32(e + 12);
            const uint16_t w = (uint16_t)(e[16] | (e[17] << 8));
            const uint16_t h = (uint16_t)(e[18] | (e[19] << 8));
            const uint8_t fmt = e[20];
            if (nb_off + nb_len > pool_size || data_off + dsize > blob_size) {
                rig_theme_free(t);
                set_err(errbuf, errbufsz, "%s（第 %lu 个素材越界）", rig_err_str(RIG_ERR_TRUNCATED),
                        (unsigned long)i);
                return RIG_ERR_TRUNCATED;
            }
            // XZRG v3：format=1（RGB565+A8 紧凑 + zlib）；dsize 为压缩后字节数，须 ≤ 展开尺寸。
            if (fmt != FORMAT_RGB565A8 || dsize > (uint32_t)w * h * 4) {
                rig_theme_free(t);
                set_err(errbuf, errbufsz, "%s（第 %lu 个素材）", rig_err_str(RIG_ERR_FORMAT),
                        (unsigned long)i);
                return RIG_ERR_FORMAT;
            }
            RigImageDef* im = &t->images[i];
            im->name = (char*)rig_alloc(nb_len + 1);
            if (!im->name) { rig_theme_free(t); set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM)); return RIG_ERR_NOMEM; }
            if (!src_read(src, pool_off + nb_off, im->name, nb_len)) {
                rig_theme_free(t);
                set_err(errbuf, errbufsz, "%s（素材名读取失败）", rig_err_str(RIG_ERR_TRUNCATED));
                return RIG_ERR_TRUNCATED;
            }
            im->name[nb_len] = '\0';
            im->w = w; im->h = h; im->size = dsize;
            // 像素不在此指向整包：末尾逐素材单独 inflate + 展开后回填（AC-70 / 20261028）。
            im->rgba = NULL;
        }
    }

    // JSON
    char* json_text = (char*)rig_alloc(json_size + 1);
    if (!json_text) { rig_theme_free(t); set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM)); return RIG_ERR_NOMEM; }
    if (!src_read(src, json_off, json_text, json_size)) {
        rig_free(json_text);
        rig_theme_free(t);
        set_err(errbuf, errbufsz, "%s（主题描述读取失败）", rig_err_str(RIG_ERR_TRUNCATED));
        return RIG_ERR_TRUNCATED;
    }
    json_text[json_size] = '\0';
    cJSON* root = json_parse_with_rig_hooks(json_text, json_size);
    rig_free(json_text);
    if (!root) {
        rig_theme_free(t);
        set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_JSON));
        return RIG_ERR_JSON;
    }
    t->json = root;

    const cJSON* meta = cJSON_GetObjectItemCaseSensitive(root, "meta");
    if (!cJSON_IsObject(meta)) {
        rig_theme_free(t);
        set_err(errbuf, errbufsz, "%s（缺少 meta）", rig_err_str(RIG_ERR_STRUCT));
        return RIG_ERR_STRUCT;
    }
    const cJSON* eng = cJSON_GetObjectItemCaseSensitive(meta, "engine");
    if (!cJSON_IsString(eng) || strcmp(eng->valuestring, "rig/v3") != 0) {
        rig_theme_free(t);
        set_err(errbuf, errbufsz, "%s（meta.engine 不是 rig/v3）", rig_err_str(RIG_ERR_STRUCT));
        return RIG_ERR_STRUCT;
    }
    const cJSON* ver = cJSON_GetObjectItemCaseSensitive(meta, "version");
    if (!cJSON_IsNumber(ver) || (int)ver->valuedouble != 3) {
        rig_theme_free(t);
        set_err(errbuf, errbufsz, "%s（meta.version 不是 3）", rig_err_str(RIG_ERR_STRUCT));
        return RIG_ERR_STRUCT;
    }
    const cJSON* ls = cJSON_GetObjectItemCaseSensitive(meta, "logic_size");
    if (!cJSON_IsArray(ls) || cJSON_GetArraySize(ls) != 2) {
        rig_theme_free(t);
        set_err(errbuf, errbufsz, "%s（缺少 meta.logic_size）", rig_err_str(RIG_ERR_STRUCT));
        return RIG_ERR_STRUCT;
    }
    t->logic_w = cJSON_GetArrayItem(ls, 0)->valuedouble;
    t->logic_h = cJSON_GetArrayItem(ls, 1)->valuedouble;
    const cJSON* tid = cJSON_GetObjectItemCaseSensitive(meta, "theme_id");
    t->theme_id = dup_str(cJSON_IsString(tid) ? tid->valuestring : "?");

    Ctx ctx = {t, errbuf, errbufsz};
    if (!parse_parameters(&ctx, root)) goto struct_fail;
    if (!parse_derived(&ctx, root)) goto struct_fail;
    if (!parse_parts(&ctx, root)) goto struct_fail;
    if (!parse_bindings(&ctx, root)) goto struct_fail;
    if (!parse_expressions(&ctx, root)) goto struct_fail;
    if (!parse_motions(&ctx, root)) goto struct_fail;
    if (!parse_behaviors(&ctx, root)) goto struct_fail;
    if (!parse_commands(&ctx, root)) goto struct_fail;
    // 表情卡（AC-105）：须在 parse_expressions 之后（校验 expr 命中 expressions 键集合）
    if (!parse_cards(&ctx, root)) goto struct_fail;

    // 结构解析完成：cJSON 树此后不再被引用（所有字符串已由 dup_str 复制进 rig 结构），
    // 立即归还整棵树——约 0.6MiB / 9000+ 节点常驻纯属白占，且上万小块会挤掉后续素材
    // 压缩流所需的连续块。释放时机选在「结构已出、像素压缩流装载之前」，压低接管峰值。
    // 置 NULL 后失败路径的 rig_theme_free 不会再释放，避免重复释放与悬挂引用（AC-85）。
    rig_json_delete(t->json);
    t->json = NULL;

    // 素材集合一致性：每个素材都必须被某个部件引用（反向查重由解析期的 name 比对保证）
    if (t->image_count > 0) {
        int* used = (int*)rig_alloc(sizeof(int) * t->image_count);
        if (!used) { rig_theme_free(t); set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM)); return RIG_ERR_NOMEM; }
        memset(used, 0, sizeof(int) * t->image_count);
        for (int pi = 0; pi < t->part_count; ++pi) {
            const RigPartDef* p = &t->parts[pi];
            if (p->image_index >= 0) used[p->image_index] = 1;
            for (int fi = 0; fi < p->frame_count; ++fi)
                if (p->frames[fi].image >= 0) used[p->frames[fi].image] = 1;
        }
        int unused = 0;
        for (int i = 0; i < t->image_count; ++i) if (!used[i]) ++unused;
        rig_free(used);
        if (unused) {
            rig_theme_free(t);
            set_err(errbuf, errbufsz, "%s（%d 个素材未被主题引用）",
                    rig_err_str(RIG_ERR_IMAGE), unused);
            return RIG_ERR_IMAGE;
        }
    }

    if (!out) {
        rig_theme_free(t);
        return RIG_OK;
    }
    if (raw != NULL) {
        // 内存模式：整包由 pack_buf 持有（take_ownership 直接接管，否则拷贝），
        // 像素不落在 pack_buf 内，改由下方逐素材独立缓冲装载（AC-70）。
        if (take_ownership) {
            t->pack_buf = raw;
        } else {
            t->pack_buf = (uint8_t*)rig_alloc(size);
            if (!t->pack_buf) {
                rig_theme_free(t);
                set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM));
                return RIG_ERR_NOMEM;
            }
            memcpy(t->pack_buf, raw, size);
        }
        t->pack_size = size;
    } else {
        // 流模式：包不必整体驻留，仅记录大小。
        t->pack_size = size;
    }

    // 像素装载（20261102_dh-lazy-pixel / AC-83 懒展开）：装载期**只保留压缩字节流常驻**，
    // 不再逐素材 inflate 展开回 RGBA8888——106 素材展开总量 ≈4.87MB 叠加画布后接管峰值超
    // 8MB PSRAM 余量（AC-70 预言的「总量不足」，2026-11-02 实测命中）。像素改由渲染合成经
    // rig_image_pixels 按需 inflate、按预算 LRU 缓存/淘汰；复用同一 inflate_to_rgba8888，
    // 展开结果逐字节等价整量展开（AC-84 / 跨端 golden 不退化）。压缩流常驻仅 ≈包体积量级。
    if (t->image_count > 0) {
        t->pix_bufs   = (uint8_t**)rig_alloc(sizeof(uint8_t*) * t->image_count);
        t->comp_bufs  = (uint8_t**)rig_alloc(sizeof(uint8_t*) * t->image_count);
        t->comp_sizes = (uint32_t*)rig_alloc(sizeof(uint32_t) * t->image_count);
        t->pix_stamp  = (uint32_t*)rig_alloc(sizeof(uint32_t) * t->image_count);
        if (!t->pix_bufs || !t->comp_bufs || !t->comp_sizes || !t->pix_stamp) {
            rig_theme_free(t);
            set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_NOMEM));
            return RIG_ERR_NOMEM;
        }
        memset(t->pix_bufs, 0, sizeof(uint8_t*) * t->image_count);
        memset(t->comp_bufs, 0, sizeof(uint8_t*) * t->image_count);
        memset(t->pix_stamp, 0, sizeof(uint32_t) * t->image_count);
        t->pix_buf_count = t->image_count;
        t->pix_cached_bytes = 0;
        t->pix_clock = 0;
        if (t->pix_cache_budget == 0) t->pix_cache_budget = RIG_PIX_CACHE_BUDGET_DEFAULT;
        // 内存模式：压缩流已随整包常驻 pack_buf，comp_bufs 直接指向其内、不复制；
        // 流式模式：逐素材把压缩流读进独立常驻缓冲（单次申请 ≤ 单素材压缩字节数）。
        t->comp_borrowed = (raw != NULL);
        uint8_t e32b[ENTRY_SIZE];
        // 第一遍：读各素材的压缩流尺寸与偏移。
        uint32_t* data_offs = (uint32_t*)rig_alloc(sizeof(uint32_t) * t->image_count);
        if (!data_offs) {
            set_err(errbuf, errbufsz, "%s（压缩流偏移表分配失败）", rig_err_str(RIG_ERR_NOMEM));
            rig_theme_free(t);
            return RIG_ERR_NOMEM;
        }
        for (int i = 0; i < t->image_count; ++i) {
            if (!src_read(src, entry_off + (uint32_t)i * ENTRY_SIZE, e32b, sizeof(e32b))) {
                rig_free(data_offs);
                set_err(errbuf, errbufsz, "%s（像素定位读取失败）", rig_err_str(RIG_ERR_TRUNCATED));
                rig_theme_free(t);
                return RIG_ERR_TRUNCATED;
            }
            data_offs[i] = rd_u32(e32b + 8);
            t->comp_sizes[i] = rd_u32(e32b + 12);
        }
        if (!t->comp_borrowed) {
            // 流式模式：逐素材单独常驻压缩流。为避免「先分配众多小素材把最大连续孔打碎、随后大素材
            // 无连续块可放」（原 "压缩流常驻失败" NO_MEM），按压缩流尺寸降序分配——大素材优先拿最大
            // 连续孔，小素材随后落入余下碎片即可，既保留原语义又消除碎片化导致的装载失败。
            typedef struct { int idx; uint32_t dsize; } compent_t;
            compent_t* ents = (compent_t*)rig_alloc(sizeof(compent_t) * t->image_count);
            if (!ents) {
                rig_free(data_offs);
                set_err(errbuf, errbufsz, "%s（压缩流排序表分配失败）", rig_err_str(RIG_ERR_NOMEM));
                rig_theme_free(t);
                return RIG_ERR_NOMEM;
            }
            for (int i = 0; i < t->image_count; ++i) { ents[i].idx = i; ents[i].dsize = t->comp_sizes[i]; }
            // 简单选择降序（image_count 通常 < 256）
            for (int a = 0; a < t->image_count; ++a) {
                for (int b = a + 1; b < t->image_count; ++b) {
                    if (ents[b].dsize > ents[a].dsize) {
                        compent_t tmp = ents[a]; ents[a] = ents[b]; ents[b] = tmp;
                    }
                }
            }
            for (int k = 0; k < t->image_count; ++k) {
                const int i = ents[k].idx;
                const uint32_t dsize = ents[k].dsize;
                t->images[i].rgba = NULL;   // 懒展开：装载后不持有像素，首次取用时才 inflate
                uint8_t* comp = (uint8_t*)rig_alloc(dsize ? dsize : 1);
                if (!comp) {
                    rig_free(ents); rig_free(data_offs);
                    set_err(errbuf, errbufsz, "%s（素材「%s」压缩流常驻失败，需 %uB）",
                            rig_err_str(RIG_ERR_NOMEM), t->images[i].name, (unsigned)(dsize ? dsize : 1));
                    rig_theme_free(t);
                    return RIG_ERR_NOMEM;
                }
                if (!src_read(src, blob_off + data_offs[i], comp, dsize)) {
                    rig_free(ents); rig_free(data_offs);
                    set_err(errbuf, errbufsz, "%s（素材「%s」像素读取失败）",
                            rig_err_str(RIG_ERR_TRUNCATED), t->images[i].name);
                    rig_theme_free(t);
                    return RIG_ERR_TRUNCATED;
                }
                t->comp_bufs[i] = comp;   // 常驻，由 rig_theme_free 逐块释放
            }
            rig_free(ents);
        } else {
            // 内存模式：压缩流借住整包 pack_buf，comp_bufs 指向其内、不复制。
            for (int i = 0; i < t->image_count; ++i) {
                t->images[i].rgba = NULL;
                t->comp_bufs[i] = t->pack_buf + blob_off + data_offs[i];
            }
        }
        rig_free(data_offs);
    }
    *out = t;
    return RIG_OK;

struct_fail:
    if (errbuf && errbufsz && *errbuf == '\0')
        set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_STRUCT));
    rig_theme_free(t);
    return RIG_ERR_STRUCT;
}

// 内存模式：段访问直接命中常驻缓冲，与 20261026 之前的行为完全一致。
static RigSrc src_from_mem(uint8_t* base) {
    RigSrc s;
    s.raw = base;
    s.reader = NULL;
    s.ctx = NULL;
    return s;
}

RigErr rig_pack_load(const uint8_t* buf, size_t size, RigTheme** out,
                     char* errbuf, size_t errbufsz) {
    if (!buf) { set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_ARG)); return RIG_ERR_ARG; }
    return rig_pack_load_owned((uint8_t*)buf, size, false, out, errbuf, errbufsz);
}

RigErr rig_pack_load_owned(uint8_t* buf, size_t size, bool take_ownership, RigTheme** out,
                           char* errbuf, size_t errbufsz) {
    if (!out) {
        set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_ARG));
        return RIG_ERR_ARG;
    }
    if (!buf) {
        set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_ARG));
        return RIG_ERR_ARG;
    }
    const RigSrc s = src_from_mem(buf);
    return parse_check(&s, size, take_ownership, out, errbuf, errbufsz);
}

RigErr rig_pack_check(const uint8_t* buf, size_t size, char* errbuf, size_t errbufsz) {
    if (!buf) { set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_ARG)); return RIG_ERR_ARG; }
    const RigSrc s = src_from_mem((uint8_t*)buf);
    return parse_check(&s, size, false, NULL, errbuf, errbufsz);
}

RigErr rig_pack_load_streamed(rig_read_fn reader, void* ctx, size_t size,
                              RigTheme** out, char* errbuf, size_t errbufsz) {
    if (!out || !reader) {
        set_err(errbuf, errbufsz, "%s", rig_err_str(RIG_ERR_ARG));
        return RIG_ERR_ARG;
    }
    // 流模式：raw = NULL ⇒ 所有段访问经 reader 现读，像素按素材条目分散持有（AC-70）。
    RigSrc s;
    s.raw = NULL;
    s.reader = reader;
    s.ctx = ctx;
    return parse_check(&s, size, false, out, errbuf, errbufsz);
}

// ── 像素按需展开（20261102_dh-lazy-pixel / AC-83~84）─────────────────────────
// 淘汰一枚最旧（stamp 最小）的已展开缓冲，except_idx 不淘汰（避免自噬本素材）。
static void rig_pix_evict_oldest(RigTheme* t, int except_idx) {
    int victim = -1;
    uint32_t oldest = 0xFFFFFFFFu;
    for (int i = 0; i < t->image_count; ++i) {
        if (i == except_idx) continue;
        if (t->pix_bufs && t->pix_bufs[i]) {
            if (victim < 0 || t->pix_stamp[i] < oldest) { oldest = t->pix_stamp[i]; victim = i; }
        }
    }
    if (victim < 0) return;   // 无可淘汰
    const size_t sz = (size_t)t->images[victim].w * t->images[victim].h * 4;
    rig_free(t->pix_bufs[victim]);
    t->pix_bufs[victim] = NULL;
    t->images[victim].rgba = NULL;
    t->pix_cached_bytes = (t->pix_cached_bytes >= sz) ? t->pix_cached_bytes - sz : 0;
}

// 展开失败限频日志（每 60 次一条）：失败会直接造成该部件本帧缺席（上层两阶段取像会整帧
// 放弃），此前完全静默——2026-11-03「连续切表情后底图整块变黑」复盘的可观测性缺口。
static void rig_pix_log_fail(const char* why, int idx, size_t need,
                             size_t cached, size_t budget) {
    static unsigned s_fail_count = 0;
    if ((s_fail_count++ % 60u) != 0u) return;
    printf("[rig] 像素展开失败(%s)：img=%d need=%zuB cached=%zuB budget=%zuB\n",
           why, idx, need, cached, budget);
}

const uint8_t* rig_image_pixels(RigTheme* t, int idx) {
    if (!t || idx < 0 || idx >= t->image_count) return NULL;
    if (t->pix_bufs && t->pix_bufs[idx]) {           // 已展开：刷新 LRU 直接返回
        t->pix_stamp[idx] = ++t->pix_clock;
        return t->pix_bufs[idx];
    }
    RigImageDef* im = &t->images[idx];
    const size_t need = (size_t)im->w * im->h * 4;
    if (need == 0) return NULL;
    const uint8_t* comp = (t->comp_bufs && t->comp_bufs[idx]) ? t->comp_bufs[idx] : NULL;
    const uint32_t csize = t->comp_sizes ? t->comp_sizes[idx] : 0;
    if (!comp || csize == 0) {                       // 无压缩数据（不应发生：装载已保证常驻）
        rig_pix_log_fail("无压缩数据", idx, need, t->pix_cached_bytes, t->pix_cache_budget);
        return NULL;
    }
    if (t->pix_cache_budget == 0) t->pix_cache_budget = RIG_PIX_CACHE_BUDGET_DEFAULT;
    // 先按预算淘汰至可容纳；再分配失败则兜底「淘汰其余全部 → 重试」，保证只要单素材
    // 本身放得下就能展开（预算估偏不会导致渲染崩，仅退化为重展开开销）。
    while (t->pix_cached_bytes + need > t->pix_cache_budget) {
        const size_t before = t->pix_cached_bytes;
        rig_pix_evict_oldest(t, idx);
        if (t->pix_cached_bytes == before) break;    // 无可淘汰
    }
    uint8_t* rgba = (uint8_t*)rig_alloc(need);
    if (!rgba) {
        for (;;) {
            const size_t before = t->pix_cached_bytes;
            rig_pix_evict_oldest(t, idx);
            if (t->pix_cached_bytes == before) break;
        }
        rgba = (uint8_t*)rig_alloc(need);
        if (!rgba) {                                  // 连单素材都放不下 → 如实失败
            rig_pix_log_fail("分配失败(已淘汰全部)", idx, need,
                             t->pix_cached_bytes, t->pix_cache_budget);
            return NULL;
        }
    }
    if (inflate_to_rgba8888(comp, csize, rgba, (uint32_t)need) != 0) {
        rig_free(rgba);
        rig_pix_log_fail("inflate 失败", idx, need, t->pix_cached_bytes, t->pix_cache_budget);
        return NULL;
    }
    t->pix_bufs[idx] = rgba;
    im->rgba = rgba;
    t->pix_cached_bytes += need;
    t->pix_stamp[idx] = ++t->pix_clock;
    return rgba;
}

void rig_theme_set_pixel_cache_budget(RigTheme* t, size_t budget_bytes) {
    if (t) t->pix_cache_budget = budget_bytes;
}

void rig_theme_evict_pixel_cache(RigTheme* t) {
    if (!t || !t->pix_bufs) return;
    for (int i = 0; i < t->pix_buf_count; ++i) {
        if (t->pix_bufs[i]) {
            rig_free(t->pix_bufs[i]);
            t->pix_bufs[i] = NULL;
        }
        if (t->images) t->images[i].rgba = NULL;   // 与 LRU 淘汰同模式：同步置 NULL 防悬垂
    }
    t->pix_cached_bytes = 0;
}

bool rig_theme_materialize_all(RigTheme* t) {
    if (!t) return false;
    // 全量展开不淘汰（仅测试/开发机）：临时置预算为极大值，逐素材走同一访问器 inflate。
    const size_t saved = t->pix_cache_budget;
    t->pix_cache_budget = (size_t)-1;
    bool ok = true;
    for (int i = 0; i < t->image_count; ++i) {
        if (!rig_image_pixels(t, i)) ok = false;
    }
    t->pix_cache_budget = saved;
    return ok;
}
