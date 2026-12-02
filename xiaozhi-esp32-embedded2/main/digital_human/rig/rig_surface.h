// rig_surface.h — 渲染画布抽象（specs/digital-human design §18.4 / H1）。
//
// 合成器只认这块画布，不认任何显示驱动：QEMU 可把帧缓冲 / 离屏 stage 包成 RigSurface，
// host 测试可以把一块 malloc 的内存包成 RigSurface。渲染由此脱离板级与 RTOS 依赖，
// 像素级验收得以在 host 直跑（IPSW? 不，是直接在 PC 上跑）。
//
// 本文件不含任何 ESP 头，可被 host 单元测试直接 include。

#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 画布像素格式。新增格式时须同步实现 rig_render 的像素写路径。 */
typedef enum {
    RIG_FMT_RGB565_LE = 0,   // 小端 RGB565（与设备端离屏合成画布一致）
} RigPixelFormat;

/** 一块可写的目标画布。pixels 指向首像素，每行 stride_bytes 字节（可为负？不支持）。 */
typedef struct {
    void* pixels;            // 可写；调用方保证生命周期覆盖渲染过程
    int width;               // 像素宽
    int height;              // 像素高
    int stride_bytes;        // 一行字节数（>= width * 每像素字节）
    RigPixelFormat format;
} RigSurface;

/** 取每个像素的字节数；未知格式返回 0（调用方须视为非法）。 */
static inline int rig_surface_bpp(const RigSurface* s) {
    switch (s->format) {
        case RIG_FMT_RGB565_LE: return 2;
        default: return 0;
    }
}

/** 把 8 位 RGB 分量打包为画布的单像素值（仅支持已知格式）。 */
static inline uint32_t rig_pack_pixel(const RigSurface* s, uint8_t r, uint8_t g, uint8_t b) {
    switch (s->format) {
        case RIG_FMT_RGB565_LE:
            return ((uint32_t)(r >> 3) << 11) | ((uint32_t)(g >> 2) << 5) | (uint32_t)(b >> 3);
        default: return 0;
    }
}

/** 解画布像素为 RGB888（用于回读混合，如 alpha 合成）。 */
static inline void rig_unpack_pixel(const RigSurface* s, uint32_t v, uint8_t* r, uint8_t* g, uint8_t* b) {
    switch (s->format) {
        case RIG_FMT_RGB565_LE: {
            const uint16_t c = (uint16_t)v;
            *r = (uint8_t)(((c >> 11) & 0x1F) * 255 / 31);
            *g = (uint8_t)(((c >> 5) & 0x3F) * 255 / 63);
            *b = (uint8_t)((c & 0x1F) * 255 / 31);
            break;
        }
        default: *r = *g = *b = 0;
    }
}

#ifdef __cplusplus
}
#endif
