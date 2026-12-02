// rig_render.h — 部件树合成器（design §18.6）。
//
// 画布由调用方以 RigSurface 给出，因此不依赖任何显示驱动：QEMU 用离屏 stage，
// host 测试用一块 malloc 的内存 —— 像素级断言与真机渲染走同一份代码（H1）。
//
// 不含 ESP 头。

#pragma once
#include <stddef.h>

#include "rig_surface.h"
#include "rig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 遮罩离屏图层的矩形（逻辑坐标，1 像素 = 1 逻辑单位，与画布分辨率无关）。 */
typedef struct {
    int x0, y0, w, h;
    int stride;   // = w * 4
} RigMaskRect;

/** 遮罩离屏图层等中间缓冲，按主题形状一次性分配，避免每帧申请。 */
typedef struct RigScratch RigScratch;

RigScratch* rig_scratch_new(const RigTheme* t);
void rig_scratch_free(RigScratch* s);
size_t rig_scratch_bytes(const RigScratch* s);

/** 逻辑坐标矩形（开区间 [x0, x0+w) × [y0, y0+h)），用于增量脏矩形合成与脏区送显。 */
typedef struct {
    int x0, y0, w, h;
} RigClipRect;

/**
 * 合成一帧（整帧模式，保持既有契约）。
 * @param values 参数快照（长度 = param_count + derived_count），由 rig_rule_update 给出
 * @param clear  是否清空 888 累积缓冲再全画布合成（true=整帧重画；底图不铺满时须为 true）
 * @return 实际绘制的部件数（用于日志与验收）；**负值表示合成失败**（入参非法 / 累积缓冲分配失败）
 */
int rig_render(const RigTheme* t, RigScratch* scratch, const double* values,
               const RigSurface* dst, bool clear);

/**
 * 合成一帧（增量脏矩形模式，design §19.5 性能优化：说话嘴动 / 眨眼 / 切表情）。
 * 888 累积缓冲 acc 由 scratch **持久持有**（跨帧复用，省去每帧 alloc+memset 整幅）；
 * 只合成并量化 clip 矩形，dst 的 clip 外区域**保留上一帧内容**（由调用方保证 clip 外无变化）。
 * @param clip     增量矩形（逻辑坐标）；NULL 或 clear=true 时退化为整帧（clip=全画布）。
 * @param out_dirty 非 NULL 时回写本帧相对上一帧的变化包围盒（逻辑坐标；供外壳做脏区送显）；
 *                  clear / 首帧 / 无变化时分别为整画布 / 整画布 / 空矩形(w=h=0)；
 *                  **合成失败时也被显式置零**（调用方据此识别失败而非「无变化」）。
 * @return 实际绘制的部件数；**负值表示合成失败**（入参非法 / 累积缓冲分配失败）——
 *         调用方须据负值告警，不得当作「静止帧」静默跳过（否则画面永不更新且无告警）。
 */
int rig_render_clip(const RigTheme* t, RigScratch* scratch, const double* values,
                    const RigSurface* dst, const RigClipRect* clip, bool clear,
                    RigClipRect* out_dirty);

/** 引擎不支持的能力在加载后即被拒绝；这里仅供自检，正常主题恒返回 0。 */
int rig_render_unsupported_count(const RigTheme* t);

#ifdef __cplusplus
}
#endif
