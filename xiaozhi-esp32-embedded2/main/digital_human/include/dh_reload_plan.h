#pragma once
#include <stdbool.h>

/* 热替换编排的决策纯逻辑（V16，specs/digital-human REQ-17.2/17.4，design §16.8）。
 *
 * 把 DigitalHuman::ReloadTheme 编排中的**判定**抽为零 ESP 依赖纯函数（host 可单测），
 * IO 编排（停渲染/等 worker/theme_load_file/子模块重 init）留在
 * digital_human.cc。核心口径：
 *   - 新主题加载失败 → 必须回挂原主题（REQ-17.2：不得黑屏）；
 *   - 仅当「新主题失败且回挂也失败」才降级无渲染；
 *   - 恢复渲染时一律 ResetBase（用新中性底图重画，REQ-17.4）。
 *
 * 测试：test/digital_human/test_dh_reload_plan.cc（AC-30）。 */

/* worker 空闲等待上限（ms）：渲染停后 worker 阻塞在 notify take，仅需排空在途一帧；
 * 超时记 WARN 仍继续（最劣多画一帧旧 tile 后自愈，不崩）。 */
#define DH_RELOAD_WORKER_WAIT_MS 300

/* 主题加载是否失败需要回挂原主题。err_ok = (theme_load_file 返回 ESP_OK)。 */
static inline bool dh_reload_should_remount(bool err_ok) {
    return !err_ok;
}

/* 热替换结果决策。
 * new_load_ok   ：新主题加载是否成功；
 * remount_ok    ：new_load_ok=false 时回挂原主题是否成功（new_load_ok=true 时忽略）；
 * 返回 out_degraded  = true 表示数字人降级无渲染（双失败，REQ-17.2）；
 * 返回 out_reset_base = true 表示恢复渲染前需 ResetBase（REQ-17.4：新底图重画）。 */
static inline void dh_reload_after_load(bool new_load_ok, bool remount_ok,
                                        bool* out_degraded, bool* out_reset_base) {
    if (out_degraded != nullptr) {
        *out_degraded = (!new_load_ok && !remount_ok);
    }
    if (out_reset_base != nullptr) {
        // 任一主题就绪（新主题成功，或失败但回挂成功）→ 恢复渲染 + 重画底图；
        // 双失败（降级）→ 无渲染可重置。
        *out_reset_base = (new_load_ok || remount_ok);
    }
}
