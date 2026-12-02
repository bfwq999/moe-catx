// test_digital_human_map.cc — REPL `human` 命令 → 主题表情名映射（T-UT2 / AC-14 / AC-35，绑 REQ-3 / REQ-5）。
// AC-111（20261116_standard-emotion-set）：未知名不再兜底 HAPPY（miss 语义，返回 NULL）；
// 表情名按当前主题动态解析改由 dh_expr_resolver 承担（test_dh_expr_resolver.cc，主题内裁决）。
// AC-35：V18 映射目标由两位预设命令字（01..12）改为**主题表情名**——表情数量与编号由主题包动态声明（design §12.12）。
//
// V18（REQ-19.4）：映射目标由两位预设命令字（01..12）改为**主题表情名**——表情数量与
// 编号已由主题包动态声明（design §12.12），命令字随主题可变、表情名集合稳定；
// 表情名 → 运行期 id 的解析由 DigitalHuman::PlayByName 经 emotion_id_by_name() 完成。
//
// host 纯逻辑测试（PC gcc + Unity + CTest，秒级反馈、无需 QEMU）：直接包含纯映射模块
// human_command_map.h（无 RTOS / 无显示依赖）。对应 design §10.4 第 1 项。
// 用例命名遵循 design §10.3：<模块>_<场景>_<预期>。
//
// 运行：ctest --test-dir <build> -R digital_human_map --output-on-failure

#include <string.h>

#include "unity.h"

#include "human_command_map.h"

// 按分组批量断言：names[] 全部解析到 expected。
static void assert_group(const char* const* names, size_t n, const char* expected) {
    for (size_t i = 0; i < n; ++i) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE(expected, human_map_resolve(names[i]), names[i]);
    }
}

// 12 预设中文名一一对应主题表情名（与 manifest parameters.emotion_names 对齐）。
static void digital_human_map_chinese_12_presets(void) {
    TEST_ASSERT_EQUAL_STRING("HAPPY", human_map_resolve("开心"));
    TEST_ASSERT_EQUAL_STRING("WINK", human_map_resolve("眨眼"));
    TEST_ASSERT_EQUAL_STRING("HEART_EYES", human_map_resolve("爱心眼"));
    TEST_ASSERT_EQUAL_STRING("STAR_EYES", human_map_resolve("星星眼"));
    TEST_ASSERT_EQUAL_STRING("SHY", human_map_resolve("害羞"));
    TEST_ASSERT_EQUAL_STRING("WRONGED", human_map_resolve("委屈"));
    TEST_ASSERT_EQUAL_STRING("CUTE_ANGRY", human_map_resolve("生气"));
    TEST_ASSERT_EQUAL_STRING("DAZE", human_map_resolve("发呆"));
    TEST_ASSERT_EQUAL_STRING("DROWSY", human_map_resolve("困倦"));
    TEST_ASSERT_EQUAL_STRING("SLEEP", human_map_resolve("睡觉"));
    TEST_ASSERT_EQUAL_STRING("LISTENING", human_map_resolve("倾听"));
    TEST_ASSERT_EQUAL_STRING("LOW_BATTERY", human_map_resolve("低电量"));
}

// REQ-5 规范 11 情绪名就近映射到 12 预设。
static void digital_human_map_req5_11_names(void) {
    const char* g01[] = {"自信", "微笑", "欢呼"};
    const char* g02[] = {"调皮"};
    const char* g03[] = {"喜爱"};
    const char* g04[] = {"惊喜"};
    const char* g08[] = {"焦急", "疑惑"};
    const char* g07[] = {"愤怒"};
    assert_group(g01, 3, "HAPPY");
    assert_group(g02, 1, "WINK");
    assert_group(g03, 1, "HEART_EYES");
    assert_group(g04, 1, "STAR_EYES");
    assert_group(g08, 2, "DAZE");
    assert_group(g07, 1, "CUTE_ANGRY");
}

// 修正项（REQ-3）：哭/哭泣/cry/sad/tearful/wronged 一律落到 WRONGED（含泪），
// 禁止落到 SLEEP 睡觉（SLEEP 预设 QEMU 渲染异常，design §11 已知问题）。
static void digital_human_map_cry_correction_to_wronged(void) {
    const char* g06[] = {"哭", "哭泣", "cry", "sad", "tearful", "wronged"};
    assert_group(g06, 6, "WRONGED");
    TEST_ASSERT_TRUE(strcmp(human_map_resolve("cry"), "SLEEP") != 0);
    TEST_ASSERT_TRUE(strcmp(human_map_resolve("哭泣"), "SLEEP") != 0);
}

// 英文同义词全组覆盖（REPL 主入口，ASCII 大小写不敏感）。
static void digital_human_map_english_synonyms(void) {
    const char* g01[] = {"happy", "smile", "joy", "cheer", "confident"};
    const char* g02[] = {"naughty", "wink", "blink"};
    const char* g03[] = {"heart", "love", "hearteyes"};
    const char* g04[] = {"star", "stareyes", "surprise"};
    const char* g05[] = {"shy", "blush"};
    const char* g06[] = {"wronged", "cry", "sad", "tearful"};
    const char* g07[] = {"angry", "mad"};
    const char* g08[] = {"daze", "blank", "doubt"};
    const char* g09[] = {"sleepy", "drowsy", "tired"};
    const char* g10[] = {"sleep", "sleeping"};
    const char* g11[] = {"listen", "listening"};
    const char* g12[] = {"lowbattery", "low_battery", "battery"};
    assert_group(g01, 5, "HAPPY");
    assert_group(g02, 3, "WINK");
    assert_group(g03, 3, "HEART_EYES");
    assert_group(g04, 3, "STAR_EYES");
    assert_group(g05, 2, "SHY");
    assert_group(g06, 4, "WRONGED");
    assert_group(g07, 2, "CUTE_ANGRY");
    assert_group(g08, 3, "DAZE");
    assert_group(g09, 3, "DROWSY");
    assert_group(g10, 2, "SLEEP");
    assert_group(g11, 2, "LISTENING");
    assert_group(g12, 3, "LOW_BATTERY");
}

// ASCII 大小写不敏感（中文多字节不受影响）。
static void digital_human_map_case_insensitive(void) {
    TEST_ASSERT_EQUAL_STRING("HAPPY", human_map_resolve("HAPPY"));
    TEST_ASSERT_EQUAL_STRING("HAPPY", human_map_resolve("HaPpY"));
    TEST_ASSERT_EQUAL_STRING("STAR_EYES", human_map_resolve("STAR"));
    TEST_ASSERT_EQUAL_STRING("WRONGED", human_map_resolve("Cry"));
    TEST_ASSERT_EQUAL_STRING("LOW_BATTERY", human_map_resolve("LOW_BATTERY"));
    TEST_ASSERT_EQUAL_STRING("on", human_map_resolve("ON"));
    TEST_ASSERT_EQUAL_STRING("off", human_map_resolve("OFF"));
}

// on/off 与中文「待机/关闭」归一（REQ-3 开关命令）。
static void digital_human_map_on_off_and_chinese(void) {
    const char* on_names[] = {"on", "ON", "On", "待机"};
    const char* off_names[] = {"off", "OFF", "Off", "关闭"};
    assert_group(on_names, 4, "on");
    assert_group(off_names, 4, "off");
}

// 未知名 → miss 语义（AC-111，20261116_standard-emotion-set）：human_map_resolve 不再兜底
// HAPPY，未命中返回 NULL——是否可播由 dh_expr_resolve 按当前主题裁决（REPL 壳层接线），
// 未命中回执「当前主题无此表情」并保持当前表情（不兜底切换）。
static void digital_human_map_unknown_miss_no_fallback(void) {
    TEST_ASSERT_NULL(human_map_resolve("banana"));
    TEST_ASSERT_NULL(human_map_resolve("xyz123"));
    TEST_ASSERT_NULL(human_map_resolve(""));        // 空文本（壳层先行拦截，此处锁 miss）
    TEST_ASSERT_NULL(human_map_resolve("happ"));    // 英文前缀不完整
    TEST_ASSERT_NULL(human_map_resolve("开心人"));  // 中文前缀不完整
    TEST_ASSERT_NULL(human_map_resolve("12"));      // 纯数字不是情绪名
    TEST_ASSERT_NULL(human_map_resolve(NULL));      // 空指针
}

// 说话指令解析（design §12.11 二次修复）：speak/talk/说话 → "speak"（交由 PlayByName 切换）；
// speakon/talkon → "speakon"，speakoff/talkoff/闭嘴/停说 → "speakoff"。不误落入 on/off 或预设。
static void digital_human_map_speak_command(void) {
    TEST_ASSERT_EQUAL_STRING("speak", human_map_resolve("speak"));
    TEST_ASSERT_EQUAL_STRING("speak", human_map_resolve("talk"));
    TEST_ASSERT_EQUAL_STRING("speak", human_map_resolve("SPEAK"));
    TEST_ASSERT_EQUAL_STRING("speak", human_map_resolve("说话"));
    TEST_ASSERT_EQUAL_STRING("speakon", human_map_resolve("speakon"));
    TEST_ASSERT_EQUAL_STRING("speakon", human_map_resolve("talkon"));
    TEST_ASSERT_EQUAL_STRING("speakoff", human_map_resolve("speakoff"));
    TEST_ASSERT_EQUAL_STRING("speakoff", human_map_resolve("talkoff"));
    TEST_ASSERT_EQUAL_STRING("speakoff", human_map_resolve("闭嘴"));
    TEST_ASSERT_EQUAL_STRING("speakoff", human_map_resolve("停说"));
    // 不与 on/off/预设混淆
    TEST_ASSERT_TRUE(strcmp(human_map_resolve("speakoff"), "off") != 0);
    TEST_ASSERT_TRUE(strcmp(human_map_resolve("speak"), "on") != 0);
}

// 比较器语义：仅折叠 A–Z；中文逐字节比较等同 strcmp；NULL 安全。
static void digital_human_map_ascii_iequal_semantics(void) {
    TEST_ASSERT_TRUE(human_map_ascii_iequal("happy", "HAPPY"));
    TEST_ASSERT_TRUE(human_map_ascii_iequal("HaPpY", "hApPy"));
    TEST_ASSERT_TRUE(human_map_ascii_iequal("开心", "开心"));
    TEST_ASSERT_TRUE(human_map_ascii_iequal("", ""));
    TEST_ASSERT_TRUE(human_map_ascii_iequal(NULL, NULL));
    TEST_ASSERT_FALSE(human_map_ascii_iequal("happy", "happ"));
    TEST_ASSERT_FALSE(human_map_ascii_iequal("happ", "happy"));
    TEST_ASSERT_FALSE(human_map_ascii_iequal("开心", "高心"));
    TEST_ASSERT_FALSE(human_map_ascii_iequal("on", "off"));
    TEST_ASSERT_FALSE(human_map_ascii_iequal(NULL, "x"));
    TEST_ASSERT_FALSE(human_map_ascii_iequal("x", NULL));
}

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(digital_human_map_chinese_12_presets);
    RUN_TEST(digital_human_map_req5_11_names);
    RUN_TEST(digital_human_map_cry_correction_to_wronged);
    RUN_TEST(digital_human_map_english_synonyms);
    RUN_TEST(digital_human_map_case_insensitive);
    RUN_TEST(digital_human_map_on_off_and_chinese);
    RUN_TEST(digital_human_map_unknown_miss_no_fallback);
    RUN_TEST(digital_human_map_speak_command);
    RUN_TEST(digital_human_map_ascii_iequal_semantics);
    return UNITY_END();
}
