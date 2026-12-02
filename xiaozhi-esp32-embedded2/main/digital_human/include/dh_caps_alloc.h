#pragma once
/* dh_caps_alloc.h — 堆分配回退辅助（specs/digital-human AC-6 / 基线（内存安全））。
 *
 * 引擎大缓冲的统一分配策略（design §5 / §19.2）：
 *   - 计算中间量（含 V20.5 自持渲染画布 stage_）：**PSRAM 优先、失败 INTERNAL 兜底**
 *     （避免强塞片内挤占 WiFi/BT/audio）。
 *
 * 抽为纯函数（分配器可注入）以便 host 单元测试覆盖「PSRAM 失败 → INTERNAL 回退」路径
 * （T-UT6）：固件传 heap_caps_malloc，测试传 mock 分配器。
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 分配器函数指针类型（与 ESP-IDF heap_caps_malloc 签名一致）。 */
typedef void* (*dh_caps_alloc_fn)(size_t size, uint32_t caps);

/* 按 primary caps 申请 size 字节；失败时按 fallback caps 重试一次；
 * 两者都失败（或 alloc 为 NULL）返回 NULL。fallback == primary 时不重复尝试。 */
static inline void* dh_caps_alloc(dh_caps_alloc_fn alloc, size_t size,
                                  uint32_t primary, uint32_t fallback) {
    if (alloc == NULL) return NULL;
    void* p = alloc(size, primary);
    if (p != NULL) return p;
    if (fallback == primary) return NULL;
    return alloc(size, fallback);
}

#ifdef __cplusplus
}
#endif
