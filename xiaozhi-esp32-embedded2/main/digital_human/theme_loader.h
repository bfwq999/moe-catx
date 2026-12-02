// theme_loader.h — 数字人主题资源包加载（V20：XZRG v2 单文件资源包）。
//
// V20 起资源形态由「多个预计算精灵 → 二次打包容器」改为「图片部件 + 主题描述 → 单文件
// 资源包」（specs/digital-human design §18.3）。本模块只做三件事：读文件 → 交给 rig 解析
// → 持有主题容器。素材像素由解析器逐素材单独分配（RGB565+A8 紧凑 3B/px），本模块不再
// 持有整包缓冲。
//
// 双槽路径、校验口径、热替换语义（REQ-12~17）全部沿用，仅换包格式。

#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 已加载的主题容器（不透明；结构与生命周期由 rig 层定义，见 rig/rig_types.h）。 */
typedef struct RigTheme RigTheme;

/**
 * 从 littlefs 文件加载资源包（典型路径 "/assets/xiaozhi/<slot>/emote.bin"，design §15.3）。
 * 缓冲在 PSRAM 优先申请、片内兜底，并由本模块持有（零拷贝引用的生命周期）。
 * 重复调用会先卸载上一个主题。
 */
esp_err_t theme_load_file(const char *path);

/** 只校验资源包是否可完整加载，不挂载、不动当前主题（下载管线翻槽前整包校验）。 */
bool theme_verify(const uint8_t *base, size_t size);

/** 从内存缓冲解析并挂载（缓冲须在主题使用期间保持有效，或由调用方接管）。 */
esp_err_t theme_load_from(const uint8_t *base, size_t size);

/** 当前已加载主题的 theme_id（未加载返回 NULL）。 */
const char *theme_loaded_id(void);

/** 当前主题容器（未加载返回 NULL）；只读，生命周期到下次加载/卸载为止。 */
const RigTheme *theme_current(void);

/** 卸载当前主题并释放包缓冲（热替换失败回挂前用）。 */
void theme_unload(void);

/** 上一次加载/校验失败的原因（便于日志定位：版本/校验/引用/内存哪一类）。 */
const char *theme_last_error(void);

#ifdef __cplusplus
}
#endif
