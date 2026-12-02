// rig_types.h — 通用部件树引擎的运行时数据结构（specs/digital-human design §18.4）。
//
// 全部语义见對應的主题描述（theme.json，rig/v3）：本文件只定义承载结构的类型，
// **不得**出现任何角色、器官、部件名或换算魔数（REQ-22.1 / AC-49）。
//
// 本文件不含 ESP 头，可被 host 单元测试直接 include。

#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ─────────────────────────── 参数 ───────────────────────────
typedef struct {
    char* name;        // 参数名（指向 theme JSON 字符串，随 theme 释放）
    double min, max, neutral;
    char* group;       // 可为 NULL（用于 group_offset_ms 延迟）
    bool discrete;     // 离散参数：不补间，到时直接取值
} RigParamDef;

typedef enum { RIG_OP_MUL, RIG_OP_MIN, RIG_OP_MAX, RIG_OP_ADD } RigDerivedOp;

typedef struct {
    char* name;
    RigDerivedOp op;
    int of_count;
    int* of_index;     // 参数下标（含派生参数自身之后的下标也允许，按 declares 顺序）
    bool* of_invert;   // 1 - 该参数
} RigDerivedDef;

// ─────────────────────────── 部件 ───────────────────────────
typedef enum { RIG_PART_GROUP, RIG_PART_IMAGE, RIG_PART_FRAMES, RIG_PART_MASK } RigPartKind;

typedef struct {
    char* name;        // 帧名
    int image;         // 图片下标，-1 = 无图（帧名存在但不显示）
    double place[4];   // 逻辑坐标 [x, y, w, h]
} RigFrameDef;

/** 遮罩形状：按列给出上沿 / 下沿（逻辑 y）。 */
typedef struct {
    char* name;
    float* top;
    float* bot;
} RigMaskShape;

typedef struct {
    char* id;
    RigPartKind kind;
    int parent;            // 父部件下标，-1 = 无
    char* image;           // image 部件：图片路径（原样保留，加载后换算到 image_index）
    int image_index;       // 解析后的图片下标，-1 = 无
    RigFrameDef* frames;   // frames 部件
    int frame_count;
    char* frame_default;   // 默认帧名（可为 NULL）
    int frame_default_index;
    double fade_ms;
    double place[4];
    double pivot[2];       // 未声明时取 place 中心（解析时填）
    bool has_pivot;
    double z;
    double alpha;
    int clip;              // 遮罩部件下标，-1 = 无
    int follow_mask;       // 逐列跟随的遮罩部件下标，-1 = 无
    int follow_edge;       // 0 = top，1 = bot
    bool locked;
    // 遮罩专用
    struct { double x0, step; int n; } columns;
    RigMaskShape* shapes;
    int shape_count;
    int base_shape;
    double feather;
} RigPartDef;

// ─────────────────────────── 绑定 ───────────────────────────
typedef enum {
    RIG_PROP_TX, RIG_PROP_TY, RIG_PROP_ROT, RIG_PROP_SX, RIG_PROP_SY,
    RIG_PROP_ALPHA, RIG_PROP_FRAME, RIG_PROP_SHAPE
} RigProp;

/** 绑定曲线上的一个点：y 为数值，或 name_index >= 0 表示取该帧（仅 frame 绑定）。 */
typedef struct {
    double x;
    double y;
    int name_index;
} RigCurvePoint;

typedef struct {
    int param;             // 参数下标（可为派生参数）
    RigProp prop;
    int* targets;          // 部件下标数组
    int target_count;
    bool has_curve;
    RigCurvePoint* curve;
    int curve_count;
    double scale;
    bool has_scale;
    int* map;              // frame 查表：帧下标，-1 = 不显示
    int map_count;
    int key_shape;         // shape：目标形状下标，-1 = 无
} RigBindingDef;

// ─────────────────────────── 表情 / 动作 / 驱动器 / 指令 ───────────────────────────
typedef struct {
    char* name;            // 档位名
    double* params;        // 长度 = param_count（未声明处填 neutral）
} RigExprLevel;

/** group_offset_ms 的一项：按参数所属 group 施加延迟。 */
typedef struct {
    char* group;
    double ms;
} RigGroupOffset;

/** 表情期间对某个驱动器的改写：disable = 停用；否则按 override 索引到改写后的配置。 */
typedef struct {
    char* id;
    int override_index;
    bool disable;
} RigBehaviorOverride;

typedef struct {
    char* name;
    RigExprLevel* levels;
    int level_count;
    double in_ms, hold_ms, out_ms;
    bool has_in, has_hold, has_out;
    RigGroupOffset* group_offsets;
    int group_offset_count;
    double group_offset_default;
    RigBehaviorOverride* behavior_overrides;
    int behavior_override_count;
    char** motions;        // 动作名
    int motion_count;
} RigExpressionDef;

/** 表情卡（20261116_standard-emotion-set / AC-105）：主题声明的「符号 → 形象」别名条目。
 *  卡与形象多对一：expr 指向 expressions 的 key（装载期校验必须命中，否则整包判非法）；
 *  symbol 主题内唯一；name 为语义名（别名查询键，rig_theme_find_card）；desc 描述透传；
 *  standard 为服务端侧标准表情标注，设备端**不校验**（不透明字符串，可缺省空串）。
 *  字段用定长内嵌数组：整个 cards 表一次分配、随 rig_theme_free 一次释放（不产生逐字段
 *  小分配，对齐 comp_heap 的防碎片口径）；超长字段即拒包、不静默截断。容量按现有主题
 *  实测上限（symbol≤4B / name≤9B / desc≤33B / expr≤11B / standard≤8B）留足余量。 */
#define RIG_CARD_SYMBOL_MAX    48
#define RIG_CARD_NAME_MAX      64
#define RIG_CARD_DESC_MAX      192
#define RIG_CARD_EXPR_MAX      64
#define RIG_CARD_STANDARD_MAX  32

typedef struct {
    char symbol[RIG_CARD_SYMBOL_MAX];      // 表情符号（LLM 菜单符号）
    char name[RIG_CARD_NAME_MAX];          // 语义名（卡名，别名查询键）
    char desc[RIG_CARD_DESC_MAX];          // 描述（透传展示用）
    char expr[RIG_CARD_EXPR_MAX];          // 指向 expressions 的形象名
    char standard[RIG_CARD_STANDARD_MAX];  // 标准表情标注（不透明，可空串）
} RigCardDef;

/** 关键帧的一项 [时间 ms, 值]。 */
typedef struct {
    double t;
    double v;
} RigKey;

typedef struct {
    int param;             // 参数下标
    RigKey* keys;
    int key_count;
} RigMotionTrack;

typedef struct {
    char* name;
    bool loop;
    RigMotionTrack* tracks;
    int track_count;
} RigMotionDef;

typedef enum { RIG_BEHAVIOR_PULSE, RIG_BEHAVIOR_SEQUENCE, RIG_BEHAVIOR_AUDIO } RigBehaviorType;

/** 音频能量分档的一项：满足能量条件时把参数设为 band_values[value_index]。 */
typedef struct {
    bool has_ge;
    double ge;
    bool has_lt;
    double lt;
    double hyst_lo, hyst_hi;
    bool has_hyst;
    int value_index;
} RigBand;

typedef struct {
    char* id;
    RigBehaviorType type;
    int param;
    bool enabled;
    double interval_lo, interval_hi;   // pulse / sequence
    double dur_ms, rise;               // pulse
    double* sequence;                  // sequence
    int sequence_count;
    double hold_lo, hold_hi;           // sequence
    double* idle_values;               // sequence：视为静音的取值集合
    int idle_value_count;
    double idle_hold_ms;
    bool has_idle_hold;
    double duration_ms;                // 非 pulse：会话时长
    double min_switch_ms;              // audio
    double attack_ms, release_ms;      // audio 包络
    double rms_min, rms_max;            // audio：连续开合映射的 RMS 区间
    RigBand* bands;                    // audio（兼容回退）
    int band_count;
    double* band_values;               // audio：各 band 对应的参数值
} RigBehaviorDef;

typedef struct {
    char* name;            // 指令名（设备事件名）
    int expression;        // -1 = 无
    int level;             // -1 = 无（取最后一档）
    int behavior;          // -1 = 无
    int behavior_action;   // 0 = 启动，1 = 停止
    int motion;            // -1 = 无
} RigCommandDef;

// ─────────────────────────── 图片 / 主题 ───────────────────────────
typedef struct {
    char* name;            // 主题描述里引用的路径
    uint16_t w, h;
    const uint8_t* rgba;   // 指向包缓冲内部（零拷贝），RGBA8888 行优先
    size_t size;
} RigImageDef;

typedef struct RigTheme {
    // meta
    double logic_w, logic_h;
    char* theme_id;

    int param_count;       RigParamDef* params;
    int derived_count;     RigDerivedDef* derived;
    int part_count;        RigPartDef* parts;
    int binding_count;     RigBindingDef* bindings;
    int expr_count;        RigExpressionDef* exprs;
    int card_count;        RigCardDef* cards;     // 表情卡（AC-105）：卡名即形象别名；无卡主题为 0/NULL
    int motion_count;      RigMotionDef* motions;
    int behavior_count;    RigBehaviorDef* behaviors;
    int command_count;     RigCommandDef* commands;
    int image_count;       RigImageDef* images;

    // 拥有包缓冲与 JSON 树；卸载时一并释放
    uint8_t* pack_buf;
    size_t pack_size;
    // 分段流式装载（20261026 / AC-70）+ 像素按需展开（20261102_dh-lazy-pixel / AC-83）：
    // 装载期每素材**只保留压缩字节流**常驻（不展开），渲染合成经 rig_image_pixels
    // 按需 inflate 回 RGBA8888、写入 pix_bufs[i]（**已展开缓存**，装载后全 NULL）。
    //   - comp_bufs[i]：流式模式指向「压缩流合并缓冲 comp_heap」内的切片（comp_borrowed=false、
    //     comp_heap!=NULL，由 comp_heap 一次性释放）；内存模式指针落在 pack_buf 内
    //     （comp_borrowed=true，随 pack_buf 释放、不单独 free）。
    //   - comp_heap_chunks_：流式模式把所有素材压缩流合并进的「分块缓冲」数组（消除 106 个分散
    //     小分配的 PSRAM 碎片化；又比「单一 1MB 连续块」更抗碎片——8MB PSRAM 在时钟皮肤 + 多任务
    //     残留下常无 1MB 连续孔，切成 256KB 块后每块都能落入最大连续孔）。comp_bufs[i] 切片落其内；
    //     内存模式 comp_borrowed=true、comp_heap_chunks_==NULL，指针落在 pack_buf 内随其释放。
    //   - comp_sizes[i]：该素材压缩字节数。
    uint8_t** comp_bufs;
    uint32_t* comp_sizes;
    bool comp_borrowed;      // true=指针落在 pack_buf 内、不单独 free
    // pix_bufs[i]：懒展开后的 RGBA8888 展开缓冲（未展开为 NULL）。pix_buf_count==image_count。
    uint8_t** pix_bufs;
    int pix_buf_count;
    // 已展开缓存的字节预算与 LRU 记账（20261102_dh-lazy-pixel / AC-84）。
    size_t pix_cached_bytes;   // 当前常驻展开缓冲累计字节
    size_t pix_cache_budget;   // 展开缓存字节预算（超则按 LRU 淘汰）
    uint32_t* pix_stamp;       // 每素材最近取用的时钟（LRU 序）；长度 = image_count
    uint32_t pix_clock;        // 单调递增取用时钟
    void* json;            // cJSON*（避免本头文件依赖 cJSON）
} RigTheme;

/** 内存钩子：固件侧换成 PSRAM 优先分配器；host 测试用默认 libc。 */
void rig_mem_set(void* (*alloc)(size_t), void (*free_fn)(void*));
void* rig_alloc(size_t n);
void rig_free(void* p);

/** 释放主题容器（不含 pack_buf 之外的外部资源；调用前须先释放 JSON 树）。 */
void rig_theme_free(RigTheme* t);

// ── 像素按需展开（20261102_dh-lazy-pixel / AC-83~84）──
// 默认展开缓存字节预算（覆盖典型工作集：底图 + 眼/嘴/眉若干部件）；固件侧可按实测
// 空闲 PSRAM 经 rig_theme_set_pixel_cache_budget 调整。展开只碰 RAM（压缩流已常驻）、
// 不读 flash，故渲染任务（PSRAM 栈）上安全。
#define RIG_PIX_CACHE_BUDGET_DEFAULT (2u * 1024u * 1024u)

/** 取素材 idx 的 RGBA8888 像素：已缓存直接返回并刷新 LRU；否则从常驻压缩流 inflate 展开、
 *  写入 images[idx].rgba 并计入缓存；超预算按 LRU 淘汰最旧；分配失败兜底「淘汰其余全部→重试」。
 *  失败（无压缩数据 / inflate 失败 / 单素材都放不下）返回 NULL。 */
const uint8_t* rig_image_pixels(RigTheme* t, int idx);

/** 调整展开缓存字节预算（仅影响后续淘汰阈值，不立即回收）。 */
void rig_theme_set_pixel_cache_budget(RigTheme* t, size_t budget_bytes);

/** 释放全部已展开像素缓存（20261110_dh-resident-load / AC-99）：所有 `pix_bufs[i]`
 *  置回 NULL、`images[i].rgba` 同步置 NULL（与 LRU 淘汰同模式，防悬垂）、展开缓存
 *  记账归 0；**压缩流与结构保留**（长驻形态下交还只清易变部分，下次取用重展开、
 *  结果逐字节等价）。纯内存动作，PSRAM 栈任务可安全调用；空主题 / 重复调用安全。 */
void rig_theme_evict_pixel_cache(RigTheme* t);

/** 测试/开发机入口：把所有素材立即展开并常驻（等价旧「装载期全量展开」）。固件装载路径
 *  不调用本函数。返回是否全部展开成功。 */
bool rig_theme_materialize_all(RigTheme* t);

/** 按名字查参数下标（含派生参数派生段），未找到返回 -1。 */
int rig_theme_find_param(const RigTheme* t, const char* name);
int rig_theme_find_part(const RigTheme* t, const char* id);
int rig_theme_find_expression(const RigTheme* t, const char* name);
/** 按卡名（name）查表情卡下标（AC-111 别名原语：卡名 → 形象名经 cards[idx].expr）；
 *  无卡主题 / 未命中 / 空参返回 -1。 */
int rig_theme_find_card(const RigTheme* t, const char* name);
int rig_theme_find_behavior(const RigTheme* t, const char* id);
int rig_theme_find_motion(const RigTheme* t, const char* name);
int rig_theme_find_image(const RigTheme* t, const char* name);
int rig_theme_find_frame(const RigPartDef* p, const char* name);

/** 释放主题描述 cJSON 树：与 rig_pack.c 的解析 hooks 成对（同一分配器配对释放）。
 *  供装载路径在结构解析完成后立即归还整棵树；调用方须随后把 RigTheme::json 置 NULL，
 *  由 rig_theme_free 的判空保证不重复释放。传入 NULL 是安全的 no-op（AC-85）。 */
void rig_json_delete(void* json_root);

#ifdef __cplusplus
}
#endif
