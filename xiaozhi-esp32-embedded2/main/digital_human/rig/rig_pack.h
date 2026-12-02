// rig_pack.h — 单文件资源包（XZRG v3）解析（specs/digital-human design §18.3 / §18.4）。
//
// 布局（小端）：[HDR 64B][theme.json 原文][entries N*32B][name pool]
//              [blob: 每素材独立 zlib 流（紧凑 3B/px = RGB565 小端 2B + A8 1B）]
// 语义与工具侧 pack_rig.py 严格对应；任何一侧改动都必须同步另一侧。
//
// 本头不含 ESP 头，host 测试可直接 include（依赖 cJSON 解析主题描述）。

#pragma once
#include <stddef.h>
#include <stdint.h>

#include "rig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    RIG_OK = 0,
    RIG_ERR_ARG,            // 参数非法
    RIG_ERR_MAGIC,          // magic 不匹配（含旧 DHPK 包）
    RIG_ERR_VERSION,        // 版本不支持
    RIG_ERR_TRUNCATED,      // 文件被截断 / 段越界
    RIG_ERR_CRC,            // 内容校验不一致
    RIG_ERR_FORMAT,         // 不支持的像素格式或尺寸关系非法
    RIG_ERR_JSON,           // 主题描述无法解析
    RIG_ERR_STRUCT,         // 主题描述结构非法（缺字段 / 引用不存在 / 锁定违反）
    RIG_ERR_IMAGE,          // 素材集合与主题引用不一致
    RIG_ERR_NOMEM,
} RigErr;

const char* rig_err_str(RigErr e);

/**
 * 解析一个资源包。
 *
 * @param buf   包字节。内部会整包拷贝并长期持有（便于零拷贝引用其中的像素区），
 *              故入参缓冲可在返回后立即释放。
 * @param size  包字节数
 * @param out   成功时返回主题容器（须 rig_theme_free）
 * @param errbuf / errbufsz  失败原因（可写 truncation 安全）
 */
RigErr rig_pack_load(const uint8_t* buf, size_t size, RigTheme** out,
                     char* errbuf, size_t errbufsz);

/**
 * 同上，但可指定**接管**入参缓冲（take_ownership=true 时不再内部拷贝，
 * 由主题容器持有并在卸载时释放）。数 MB 的资源包在 PSRAM 上只能有一份，
 * 整包复制会直接翻倍（曾导致 PSRAM 申请失败），故提供该模式。
 */
RigErr rig_pack_load_owned(uint8_t* buf, size_t size, bool take_ownership, RigTheme** out,
                           char* errbuf, size_t errbufsz);

/** 校验而不构建（下载写入 / 翻槽前用）。 */
RigErr rig_pack_check(const uint8_t* buf, size_t size, char* errbuf, size_t errbufsz);

/**
 * 段读取器（20261026 / AC-70）：从包的 offset 处读 len 字节到 dst，返回实际读到的字节数
 * （小于 len 即视为截断/读失败，装载将以 RIG_ERR_TRUNCATED 终止）。
 */
typedef size_t (*rig_read_fn)(void* ctx, size_t offset, uint8_t* dst, size_t len);

/**
 * 分段流式装载（20261026 / AC-70）：与 rig_pack_load 语义等价，但**不要求整包驻留连续内存**——
 * 头部/描述/索引经同一 reader 按 offset 读取，像素数据则按素材条目**逐块单独分配**读入，
 * 故任何单次分配都不超过单个素材的字节数（w×h×4）。
 *
 * 这是 moe（8MiB PSRAM）上 5.06MiB 主题包加载失败的根治手段：失败源于拿不到单一连续
 * 5.06MiB 块（实测空闲 5.59MiB > 申请 5.06MiB，而最大连续块仅 4.75MiB），而非总量不足。
 */
RigErr rig_pack_load_streamed(rig_read_fn reader, void* ctx, size_t size,
                              RigTheme** out, char* errbuf, size_t errbufsz);

#ifdef __cplusplus
}
#endif
