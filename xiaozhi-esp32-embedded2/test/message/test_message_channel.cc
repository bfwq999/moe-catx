// test_message_channel.cc — 消息通道按 type 分发（specs/transport AC-10）+
// 会话协商握手下沉（AC-22~AC-25）。
//
// 覆盖：同一 type 多订阅者均收到一份、不同 type 互不串扰、无订阅者安全忽略、
// 退订生效、未装配传输时 Send 安全失败、信封经传输发出（会话标识自动携带）、
// 二进制原样转交二进制消费者；连接建立即发 hello（不经应用层触发）、每条连接恰好一次、
// 载荷多源注入与缺席容错、握手响应在通道层闭环（保留类型不再分发给业务订阅者）。
//
// 替身传输（FakeTransport）直接驱动收数回调，不连网、不依赖任何 ESP 组件
// （message_channel.cc 以 MSG_CHANNEL_HOST_BUILD 屏蔽 esp_log）。
//
// 运行：ctest --test-dir <build> -R message_channel --output-on-failure（host，秒级）

#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "message_channel.h"
#include "transport.h"

// 注：unity.h 由 CMake include 路径提供；此处仅为文件自明。
#include <unity.h>

using framework::message::IncomingMessage;
using framework::message::MessageChannel;
using framework::xiaozhi::Transport;
using framework::xiaozhi::TransportState;

namespace {

/* 替身传输：记录发送内容，并可直接驱动 on_data_ 模拟下行数据。 */
class FakeTransport : public Transport {
public:
    void Start() override { started = true; }
    void Stop() override { started = false; }
    bool SendText(const std::string& text) override {
        last_text = text;
        sent_texts.push_back(text);
        return send_ok;
    }
    bool SendBinary(const void* data, size_t len) override {
        last_binary.assign(static_cast<const char*>(data), len);
        return send_ok;
    }
    /* 模拟传输收到一帧数据（调用通道注册给传输的收数回调）。 */
    void Feed(const char* data, size_t len, bool binary) {
        if (on_data_ != nullptr) on_data_(data, len, binary);
    }
    /* 文本帧便捷入口：长度由 strlen 得出，避免手写长度与字面量不同步。 */
    void FeedText(const char* json) { Feed(json, strlen(json), false); }
    /* 模拟传输状态变化。 */
    void FeedState(TransportState state) {
        if (on_state_change_ != nullptr) on_state_change_(state);
    }

    bool started = false;
    bool send_ok = true;
    std::string last_text;
    std::string last_binary;
    std::vector<std::string> sent_texts;   // 全部发送记录（握手计数断言用）
};

FakeTransport* g_transport = nullptr;          // 当前装配的替身（供用例驱动）
std::vector<int> g_sub_ids;                    // 本用例注册的订阅 id（收尾退订）
std::vector<int> g_provider_tokens;            // 本用例注册的握手 provider token（收尾移除）

/* 统计替身传输已发送文本中 hello 信封的条数。 */
int count_hello_sent(void) {
    int n = 0;
    for (const std::string& text : g_transport->sent_texts) {
        if (text.find("\"type\":\"hello\"") != std::string::npos) ++n;
    }
    return n;
}

/* 注册握手 provider 并记录 token（收尾统一移除）。 */
int add_provider(MessageChannel::HelloProvider provider) {
    const int token = MessageChannel::Instance().AddHelloProvider(std::move(provider));
    if (token > 0) g_provider_tokens.push_back(token);
    return token;
}

/* 用例前置：复位通道（解装配 + 退订残留订阅 + 清会话标识 + 清握手态）。 */
void reset_channel(void) {
    MessageChannel::Instance().Stop();
    for (int id : g_sub_ids) {
        MessageChannel::Instance().Unsubscribe(id);
    }
    g_sub_ids.clear();
    for (int token : g_provider_tokens) {
        MessageChannel::Instance().RemoveHelloProvider(token);
    }
    g_provider_tokens.clear();
    MessageChannel::Instance().SetSessionId("");
    MessageChannel::Instance().SetOnBinary(nullptr);
    MessageChannel::Instance().SetOnHelloAck(nullptr);
    MessageChannel::Instance().SetHelloConfig(MessageChannel::HelloConfig{});
    g_transport = nullptr;
}

/* 装配一个替身传输并返回其指针。 */
FakeTransport* attach(void) {
    auto transport = std::make_unique<FakeTransport>();
    FakeTransport* raw = transport.get();
    MessageChannel::Instance().Start(std::move(transport));
    g_transport = raw;
    return raw;
}

int subscribe(const std::string& type, MessageChannel::MessageHandler handler) {
    const int id = MessageChannel::Instance().Subscribe(type, std::move(handler));
    if (id > 0) g_sub_ids.push_back(id);
    return id;
}

/* 记录型处理器：统计收到次数与最近一次内容。 */
struct Recorder {
    int count = 0;
    std::string last_type;
    std::string last_payload;
    MessageChannel::MessageHandler handler() {
        return [this](const IncomingMessage& msg) {
            ++count;
            last_type = msg.type;
            last_payload = msg.payload;
        };
    }
};

// ① AC-10 ①：同一 type 的两个订阅者均收到一份（值拷贝，字段一致）。
void multi_subscribers_same_type(void) {
    reset_channel();
    attach();
    Recorder a;
    Recorder b;
    subscribe("tts", a.handler());
    subscribe("tts", b.handler());

    g_transport->FeedText(R"({"type":"tts","payload":{"state":"start"}})");

    TEST_ASSERT_EQUAL_INT(1, a.count);
    TEST_ASSERT_EQUAL_INT(1, b.count);
    TEST_ASSERT_EQUAL_STRING("tts", a.last_type.c_str());
    TEST_ASSERT_EQUAL_STRING(R"({"state":"start"})", a.last_payload.c_str());
    TEST_ASSERT_EQUAL_STRING(a.last_payload.c_str(), b.last_payload.c_str());
}

// ② AC-10 ②：不同 type 的订阅者互不串扰。
void different_types_isolated(void) {
    reset_channel();
    attach();
    Recorder tts;
    Recorder llm;
    subscribe("tts", tts.handler());
    subscribe("llm", llm.handler());

    g_transport->FeedText(R"({"type":"tts","payload":{"state":"stop"}})");
    TEST_ASSERT_EQUAL_INT(1, tts.count);
    TEST_ASSERT_EQUAL_INT(0, llm.count);

    g_transport->FeedText(R"({"type":"llm","payload":{"emotion":"sad"}})");
    TEST_ASSERT_EQUAL_INT(1, tts.count);
    TEST_ASSERT_EQUAL_INT(1, llm.count);
    TEST_ASSERT_EQUAL_STRING(R"({"emotion":"sad"})", llm.last_payload.c_str());
}

// ③ AC-10 ③：无订阅者的 type 不分发、不崩溃（后续有订阅者的 type 仍正常）。
void no_subscriber_ignored(void) {
    reset_channel();
    attach();
    Recorder tts;
    subscribe("tts", tts.handler());

    // 无订阅者：安全忽略
    g_transport->FeedText(R"({"type":"stt","payload":{"text":"hi"}})");
    TEST_ASSERT_EQUAL_INT(0, tts.count);
    // 不可解析的 JSON：安全忽略
    g_transport->FeedText(R"({"foo":1})");
    TEST_ASSERT_EQUAL_INT(0, tts.count);
    // 仍有订阅者的 type 正常
    g_transport->FeedText(R"({"type":"tts","payload":{"state":"start"}})");
    TEST_ASSERT_EQUAL_INT(1, tts.count);
}

// ④ AC-10 ④：退订后不再收到；退订 id 无效时无副作用。
void unsubscribe_stops_delivery(void) {
    reset_channel();
    attach();
    Recorder a;
    Recorder b;
    const int id_a = subscribe("tts", a.handler());
    subscribe("tts", b.handler());

    MessageChannel::Instance().Unsubscribe(id_a);
    g_sub_ids.erase(g_sub_ids.begin());   // 已退订，收尾不再重复退订

    g_transport->FeedText(R"({"type":"tts","payload":{"state":"start"}})");
    TEST_ASSERT_EQUAL_INT(0, a.count);
    TEST_ASSERT_EQUAL_INT(1, b.count);

    MessageChannel::Instance().Unsubscribe(0);    // 无效 id
    MessageChannel::Instance().Unsubscribe(9999);
    TEST_ASSERT_EQUAL_INT(1, b.count);
}

// ⑤ AC-10 ⑤：未装配传输时 Send / SendBinary 安全失败。
void send_fails_without_transport(void) {
    reset_channel();   // 未 attach：通道无传输
    TEST_ASSERT_FALSE(MessageChannel::Instance().Send("listen", R"({"state":"stop"})"));
    TEST_ASSERT_FALSE(MessageChannel::Instance().SendBinary("\x01\x02", 2));
    // 空 type / 空回调不可订阅
    TEST_ASSERT_EQUAL_INT(0, MessageChannel::Instance().Subscribe("", [](const IncomingMessage&) {}));
    TEST_ASSERT_EQUAL_INT(0, MessageChannel::Instance().Subscribe("tts", nullptr));
}

// ⑥ AC-8：Send 经传输发出的是**信封**，且会话标识自动携带。
void send_uses_envelope_with_session_id(void) {
    reset_channel();
    FakeTransport* transport = attach();
    MessageChannel::Instance().SetSessionId("sid-1");

    TEST_ASSERT_TRUE(MessageChannel::Instance().Send("listen", R"({"state":"start","mode":"auto"})"));
    TEST_ASSERT_EQUAL_STRING(
        R"({"session_id":"sid-1","type":"listen","payload":{"state":"start","mode":"auto"}})",
        transport->last_text.c_str());

    // SendBinary 不封信封：原样透传。
    TEST_ASSERT_TRUE(MessageChannel::Instance().SendBinary("\x01\x02\x03", 3));
    TEST_ASSERT_EQUAL_INT(3, static_cast<int>(transport->last_binary.size()));
    TEST_ASSERT_EQUAL_CHAR(0x03, transport->last_binary[2]);
}

// ⑦ AC-9：二进制帧原样转交二进制消费者；文本不触发该回调。
void binary_forwarded_as_is(void) {
    reset_channel();
    attach();
    int binary_calls = 0;
    std::string binary_data;
    MessageChannel::Instance().SetOnBinary([&](const char* data, size_t len) {
        ++binary_calls;
        binary_data.assign(data, len);
    });

    g_transport->Feed("\x10\x11\x12", 3, true);
    TEST_ASSERT_EQUAL_INT(1, binary_calls);
    TEST_ASSERT_EQUAL_INT(3, static_cast<int>(binary_data.size()));
    TEST_ASSERT_EQUAL_CHAR(0x12, binary_data[2]);

    g_transport->FeedText(R"({"type":"tts","payload":{}})");
    TEST_ASSERT_EQUAL_INT(1, binary_calls);   // 文本不触发二进制回调
}

// ⑧ 装配幂等：重复 Start 只保留最后一个传输（不叠加监听）。
void start_is_idempotent(void) {
    reset_channel();
    FakeTransport* first = attach();
    FakeTransport* second = attach();
    TEST_ASSERT_FALSE(first->started);    // 旧传输已被 Stop
    TEST_ASSERT_TRUE(second->started);
    TEST_ASSERT_TRUE(MessageChannel::Instance().Send("ping", "{}"));
    TEST_ASSERT_GREATER_THAN_size_t(0, second->last_text.size());   // 新传输收到
    TEST_ASSERT_TRUE(first->last_text.empty());                     // 旧传输不再收到
}

// ⑨ 状态回调转发（协议层据此发起协商）。
void state_forwarded(void) {
    reset_channel();
    attach();
    int calls = 0;
    TransportState last = TransportState::kDisconnected;
    MessageChannel::Instance().SetOnStateChange([&](TransportState s) {
        ++calls;
        last = s;
    });
    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, calls);
    TEST_ASSERT_TRUE(last == TransportState::kConnected);
    MessageChannel::Instance().SetOnStateChange(nullptr);
}

// ⑩ AC-22：连接建立即发握手，不经应用层触发（不注册任何状态回调、不调任何协议层方法）。
void hello_sent_on_connected_without_app_trigger(void) {
    reset_channel();
    attach();
    MessageChannel::HelloConfig cfg;
    cfg.protocol_version = 1;
    cfg.sample_rate = 16000;
    cfg.channels = 1;
    cfg.frame_duration = 60;
    MessageChannel::Instance().SetHelloConfig(cfg);

    g_transport->FeedState(TransportState::kConnected);   // 唯一触发源

    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());
    const std::string& hello = g_transport->sent_texts.back();
    // 外层信封三字段
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"({"session_id":"","type":"hello","payload":{)"));
    // payload 基础字段（取值等于注入的 HelloConfig）
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("version":1)"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("transport":"websocket")"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("format":"opus")"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("sample_rate":16000)"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("channels":1)"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("frame_duration":60)"));
    // 未装配传输时 SendHello 安全失败（不崩溃）
    reset_channel();
    TEST_ASSERT_FALSE(MessageChannel::Instance().SendHello());
}

// ⑪ AC-23：每条连接恰好一次；重连即重协商；连续 kConnected 不重复。
void hello_once_per_connection(void) {
    reset_channel();
    attach();

    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());

    // 无断开的重复 kConnected：不重复协商（幂等）
    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());

    // 断开后重连：重新协商
    g_transport->FeedState(TransportState::kDisconnected);
    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(2, count_hello_sent());
}

// ⑫ AC-24：载荷多源注入与缺席容错。
void hello_providers_injected_and_tolerated(void) {
    reset_channel();
    attach();

    // 两个 provider：features 与 mcp_tools
    TEST_ASSERT_TRUE(add_provider([]() { return R"({"features":{"mcp":true,"aec":false}})"; }) > 0);
    int tools_token = add_provider([]() { return R"({"mcp_tools":[{"name":"self.ping"}]})"; });
    TEST_ASSERT_TRUE(tools_token > 0);

    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());
    std::string hello = g_transport->sent_texts.back();
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("features":{"mcp":true,"aec":false})"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("mcp_tools":[{"name":"self.ping"}])"));

    // 移除 tools provider（等价返回空串的缺席场景）：报文仍成立且不含 mcp_tools
    reset_channel();
    attach();
    add_provider([]() { return R"({"features":{"mcp":true,"aec":false}})"; });
    add_provider([]() -> std::string { return std::string(); });   // 缺席
    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());
    hello = g_transport->sent_texts.back();
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("features":{"mcp":true,"aec":false})"));
    TEST_ASSERT_NULL(strstr(hello.c_str(), "mcp_tools"));
    // JSON 仍可解析（括号配对、无悬挂逗号）：以朴素括号配对校验
    int braces = 0;
    for (char c : hello) braces += (c == '{') - (c == '}');
    TEST_ASSERT_EQUAL_INT(0, braces);

    // 无 provider：仅基础字段
    reset_channel();
    attach();
    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());
    hello = g_transport->sent_texts.back();
    TEST_ASSERT_NULL(strstr(hello.c_str(), "features"));
    TEST_ASSERT_NOT_NULL(strstr(hello.c_str(), R"("version":1)"));

    // provider 产出非法片段（非完整 JSON 对象）：按缺席处理，握手仍成功发出
    reset_channel();
    attach();
    add_provider([]() -> std::string { return "not-a-json-fragment"; });
    g_transport->FeedState(TransportState::kConnected);
    TEST_ASSERT_EQUAL_INT(1, count_hello_sent());
}

// ⑬ AC-25：握手响应在通道层闭环（双模解析 + 保留类型不再分发给业务订阅者）。
void hello_ack_closes_loop_in_channel(void) {
    reset_channel();
    attach();

    int ack_calls = 0;
    std::string last_ack;
    MessageChannel::Instance().SetOnHelloAck([&](const std::string& hello_json) {
        ++ack_calls;
        last_ack = hello_json;
    });

    // 旧平铺格式（服务端当前回包形态）
    g_transport->FeedText(
        R"({"type":"hello","version":1,"transport":"websocket","audio_params":{"format":"opus","sample_rate":16000,"channels":1,"frame_duration":60},"session_id":"s-1"})");
    TEST_ASSERT_EQUAL_INT(1, ack_calls);
    TEST_ASSERT_NOT_NULL(strstr(last_ack.c_str(), "s-1"));
    TEST_ASSERT_EQUAL_STRING("s-1", MessageChannel::Instance().session_id().c_str());

    // 新格式（payload 对象）
    g_transport->FeedText(R"({"type":"hello","payload":{"session_id":"s-2","audio_params":{"sample_rate":24000}}})");
    TEST_ASSERT_EQUAL_INT(2, ack_calls);
    TEST_ASSERT_EQUAL_STRING("s-2", MessageChannel::Instance().session_id().c_str());

    // 保留类型：业务订阅者不再直接收到 hello
    Recorder hello_sub;
    subscribe("hello", hello_sub.handler());
    g_transport->FeedText(
        R"({"type":"hello","version":1,"session_id":"s-3"})");
    TEST_ASSERT_EQUAL_INT(0, hello_sub.count);          // 不向业务分发
    TEST_ASSERT_EQUAL_INT(3, ack_calls);                // 但通道已消化
    TEST_ASSERT_EQUAL_STRING("s-3", MessageChannel::Instance().session_id().c_str());
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(multi_subscribers_same_type);
    RUN_TEST(different_types_isolated);
    RUN_TEST(no_subscriber_ignored);
    RUN_TEST(unsubscribe_stops_delivery);
    RUN_TEST(send_fails_without_transport);
    RUN_TEST(send_uses_envelope_with_session_id);
    RUN_TEST(binary_forwarded_as_is);
    RUN_TEST(start_is_idempotent);
    RUN_TEST(state_forwarded);
    RUN_TEST(hello_sent_on_connected_without_app_trigger);
    RUN_TEST(hello_once_per_connection);
    RUN_TEST(hello_providers_injected_and_tolerated);
    RUN_TEST(hello_ack_closes_loop_in_channel);
    return UNITY_END();
}
