// test_audio_route_dispatch.cc — 下行语音按路由多播分发（specs/transport AC-16 / AC-17 / AC-19）。
//
// 覆盖：同一 route 多监听者各收一份、不同 route 不串扰、交错帧序列逐帧归位、
// 裸流（未协商）回落 route 0 兼容入口、无监听者安全丢弃、退订生效。
//
// 替身传输直接驱动收数回调，不连网（message_channel.cc 以 MSG_CHANNEL_HOST_BUILD 屏蔽 esp_log）。
// 通道为进程内单例：订阅与帧版本在 setUp() 中统一复位，避免用例间相互污染。
//
// 运行：ctest --test-dir <build> -R audio_route_dispatch --output-on-failure（host，秒级）

#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include "audio_route.h"
#include "message_channel.h"
#include "transport.h"

#include <unity.h>

using framework::message::AudioFrameVersion;
using framework::message::MessageChannel;
using framework::xiaozhi::Transport;

namespace {

// 替身传输：可直接驱动 on_data_ 模拟下行数据。
class FakeTransport : public Transport {
public:
    void Start() override { started = true; }
    void Stop() override { started = false; }
    bool SendText(const std::string& text) override {
        last_text = text;
        return true;
    }
    bool SendBinary(const void* data, size_t len) override {
        last_binary.assign(static_cast<const char*>(data), len);
        return true;
    }
    void Feed(const char* data, size_t len, bool binary) {
        if (on_data_ != nullptr) on_data_(data, len, binary);
    }
    bool started = false;
    std::string last_text;
    std::string last_binary;
};

FakeTransport* g_transport = nullptr;

// v3 帧：type(1)=0 | route(1) | payload_size(2,BE) | payload(N)
std::string MakeV3(uint8_t route, const std::string& payload) {
    std::string f;
    f.push_back(static_cast<char>(0));  // type = OPUS
    f.push_back(static_cast<char>(route));
    f.push_back(static_cast<char>((payload.size() >> 8) & 0xFF));
    f.push_back(static_cast<char>(payload.size() & 0xFF));
    f += payload;
    return f;
}

struct Received {
    uint8_t route = 0;
    std::string frame;
};

std::vector<Received> g_a;   // route 1 监听者甲（亦用于 route 3 用例）
std::vector<Received> g_b;   // route 1 监听者乙
std::vector<Received> g_c;   // route 2 监听者
std::string g_legacy;        // 既有单一二进制消费者（兼容入口）
std::vector<int> g_sub_ids;  // 本用例注册的订阅 id（setUp 统一清理）

}  // namespace

// Unity 在每个用例前调用：复位单例残留（订阅 / 兼容入口 / 帧版本）与用例记录。
extern "C" void setUp(void) {
    for (int id : g_sub_ids) {
        MessageChannel::Instance().UnsubscribeAudio(id);
    }
    g_sub_ids.clear();
    MessageChannel::Instance().SetOnBinary(nullptr);
    MessageChannel::Instance().SetAudioFrameVersion(AudioFrameVersion::kV3);
    g_a.clear();
    g_b.clear();
    g_c.clear();
    g_legacy.clear();
    g_transport = new FakeTransport();
    MessageChannel::Instance().Start(std::unique_ptr<Transport>(g_transport));
}

extern "C" void tearDown(void) {}

namespace {

// 注册一个语音监听者（订阅 id 记入 g_sub_ids，由 setUp 清理）。
int Subscribe(uint8_t route, std::vector<Received>& target) {
    const int id = MessageChannel::Instance().SubscribeAudio(
        route, [&target](const char* d, size_t len, uint8_t r) {
            target.push_back(Received{r, std::string(d, len)});
        });
    if (id > 0) g_sub_ids.push_back(id);
    return id;
}

// ① AC-16：同一 route 的两个监听者各收到一份（字节一致，整帧交付 design D4）。
void same_route_multicast(void) {
    const int id1 = Subscribe(1, g_a);
    const int id2 = Subscribe(1, g_b);
    TEST_ASSERT_TRUE(id1 > 0 && id2 > 0);

    const std::string frame = MakeV3(1, "xy");
    g_transport->Feed(frame.data(), frame.size(), true);

    TEST_ASSERT_EQUAL_size_t(1, g_a.size());
    TEST_ASSERT_EQUAL_size_t(1, g_b.size());
    TEST_ASSERT_EQUAL_UINT8(1, g_a[0].route);
    TEST_ASSERT_EQUAL_STRING(frame.c_str(), g_a[0].frame.c_str());
    TEST_ASSERT_EQUAL_STRING(frame.c_str(), g_b[0].frame.c_str());
    TEST_ASSERT_EQUAL_size_t(0, g_c.size());
}

// ② AC-16：不同 route 互不串扰。
void different_routes_isolated(void) {
    Subscribe(1, g_a);
    Subscribe(2, g_c);

    const std::string f1 = MakeV3(1, "aa");
    const std::string f2 = MakeV3(2, "bb");
    g_transport->Feed(f1.data(), f1.size(), true);
    g_transport->Feed(f2.data(), f2.size(), true);

    TEST_ASSERT_EQUAL_size_t(1, g_a.size());
    TEST_ASSERT_EQUAL_size_t(1, g_c.size());
    TEST_ASSERT_EQUAL_UINT8(1, g_a[0].route);
    TEST_ASSERT_EQUAL_UINT8(2, g_c[0].route);
    TEST_ASSERT_EQUAL_STRING(f1.c_str(), g_a[0].frame.c_str());
    TEST_ASSERT_EQUAL_STRING(f2.c_str(), g_c[0].frame.c_str());
}

// ③ AC-17①：交错序列 A/B/A/B 逐帧归位（各自收到属于自己的两帧，顺序正确）。
void interleaved_frames(void) {
    Subscribe(1, g_a);
    Subscribe(2, g_c);

    const std::string a1 = MakeV3(1, "a1");
    const std::string b1 = MakeV3(2, "b1");
    const std::string a2 = MakeV3(1, "a2");
    const std::string b2 = MakeV3(2, "b2");
    for (const std::string* f : {&a1, &b1, &a2, &b2}) {
        g_transport->Feed(f->data(), f->size(), true);
    }

    TEST_ASSERT_EQUAL_size_t(2, g_a.size());
    TEST_ASSERT_EQUAL_size_t(2, g_c.size());
    TEST_ASSERT_EQUAL_STRING(a1.c_str(), g_a[0].frame.c_str());
    TEST_ASSERT_EQUAL_STRING(a2.c_str(), g_a[1].frame.c_str());
    TEST_ASSERT_EQUAL_STRING(b1.c_str(), g_c[0].frame.c_str());
    TEST_ASSERT_EQUAL_STRING(b2.c_str(), g_c[1].frame.c_str());
}

// ④ AC-17②：裸流（未协商 / 老服务端）⇒ route 0；无音频订阅者时回落既有兼容入口。
void raw_fallback_legacy(void) {
    MessageChannel::Instance().SetAudioFrameVersion(AudioFrameVersion::kRaw);
    MessageChannel::Instance().SetOnBinary(
        [](const char* d, size_t len) { g_legacy.assign(d, len); });

    const std::string raw = "\x11\x22\x33";
    g_transport->Feed(raw.data(), raw.size(), true);

    TEST_ASSERT_EQUAL_STRING(raw.c_str(), g_legacy.c_str());  // 等价迁移前行为
    TEST_ASSERT_EQUAL_size_t(0, g_a.size());
}

// ⑤ AC-19①：无监听者 ⇒ 安全丢弃（不崩溃、不错投）；畸形帧同样丢弃。
void no_listener_dropped(void) {
    Subscribe(1, g_a);

    const std::string unknown = MakeV3(9, "zz");      // route 9 无人订阅
    std::string broken = MakeV3(1, "12345");          // 声明 5 字节
    broken.erase(4);                                  // 实给 1 字节 ⇒ 长度不足
    g_transport->Feed(unknown.data(), unknown.size(), true);
    g_transport->Feed(broken.data(), broken.size(), true);

    TEST_ASSERT_EQUAL_size_t(0, g_a.size());  // 未错投给 route 1
}

// ⑥ 退订生效：退订后不再收到。
void unsubscribe_stops_delivery(void) {
    const int id1 = Subscribe(3, g_a);
    const std::string frame = MakeV3(3, "q");
    g_transport->Feed(frame.data(), frame.size(), true);
    TEST_ASSERT_EQUAL_size_t(1, g_a.size());

    MessageChannel::Instance().UnsubscribeAudio(id1);
    g_transport->Feed(frame.data(), frame.size(), true);
    TEST_ASSERT_EQUAL_size_t(1, g_a.size());  // 退订后不再投递
}

}  // namespace

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(same_route_multicast);
    RUN_TEST(different_routes_isolated);
    RUN_TEST(interleaved_frames);
    RUN_TEST(raw_fallback_legacy);
    RUN_TEST(no_listener_dropped);
    RUN_TEST(unsubscribe_stops_delivery);
    return UNITY_END();
}
