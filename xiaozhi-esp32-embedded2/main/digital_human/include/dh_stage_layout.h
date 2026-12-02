#pragma once
/* dh_stage_layout.h — 数字人画布在面板中的通用居中布局纯函数
 * （specs/digital-human V20.5 REQ-25.2 / design §19.3 / AC-61 / AC-62）。
 *
 * 数字人是板级无关业务功能：渲染画布固定为引擎逻辑尺寸（360×360 RGB565），
 * 落屏时只回答「画布放在面板哪个矩形」这一通用布局问题；面板的像素格式 /
 * 尺寸 / 送显实现全部由框架显示设备（DisplayDevice）与其板级实现承担。
 * 本模块零 ESP 依赖，host 可直接单测（与 dh_caps_alloc.h 同风格）。
 */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 计算逻辑画布（logic_w × logic_h）在物理面板（panel_w × panel_h）中的左上偏移：
 *   - 面板不小于画布：取居中偏移（奇数差向下取整，与既有 QEMU 面板上的视觉构图一致）；
 *   - 面板小于画布：置 0，写入越界由显示设备的 BlitStrip 边界裁剪收敛；
 *   - 非法输入（非正尺寸 / 输出参数为 NULL）：偏移置 0，不崩不写。
 * 输出参数均可为 NULL（跳过写入）。 */
static inline void dh_stage_rect(int panel_w, int panel_h,
                                  int logic_w, int logic_h,
                                  int* x, int* y) {
    int off_x = 0;
    int off_y = 0;
    if (panel_w > 0 && panel_h > 0 && logic_w > 0 && logic_h > 0) {
        if (panel_w >= logic_w) off_x = (panel_w - logic_w) / 2;
        if (panel_h >= logic_h) off_y = (panel_h - logic_h) / 2;
    }
    if (x != NULL) *x = off_x;
    if (y != NULL) *y = off_y;
}

#ifdef __cplusplus
}
#endif
