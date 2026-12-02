#pragma once
/* dh_expr_resolver.h — REPL 表情命令按当前主题动态解析（AC-111 / 20261116_standard-emotion-set）。
 *
 * 需求契约（DEC-6 / embedded2-api「REPL 表情命令解析」）：REPL 表情命令的**可解析集 =
 * 当前主题实际拥有的表情形象名 ∪ 卡名别名**（随主题变化，不依赖写死预设名集合）；
 * 既有大小写等价与中文别名/英文同义词机制沿用——别名先映射到规范名，**仍须命中当前主题**
 * （规范名不在当前主题 → 未命中）。未命中 → 回执 DH_EXPR_MISS_REPLY 并保持当前表情不变
 * （不兜底切换、不崩溃）；旧 unknown→HAPPY 兜底删除。
 *
 * 解析顺序（dh_expr_resolve）：
 *   ① input 大小写不敏感直配当前主题形象名（沿 human_map_ascii_iequal 语义）；
 *   ② 卡名别名（rig_theme_find_card 命中 → 取 cards[idx].expr）；
 *   ③ 既有中文别名/英文同义词映射（human_command_map 的 kHumanMap 单一数据源）→
 *      规范名后再按 ①② 在当前主题内匹配；
 *   全部未中 → MISS。
 *
 * 与其它链路分离：on/off/待机/关闭/speak 系列、update、reload 命令字面由 human_command_map /
 * digital_human_repl 既有透传逻辑承担（AC-54 跨轮次稳定，不经本模块）；服务端下发链路
 * （PushServerEmotion）与本兜底口径互不影响。
 *
 * 纯逻辑模块：host 可编译、零 heap 分配（解析路径无任何分配调用）、零 IDF 依赖
 * （沿 dh_voice_gate / dh_load_gate 纯逻辑先例）；rig_types.h 无 ESP 头，可直 include。
 */

#include <stddef.h>

/* RigTheme 前置声明（沿 theme_loader.h 同款口径）：完整定义由 rig/rig_types.h 承载，
 * 实现侧（dh_expr_resolver.c 与调用方 digital_human.cc / host 测试）各自包含其完整头。
 * 本头文件因此保持零 rig include，firmware / host 两侧 include 路径均无新增要求。 */
typedef struct RigTheme RigTheme;

#ifdef __cplusplus
extern "C" {
#endif

/** 解析结果名缓冲建议容量：对齐 RIG_CARD_EXPR_MAX（卡 expr 字段装载期上限），
 *  主题形象名实际为短标识符，足够容纳；放不下的结果按 MISS 处理（不产出截断假名）。 */
#define DH_EXPR_NAME_MAX 64

/** AC-111 未命中回执文案（单一真源）：digital_human_repl.cc 与 host 测试均引用本常量，
 *  文案改动自动同步两侧、防漂移。 */
#define DH_EXPR_MISS_REPLY ">> 数字人：当前主题无此表情（保持当前表情不变）\n"

typedef enum {
    DH_EXPR_MISS = 0,   // 未命中：当前主题无此表情（out 清空；调用方保持当前表情、不切换）
    DH_EXPR_HIT = 1,    // 命中：out 写入实际命中的主题形象名（调用方交 PlayByName 播放）
} dh_expr_result_t;

/** 解析 REPL 表情命令名 → 当前主题形象名。
 *
 * @param theme   当前已装载主题（theme_current()）；NULL = 主题未装载 → MISS。
 * @param input   命令名（UTF-8 原样；可含大小写差异 / 中文别名 / 英文同义词）；NULL/空串 → MISS。
 * @param out     输出缓冲（HIT 时写入实际命中的形象名；MISS 时置空串）。
 * @param out_cap out 容量；结果名放不下（含 NUL）按 MISS 处理（不产出截断假名）。
 * @return DH_EXPR_HIT / DH_EXPR_MISS。
 *
 * 零 heap 分配；theme/input 只读。 */
dh_expr_result_t dh_expr_resolve(const RigTheme *theme, const char *input, char *out,
                                 size_t out_cap);

#ifdef __cplusplus
}
#endif
