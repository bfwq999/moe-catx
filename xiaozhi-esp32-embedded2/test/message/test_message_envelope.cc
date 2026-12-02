// test_message_envelope.cc — 消息信封编解码纯逻辑（specs/transport AC-8 / AC-9）。
//
// 覆盖：上行三字段信封构造（字段完整 / 空会话标识 / type 转义 / payload 原样嵌入）；
// 下行双模解析（新格式 payload 提取 / 嵌套括号完整 / 旧平铺整条透传 / 空格变体 /
// 既无 type 也无 payload 安全忽略）；空指针与超长防御。
//
// 运行：ctest --test-dir <build> -R message_envelope --output-on-failure（host，秒级）

#include <cstring>
#include <string>

#include "message_envelope.h"

// 注：unity.h 由 CMake include 路径提供；此处仅为文件自明。
#include <unity.h>

using framework::message::BuildEnvelope;
using framework::message::IncomingMessage;
using framework::message::ParseEnvelope;

namespace {

/* 便捷断言：解析成功且 type / payload 与期望一致。 */
void ok_parse(const char* json, const char* type, const char* payload) {
    IncomingMessage msg;
    TEST_ASSERT_TRUE(ParseEnvelope(json, strlen(json), &msg));
    TEST_ASSERT_EQUAL_STRING(type, msg.type.c_str());
    TEST_ASSERT_EQUAL_STRING(payload, msg.payload.c_str());
}

/* 便捷断言：解析失败（任何原因）。 */
bool parse(const char* json) {
    IncomingMessage msg;
    return ParseEnvelope(json, strlen(json), &msg);
}

// ① AC-8：上行信封字段完整且顺序固定。
void envelope_fields_fixed(void) {
    const std::string out = BuildEnvelope("sid-1", "listen",
                                          R"({"state":"start","mode":"auto"})");
    TEST_ASSERT_EQUAL_STRING(R"({"session_id":"sid-1","type":"listen","payload":{"state":"start","mode":"auto"}})",
                             out.c_str());
}

// ② AC-8：session_id 为空串时输出 ""（未协商口径，与旧实现一致）。
void envelope_empty_session(void) {
    const std::string out = BuildEnvelope("", "hello", R"({"version":1})");
    TEST_ASSERT_EQUAL_STRING(R"({"session_id":"","type":"hello","payload":{"version":1}})",
                             out.c_str());
}

// ③ AC-8：type 含引号/反斜杠时最小转义（payload 不二次转义）。
void envelope_escapes_type_only(void) {
    const std::string out = BuildEnvelope("s", "a\"b", R"({"k":"v"})");
    TEST_ASSERT_EQUAL_STRING(R"({"session_id":"s","type":"a\"b","payload":{"k":"v"}})",
                             out.c_str());
    // payload 原样嵌入：嵌套对象与 UTF-8 中文逐字节保留。
    const std::string utf8 = BuildEnvelope("s", "listen", "{\"text\":\"你好\"}");
    TEST_ASSERT_EQUAL_STRING(R"({"session_id":"s","type":"listen","payload":{"text":"你好"}})",
                             utf8.c_str());
}

// ④ AC-9 ①：新格式 ⇒ type 与 payload 分别取出。
void parse_new_format(void) {
    ok_parse(R"({"type":"tts","payload":{"state":"start"}})", "tts", R"({"state":"start"})");
    ok_parse(R"({"session_id":"x","type":"listen","payload":{"state":"stop"}})",
             "listen", R"({"state":"stop"})");
}

// ⑤ AC-9 ②：payload 嵌套括号完整提取（不多不少）。
void parse_nested_payload(void) {
    ok_parse(R"({"type":"xiaozhi","payload":{"a":{"b":1}}})", "xiaozhi", R"({"a":{"b":1}})");
    // 字符串字面量内的括号不干扰深度计数。
    ok_parse(R"({"type":"mcp","payload":{"url":"http://x/a}","n":2}})", "mcp",
             R"({"url":"http://x/a}","n":2})");
    // 数组形式 payload。
    ok_parse(R"({"type":"x","payload":[1,2,3]})", "x", "[1,2,3]");
    // 标量形式 payload（数字）。
    ok_parse(R"({"type":"x","payload":42})", "x", "42");
}

// ⑥ AC-9 ③：旧平铺格式（无 payload 键）⇒ payload 为整条消息（字段不丢）。
void parse_legacy_flat(void) {
    const char* legacy = R"({"type":"tts","state":"start","session_id":"sid-9"})";
    ok_parse(legacy, "tts", legacy);
    // 应用层按 key 提取在新旧两种形状下等价：整条透传后 state 仍可取到。
    IncomingMessage msg;
    TEST_ASSERT_TRUE(ParseEnvelope(legacy, strlen(legacy), &msg));
    TEST_ASSERT_NOT_NULL(strstr(msg.payload.c_str(), "\"state\":\"start\""));
}

// ⑦ AC-9 ④：空格变体容忍（服务端 json.dumps 默认带空格）。
void parse_space_variants(void) {
    ok_parse(R"({"type": "ping"})", "ping", R"({"type": "ping"})");
    ok_parse(R"({ "session_id" : "s" , "type" : "llm" , "payload" : { "emotion" : "sad" } })",
             "llm", R"({ "emotion" : "sad" })");
}

// ⑧ AC-9 ⑤：既无 type 也无 payload ⇒ false（安全忽略，不崩溃）。
void parse_unusable_rejected(void) {
    TEST_ASSERT_FALSE(parse(R"({"foo":1})"));
    TEST_ASSERT_FALSE(parse(R"({})"));
    TEST_ASSERT_FALSE(parse(""));
    TEST_ASSERT_FALSE(parse("[1,2]"));        // 非对象
    TEST_ASSERT_FALSE(parse("hello"));        // 非 JSON
    // 有 payload 但无 type：仍可用（按空 type 分发 ⇒ 无订阅者忽略）。
    IncomingMessage msg;
    TEST_ASSERT_TRUE(ParseEnvelope(R"({"payload":{"a":1}})", strlen(R"({"payload":{"a":1}})"), &msg));
    TEST_ASSERT_EQUAL_STRING("", msg.type.c_str());
}

// ⑨ 防御：空指针 / 零长度 / 畸形括号不越界、不崩溃。
void parse_null_and_malformed_guard(void) {
    IncomingMessage msg;
    TEST_ASSERT_FALSE(ParseEnvelope(nullptr, 10, &msg));
    TEST_ASSERT_FALSE(ParseEnvelope("{}", 0, &msg));
    TEST_ASSERT_FALSE(ParseEnvelope("{}", 2, nullptr));
    // 未配对的 payload：不越界读取，退化为取到结尾（安全忽略由上层按 type 处理）。
    IncomingMessage truncated;
    TEST_ASSERT_TRUE(ParseEnvelope(R"({"type":"x","payload":{"a":1)",
                                   strlen(R"({"type":"x","payload":{"a":1)"), &truncated));
    TEST_ASSERT_EQUAL_STRING("x", truncated.type.c_str());
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(envelope_fields_fixed);
    RUN_TEST(envelope_empty_session);
    RUN_TEST(envelope_escapes_type_only);
    RUN_TEST(parse_new_format);
    RUN_TEST(parse_nested_payload);
    RUN_TEST(parse_legacy_flat);
    RUN_TEST(parse_space_variants);
    RUN_TEST(parse_unusable_rejected);
    RUN_TEST(parse_null_and_malformed_guard);
    return UNITY_END();
}
