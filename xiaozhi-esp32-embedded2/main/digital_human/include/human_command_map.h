#pragma once
/* human_command_map.h — REPL `human` 命令 → 主题表情名 的纯映射表与解析。
 *
 * 自 digital_human_repl.cc 抽出（specs/digital-human T-UT2 / AC-14）：映射表与解析逻辑
 * 不依赖 RTOS / 显示 / 框架，可在 host（PC）直接编译进 Unity 单元测试，秒级反馈。
 * REPL 壳层（digital_human_repl.cc）只负责收发与向 app::App 转发。
 *
 * V18（REQ-19.4）：映射目标由「两位预设命令字 01..12」改为「主题表情名」——表情数量与
 * 编号已由主题包动态声明（design §12.12），命令字随主题可变、表情名集合稳定。调用方
 * （DigitalHuman::PlayByName）拿表情名经 emotion_id_by_name() 落运行期 id。
 *
 * AC-111（20261116_standard-emotion-set / T38-10）：表情名兜底 HAPPY **删除**——
 * human_map_resolve 未命中返回 NULL，表情名是否可播由 dh_expr_resolver
 * （dh_expr_resolve）按**当前主题**裁决（可解析集 = 当前主题形象名 ∪ 卡名别名 ∪ 本表
 * 既有别名映射；规范名不在当前主题 → 未命中），未命中回执「当前主题无此表情」并保持
 * 当前表情（不兜底切换）。on/off/speak* 命令字面透传逻辑不变（AC-54 跨轮次稳定）。
 *
 * 输入支持：
 *   - on/off（ASCII 大小写不敏感）与中文「待机/关闭」→ 开关命令（透传）；
 *   - 12 预设中文名 + REQ-5 规范 11 情绪名 + 英文同义词（大小写不敏感）→ 规范主题表情名
 *     （候选名，仍须命中当前主题）；
 *   - speak/talk/speakon/speakoff 说话指令（透传）；
 *   - 未知名 → NULL（miss 语义，不兜底）。
 */

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ASCII 大小写不敏感比较：只折叠 A–Z；中文为多字节 UTF-8，各字节均 ≥0x80 不受折叠影响，
 * 逐字节比较仍精确等同 strcmp，故可对中英文混排的名字统一使用。 */
static inline bool human_map_ascii_iequal(const char* a, const char* b) {
    if (a == NULL || b == NULL) return a == b;
    while (*a != '\0' && *b != '\0') {
        const char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
        const char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b - 'A' + 'a') : *b;
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

/* 情绪名 → 主题表情名（manifest parameters.emotion_names 口径；paopao 12 预设：
 * HAPPY 开心 / WINK 眨眼 / HEART_EYES 爱心眼 / STAR_EYES 星星眼 / SHY 害羞 /
 * WRONGED 委屈(含泪) / CUTE_ANGRY 可爱生气 / DAZE 发呆 / DROWSY 困倦 / SLEEP 睡觉 /
 * LISTENING 倾听 / LOW_BATTERY 低电量）。
 * 引擎无独立「哭泣」预设，就近把「哭/哭泣/cry/sad」落到 WRONGED（含泪眼），最接近哭的表情。
 * 注：SLEEP 睡觉 在 QEMU 下渲染异常（specs/digital-human design §11 已知问题），映射仍保留。
 * 未命中由调用方（dh_expr_resolver）按当前主题裁决为 MISS（AC-111，不兜底 HAPPY）。 */
static const struct {
    const char* name;
    const char* emotion;
} kHumanMap[] = {
    /* 12 预设中文名。 */
    {"开心", "HAPPY"}, {"眨眼", "WINK"}, {"爱心眼", "HEART_EYES"}, {"星星眼", "STAR_EYES"},
    {"害羞", "SHY"}, {"委屈", "WRONGED"}, {"生气", "CUTE_ANGRY"}, {"发呆", "DAZE"},
    {"困倦", "DROWSY"}, {"睡觉", "SLEEP"}, {"倾听", "LISTENING"}, {"低电量", "LOW_BATTERY"},
    /* REQ-5 规范 11 情绪名（AI / 云端路径会传入），就近映射。 */
    {"自信", "HAPPY"}, {"微笑", "HAPPY"}, {"欢呼", "HAPPY"},
    {"调皮", "WINK"},
    {"喜爱", "HEART_EYES"},
    {"惊喜", "STAR_EYES"},
    {"焦急", "DAZE"}, {"疑惑", "DAZE"},
    {"哭泣", "WRONGED"}, {"哭", "WRONGED"},
    {"愤怒", "CUTE_ANGRY"},
    /* 英文名（ASCII 大小写不敏感，REPL 主入口）。 */
    {"happy", "HAPPY"}, {"smile", "HAPPY"}, {"joy", "HAPPY"}, {"cheer", "HAPPY"},
    {"confident", "HAPPY"}, {"naughty", "WINK"},
    {"wink", "WINK"}, {"blink", "WINK"},
    {"heart", "HEART_EYES"}, {"love", "HEART_EYES"}, {"hearteyes", "HEART_EYES"},
    {"star", "STAR_EYES"}, {"stareyes", "STAR_EYES"}, {"surprise", "STAR_EYES"},
    {"shy", "SHY"}, {"blush", "SHY"},
    {"wronged", "WRONGED"}, {"cry", "WRONGED"}, {"sad", "WRONGED"}, {"tearful", "WRONGED"},
    {"angry", "CUTE_ANGRY"}, {"mad", "CUTE_ANGRY"},
    {"daze", "DAZE"}, {"blank", "DAZE"}, {"doubt", "DAZE"},
    {"sleepy", "DROWSY"}, {"drowsy", "DROWSY"}, {"tired", "DROWSY"},
    {"sleep", "SLEEP"}, {"sleeping", "SLEEP"},
    {"listen", "LISTENING"}, {"listening", "LISTENING"},
    {"lowbattery", "LOW_BATTERY"}, {"low_battery", "LOW_BATTERY"}, {"battery", "LOW_BATTERY"},
    /* AC-111 补充英文同义词（20261116_standard-emotion-set）：规范名下划线拼法与常用词。
     * 兜底 HAPPY 删除后，REPL 既有入口词（test_digital_human_expressions kReplInputs）
     * 须经本表落规范名——结果仍须命中当前主题（规范名不在主题 → MISS，不兜底）。 */
    {"heart_eyes", "HEART_EYES"}, {"star_eyes", "STAR_EYES"}, {"cute_angry", "CUTE_ANGRY"},
    {"laughing", "HAPPY"}, {"adoring", "HEART_EYES"}, {"kiss", "HEART_EYES"},
    {"playful", "WINK_LEFT"}, {"crying", "WRONGED"},
    /* 说话指令（design §12.11 二次修复）：叠加在当前表情之上，仅嘴部开合（非音量同步）。
     * speak/talk 切换；speakon/speakoff 显式开/关；中文「说话」等同 speak，「闭嘴/停说」等同 off。 */
    {"speak", "speak"}, {"talk", "speak"}, {"说话", "speak"},
    {"speakon", "speakon"}, {"talkon", "speakon"},
    {"speakoff", "speakoff"}, {"talkoff", "speakoff"},
    {"闭嘴", "speakoff"}, {"停说", "speakoff"},
};

/* 中/英文别名 → 规范主题表情名（kHumanMap 单一数据源查询；ASCII 大小写不敏感）。
 * 未命中返回 NULL（AC-111：不兜底 HAPPY）。供 human_map_resolve 与
 * dh_expr_resolver（解析顺序③）共用，不复制第二份表。 */
static inline const char* human_map_lookup(const char* text) {
    if (text == NULL) return NULL;
    for (size_t i = 0; i < sizeof(kHumanMap) / sizeof(kHumanMap[0]); ++i) {
        if (human_map_ascii_iequal(text, kHumanMap[i].name)) {
            return kHumanMap[i].emotion;
        }
    }
    return NULL;
}

/* 解析 `human <文本>` → 规范化命令（on / off / speak* / 规范表情名候选）：
 *   - "on"/"ON"/"待机" → "on"；"off"/"OFF"/"关闭" → "off"（开关命令，透传）；
 *   - speak/talk/说话 → "speak"、speakon/talkon → "speakon"、speakoff/talkoff/闭嘴/停说
 *     → "speakoff"（说话指令，透传）；
 *   - 其余按中/英文情绪名查 kHumanMap → 规范表情名**候选**（AC-111：仍须由
 *     dh_expr_resolver 命中当前主题才可播，规范名不在主题 → MISS）；
 *   - 未知名 → NULL（miss 语义，不再兜底 HAPPY）。
 * 返回值指向静态常量字符串或 NULL，调用方只读、不得修改。 */
static inline const char* human_map_resolve(const char* text) {
    if (text == NULL) return NULL;
    /* on/off 透传（中文「待机/关闭」归一为 on/off，大小写不敏感）。 */
    if (human_map_ascii_iequal(text, "on") || human_map_ascii_iequal(text, "待机")) return "on";
    if (human_map_ascii_iequal(text, "off") || human_map_ascii_iequal(text, "关闭")) return "off";
    /* 中/英文情绪名 → 规范表情名候选（ASCII 大小写不敏感）；未知 → NULL（miss，AC-111）。 */
    return human_map_lookup(text);
}

#ifdef __cplusplus
}
#endif
