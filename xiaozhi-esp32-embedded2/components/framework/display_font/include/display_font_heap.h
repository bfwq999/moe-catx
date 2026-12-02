#pragma once
/* display_font_heap.h — 字体缓冲堆预检（host 可单测，2026-10-14 补充测试点）。
 *
 * 背景（重启循环事故）：无 PSRAM 降级启动时，CJK 字体缓冲（约 1MB）std::vector::resize
 * 超出片内堆余量 → operator new 失败 → 抛异常 → 固件 -fno-exceptions 的
 * __wrap___cxa_allocate_exception stub 直接 abort → 启动重启循环、一级状态永远
 * 到不了 running。修复：加载前预检，不足即降级跳过（调用处契约：失败仅告警不阻断）。
 *
 * 本头零依赖（仅 <cstddef>），host 测试可直接编译覆盖。 */

#include <cstddef>

/* 字体映像能否装入堆：file_size 为文件字节数（ftell 结果），free_bytes 为堆可用量。
 * file_size <= 0（空文件/获取失败）同样判否，与加载函数既有拒绝口径一致。 */
inline bool display_font_fits_heap(long file_size, size_t free_bytes) {
    if (file_size <= 0) {
        return false;
    }
    return static_cast<size_t>(file_size) <= free_bytes;
}
