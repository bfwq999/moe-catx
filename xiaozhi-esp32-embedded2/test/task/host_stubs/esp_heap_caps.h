// ESP heap_caps 桩（host 单测：容量充足，MALLOC_CAP_* 仅作常量占位）。
#pragma once
#include <cstdlib>
#include <cstddef>
#define MALLOC_CAP_INTERNAL (1u << 0)
#define MALLOC_CAP_8BIT (1u << 1)
#define MALLOC_CAP_SPIRAM (1u << 2)
static inline size_t heap_caps_get_free_size(uint32_t) { return static_cast<size_t>(-1); }
// 最大连续块：host 侧同样报「充足」，保证 Launch 走正常创建路径（不触发重试分支）。
static inline size_t heap_caps_get_largest_free_block(uint32_t) { return static_cast<size_t>(-1); }
// 预留池单测用：直接映射到 libc malloc/free（host 侧不模拟片内/PSRAM 差异）。
static inline void* heap_caps_malloc(size_t size, uint32_t) { return std::malloc(size); }
static inline void heap_caps_free(void* ptr) { std::free(ptr); }
