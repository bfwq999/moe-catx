// dh_expr_resolver.c — REPL 表情命令按当前主题动态解析的实现（AC-111 / T38-10）。
//
// 解析顺序与契约见 include/dh_expr_resolver.h 头注。实现纪律：
//   - 零 heap 分配：全部栈上扫描 + 调用方缓冲写出，无任何 malloc/静态增长；
//   - 零 IDF 依赖：只用 rig_types 查询原语与 human_command_map 既有别名数据（不复制第二份表）；
//   - rig_theme_find_expression / rig_theme_find_card 为 strcmp 精确匹配，本模块在其上
//     叠加既有 ASCII 大小写等价语义（human_map_ascii_iequal，仅折叠 A–Z、中文逐字节等价）。

#include "dh_expr_resolver.h"

// 完整 RigTheme 定义与查询原语（.c 与 rig/ 同目录，文件邻接解析，与 digital_human.cc 同款）。
#include "rig/rig_types.h"

#include "human_command_map.h"   // kHumanMap / human_map_lookup（解析顺序③ 单一数据源）

/** ① 形象名直配（大小写不敏感）：返回主题形象下标，未命中 -1。 */
static int find_expr_ci(const RigTheme *t, const char *name) {
    for (int i = 0; i < t->expr_count; ++i) {
        if (t->exprs[i].name != NULL && human_map_ascii_iequal(t->exprs[i].name, name)) {
            return i;
        }
    }
    return -1;
}

/** ② 卡名别名（大小写不敏感）：先走 rig_theme_find_card 精确命中，再退大小写等价扫描；
 *  返回卡下标，未命中 -1。 */
static int find_card_ci(const RigTheme *t, const char *name) {
    const int exact = rig_theme_find_card(t, name);
    if (exact >= 0) return exact;
    for (int i = 0; i < t->card_count; ++i) {
        if (t->cards[i].name[0] != '\0' && human_map_ascii_iequal(t->cards[i].name, name)) {
            return i;
        }
    }
    return -1;
}

/** 结果名写出到 out（含 NUL）；放不下返回 false（调用方按 MISS 处理，不产出截断假名）。 */
static bool copy_out(const char *name, char *out, size_t out_cap) {
    size_t n = 0;
    while (name[n] != '\0') ++n;
    if (n + 1 > out_cap) return false;
    for (size_t i = 0; i <= n; ++i) out[i] = name[i];
    return true;
}

/** 把候选名按 ①② 在当前主题内匹配并写出：命中返回 true 并写 out；未命中返回 false。 */
static bool match_in_theme(const RigTheme *t, const char *name, char *out, size_t out_cap) {
    const int expr = find_expr_ci(t, name);            // ① 形象名直配
    if (expr >= 0) return copy_out(t->exprs[expr].name, out, out_cap);
    const int card = find_card_ci(t, name);            // ② 卡名别名 → 卡.expr
    if (card >= 0) return copy_out(t->cards[card].expr, out, out_cap);
    return false;
}

dh_expr_result_t dh_expr_resolve(const RigTheme *theme, const char *input, char *out,
                                 size_t out_cap) {
    if (out != NULL && out_cap > 0) out[0] = '\0';     // 缺省 MISS 语义：不产出任何可播放名
    if (theme == NULL || input == NULL || input[0] == '\0' || out == NULL || out_cap == 0) {
        return DH_EXPR_MISS;                            // 主题未装载 / 空输入：一律 MISS（不崩溃）
    }
    if (match_in_theme(theme, input, out, out_cap)) {   // ①② input 直配主题
        return DH_EXPR_HIT;
    }
    // ③ 既有中文别名 / 英文同义词 → 规范名，再按 ①② 在当前主题内匹配；
    //    规范名不在当前主题 → 未命中（不兜底）。
    const char *canonical = human_map_lookup(input);
    if (canonical != NULL && match_in_theme(theme, canonical, out, out_cap)) {
        return DH_EXPR_HIT;
    }
    return DH_EXPR_MISS;
}
