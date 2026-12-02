// test_emotion_field.cc — emotion 字段提取纯函数（REQ-10.3/10.4 / AC-16 前半）。
//
// 覆盖：两种 JSON 空格变体、字段缺失/空值/非字符串值/未闭合/超容量、键前缀误命中
// 防护、与 llm / emote 两种真实消息形状的集成断言。
//
// 运行：ctest --test-dir <build> -R xiaozhi_emotion --output-on-failure（host，秒级）

#include <cstring>

#include "emotion_field.h"
#include "json_type_match.h"

// 注：unity.h 由 CMake include 路径提供；此处仅为文件自明。
#include <unity.h>

namespace {

char buf[64];

/* 便捷断言：提取成功且值等于 expect。 */
void ok_as(const char* json, const char* expect) {
    memset(buf, 0xAA, sizeof(buf));
    TEST_ASSERT_TRUE(emotion_field_extract(json, buf, sizeof(buf)));
    TEST_ASSERT_EQUAL_STRING(expect, buf);
}

/* 便捷断言：提取失败（任何原因）。 */
void fail_on(const char* json) {
    TEST_ASSERT_FALSE(emotion_field_extract(json, buf, sizeof(buf)));
}

// ① 两种空格变体 + llm / emote 两种真实消息形状。
void emotion_field_variants(void) {
    ok_as("{\"type\":\"llm\",\"text\":\"hi\",\"emotion\":\"sad\"}", "sad");
    ok_as("{\"type\": \"llm\", \"emotion\": \"sad\"}", "sad");           // 冒号后空格
    ok_as("{\"type\":\"emote\",\"emotion\":\"adoring\"}", "adoring");    // emote 消息
    ok_as("{\"type\":\"emote\",\"emotion\": \"cool\"}", "cool");
    ok_as("{\"emotion\":\"shy\"}", "shy");                              // 最小消息
}

// ② 缺失 / 空值 / 非字符串值 / 未闭合 → 一律 false（安全跳过）。
void emotion_field_invalid(void) {
    fail_on("{\"type\":\"llm\",\"text\":\"hi\"}");      // 无字段
    fail_on("{\"emotion\":\"\"}");                     // 空值
    fail_on("{\"emotion\":123}");                      // 非字符串
    fail_on("{\"emotion\":null}");                     // null
    fail_on("{\"emotion\":\"unclosed}");               // 引号未闭合
    fail_on("{\"emotion\" \"sad\"}");                  // 缺冒号
    fail_on("{}");
}

// ③ 键前缀误命中防护：值里的 "emotion" 文本不应被当作键。
void emotion_field_prefix_guard(void) {
    ok_as("{\"text\":\"my emotion is fine\",\"emotion\":\"smile\"}", "smile");
    ok_as("{\"emotionX\":\"x\",\"emotion\":\"wink\"}", "wink");
}

// ④ 超容量拒绝（out_cap 不足时不写溢出不返回 true）。
void emotion_field_capacity(void) {
    char small[4];
    TEST_ASSERT_FALSE(emotion_field_extract("{\"emotion\":\"surprised\"}", small, sizeof(small)));
    char exact[4];
    TEST_ASSERT_TRUE(emotion_field_extract("{\"emotion\":\"sad\"}", exact, sizeof(exact)));
    TEST_ASSERT_EQUAL_STRING("sad", exact);
}

// ⑤ nullptr / 零容量防御。
void emotion_field_null_guard(void) {
    TEST_ASSERT_FALSE(emotion_field_extract(nullptr, buf, sizeof(buf)));
    TEST_ASSERT_FALSE(emotion_field_extract("{\"emotion\":\"sad\"}", nullptr, sizeof(buf)));
    TEST_ASSERT_FALSE(emotion_field_extract("{\"emotion\":\"sad\"}", buf, 0));
}


// ⑥ type 宽容匹配（2026-10-14 端到端联调事故回归：服务端 json.dumps 带空格，
//    原无空格子串匹配全漏——host 单测全绿但真实链路五分支全不触发）。
void type_match_space_variants(void) {
    /* 服务端 json.dumps 的真实形状（带空格）——本次事故的直接回归 */
    TEST_ASSERT_TRUE(json_has_type("{\"type\": \"emote\", \"emotion\": \"smile\"}", "emote"));
    TEST_ASSERT_TRUE(json_has_type("{\"type\": \"tts\", \"state\": \"start\"}", "tts"));
    /* 无空格形状（设备侧旧口径，仍需支持） */
    TEST_ASSERT_TRUE(json_has_type("{\"type\":\"llm\",\"emotion\":\"sad\"}", "llm"));
    TEST_ASSERT_TRUE(json_has_type("{\"type\":\"emote\"}", "emote"));
    /* 冒号后多空格 / 值前后空格 */
    TEST_ASSERT_TRUE(json_has_type("{\"type\":   \"mcp\"}", "mcp"));
    /* 不匹配：其它 type / 前缀相似 / 缺失 */
    TEST_ASSERT_FALSE(json_has_type("{\"type\": \"llm\"}", "emote"));
    TEST_ASSERT_FALSE(json_has_type("{\"type\": \"emotex\"}", "emote"));
    TEST_ASSERT_FALSE(json_has_type("{\"text\":\"emote\"}", "emote"));   // 值内文本
    TEST_ASSERT_FALSE(json_has_type("{\"foo\":1}", "emote"));
    TEST_ASSERT_FALSE(json_has_type("", "emote"));
}

// ⑦ 通用 kv 匹配（tts 的 state:start/stop，空格容忍同上）。
void kv_match_variants(void) {
    TEST_ASSERT_TRUE(json_has_kv("{\"type\": \"tts\", \"state\": \"start\"}", "state", "start"));
    TEST_ASSERT_TRUE(json_has_kv("{\"state\":\"stop\"}", "state", "stop"));
    TEST_ASSERT_FALSE(json_has_kv("{\"state\": \"start\"}", "state", "stop"));
    TEST_ASSERT_FALSE(json_has_kv("{\"type\":\"tts\"}", "state", "start"));
    TEST_ASSERT_FALSE(json_has_kv("{\"state\": \"started\"}", "state", "start"));  // 前缀不匹配
    TEST_ASSERT_FALSE(json_has_kv(nullptr, "state", "start"));
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(emotion_field_variants);
    RUN_TEST(emotion_field_invalid);
    RUN_TEST(emotion_field_prefix_guard);
    RUN_TEST(emotion_field_capacity);
    RUN_TEST(emotion_field_null_guard);
    RUN_TEST(type_match_space_variants);
    RUN_TEST(kv_match_variants);
    return UNITY_END();
}
