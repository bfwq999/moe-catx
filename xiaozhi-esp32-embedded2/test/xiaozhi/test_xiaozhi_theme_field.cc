// test_xiaozhi_theme_field.cc — V16 xiaozhi 消息字段提取纯逻辑 host 单测
// （specs/digital-human REQ-16.1/16.4，AC-28）。
//
// host 纯逻辑测试（PC gcc + Unity + CTest）：直接包含 xiaozhi_theme_field.h（零依赖）。
// 覆盖 url 提取（无空格/带空格真实形状/缺失/空/非字符串/超容量/前缀误命中）与
// action 判定（缺省/update/大小写/未知）。
//
// 运行：ctest --test-dir <build> -R xiaozhi_theme_field --output-on-failure

#include "unity.h"

#include <cstring>

#include "xiaozhi_theme_field.h"

// ── url 提取 ────────────────────────────────────────────────────────
static void extract_url_plain_shape(void) {
    const char* j = R"({"type":"xiaozhi","url":"http://10.0.2.2:8003/xiaozhi/xiaozhi/download/emote.bin","action":"update"})";
    char url[256] = {0};
    TEST_ASSERT_TRUE(xiaozhi_theme_field_extract(j, url, sizeof(url)));
    TEST_ASSERT_EQUAL_STRING("http://10.0.2.2:8003/xiaozhi/xiaozhi/download/emote.bin", url);
}

static void extract_url_spaced_shape_real_server_output(void) {
    // 服务端 json.dumps 默认带空格（2026-10-14 联调事故的真实形状）。
    const char* j = R"({"type": "xiaozhi", "url": "http://host/p.dhpack", "action": "update"})";
    char url[256] = {0};
    TEST_ASSERT_TRUE(xiaozhi_theme_field_extract(j, url, sizeof(url)));
    TEST_ASSERT_EQUAL_STRING("http://host/p.dhpack", url);
}

static void extract_url_without_action_field(void) {
    const char* j = R"({"type":"xiaozhi","url":"http://host/p.dhpack"})";
    char url[256] = {0};
    TEST_ASSERT_TRUE(xiaozhi_theme_field_extract(j, url, sizeof(url)));
    TEST_ASSERT_TRUE(xiaozhi_action_is_update(nullptr));  // 缺省 action 按 update
}

static void extract_url_missing_or_empty_or_non_string(void) {
    char url[256] = {0};
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(R"({"type":"xiaozhi","action":"update"})", url, sizeof(url)));
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(R"({"type":"xiaozhi","url":""})", url, sizeof(url)));
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(R"({"type":"xiaozhi","url":123})", url, sizeof(url)));
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(R"({"type":"xiaozhi","url":"http://h/})", url, sizeof(url)));  // 未闭合
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(nullptr, url, sizeof(url)));
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(R"({"url":"x"})", nullptr, 16));
}

static void extract_url_prefix_key_not_misjudged(void) {
    // "xurl" 前缀命中不得被当成 "url" 键；其后真实 url 仍可提取。
    const char* j = R"({"xurl":"http://bad/","url":"http://good/"})";
    char url[256] = {0};
    TEST_ASSERT_TRUE(xiaozhi_theme_field_extract(j, url, sizeof(url)));
    TEST_ASSERT_EQUAL_STRING("http://good/", url);
}

static void extract_url_overflow_truncated_safe(void) {
    const char* j = R"({"url":"http://aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"})";
    char url[16] = {0};
    // 容量不足：截断但判无效（不得把半截 URL 当成功返回给调用方）。
    TEST_ASSERT_FALSE(xiaozhi_theme_field_extract(j, url, sizeof(url)));
}

// ── action 判定 ─────────────────────────────────────────────────────
static void action_update_variants(void) {
    TEST_ASSERT_TRUE(xiaozhi_action_is_update("update"));
    TEST_ASSERT_TRUE(xiaozhi_action_is_update("UPDATE"));
    TEST_ASSERT_TRUE(xiaozhi_action_is_update("Update"));
    TEST_ASSERT_TRUE(xiaozhi_action_is_update(""));
    TEST_ASSERT_TRUE(xiaozhi_action_is_update(nullptr));
}

static void action_unknown_ignored(void) {
    TEST_ASSERT_FALSE(xiaozhi_action_is_update("revert"));
    TEST_ASSERT_FALSE(xiaozhi_action_is_update("updates"));   // 前缀不等同
    TEST_ASSERT_FALSE(xiaozhi_action_is_update("updat"));     // 截断不等同
    TEST_ASSERT_FALSE(xiaozhi_action_is_update("delete"));
}

// ── action 字段提取 ─────────────────────────────────────────────────
static void action_field_variants(void) {
    char a[32] = {0};
    TEST_ASSERT_TRUE(xiaozhi_action_field(R"({"action":"update"})", a, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("update", a);
    TEST_ASSERT_TRUE(xiaozhi_action_field(R"({"type": "xiaozhi", "action": "revert"})", a, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("revert", a);
    // 缺省 action：返回 false（调用方按缺省 update 处理）。
    TEST_ASSERT_FALSE(xiaozhi_action_field(R"({"type":"xiaozhi","url":"http://h/"})", a, sizeof(a)));
    // 非字符串 / 前缀误命中安全。
    TEST_ASSERT_FALSE(xiaozhi_action_field(R"({"action":123})", a, sizeof(a)));
    TEST_ASSERT_TRUE(xiaozhi_action_field(R"({"xaction":"revert","action":"update"})", a, sizeof(a)));
    TEST_ASSERT_EQUAL_STRING("update", a);
    TEST_ASSERT_FALSE(xiaozhi_action_field(nullptr, a, sizeof(a)));
    TEST_ASSERT_FALSE(xiaozhi_action_field(R"({"action":"x"})", nullptr, 8));
}

// Unity 生命周期桩（vanilla Unity 要求定义）。
void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(extract_url_plain_shape);
    RUN_TEST(extract_url_spaced_shape_real_server_output);
    RUN_TEST(extract_url_without_action_field);
    RUN_TEST(extract_url_missing_or_empty_or_non_string);
    RUN_TEST(extract_url_prefix_key_not_misjudged);
    RUN_TEST(extract_url_overflow_truncated_safe);
    RUN_TEST(action_update_variants);
    RUN_TEST(action_unknown_ignored);
    RUN_TEST(action_field_variants);
    return UNITY_END();
}
