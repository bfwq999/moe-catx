// test_audio_route.cc — 下行语音帧路由解析纯逻辑（specs/transport AC-17③ / AC-19②③）。
//
// 覆盖：v3 帧字段解析（type / route_id / payload_size 网络序）；route_id=0 默认语义；
// 裸流回落（无帧头 ⇒ route 0，等价既有单一消费者）；v2 帧 reserved 低位字节承载 route；
// 长度不足 / 非音频 type / 空指针等畸形输入安全拒绝（不越界读）。
//
// 运行：ctest --test-dir <build> -R audio_route --output-on-failure（host，秒级）

#include <cstdint>
#include <cstddef>
#include <vector>

#include "audio_route.h"

#include <unity.h>

using framework::message::AudioFrameVersion;
using framework::message::AudioFrameView;
using framework::message::ParseAudioFrame;

namespace {

// v3 帧布局：type(1) | route_id(1) | payload_size(2,BE) | payload(N)
std::vector<uint8_t> MakeV3(uint8_t type, uint8_t route, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> f;
    f.push_back(type);
    f.push_back(route);
    f.push_back(static_cast<uint8_t>((payload.size() >> 8) & 0xFF));
    f.push_back(static_cast<uint8_t>(payload.size() & 0xFF));
    f.insert(f.end(), payload.begin(), payload.end());
    return f;
}

// v2 帧布局：version(2) | type(2) | reserved(4，route 存最低字节) | timestamp(4) |
//            payload_size(4,BE) | payload(N)
std::vector<uint8_t> MakeV2(uint16_t version, uint16_t type, uint8_t route,
                            uint32_t timestamp, const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> f;
    f.push_back(static_cast<uint8_t>((version >> 8) & 0xFF));
    f.push_back(static_cast<uint8_t>(version & 0xFF));
    f.push_back(static_cast<uint8_t>((type >> 8) & 0xFF));
    f.push_back(static_cast<uint8_t>(type & 0xFF));
    f.push_back(0);
    f.push_back(0);
    f.push_back(0);
    f.push_back(route);  // reserved 最低字节
    for (int i = 3; i >= 0; --i) f.push_back(static_cast<uint8_t>((timestamp >> (8 * i)) & 0xFF));
    const uint32_t n = static_cast<uint32_t>(payload.size());
    for (int i = 3; i >= 0; --i) f.push_back(static_cast<uint8_t>((n >> (8 * i)) & 0xFF));
    f.insert(f.end(), payload.begin(), payload.end());
    return f;
}

bool Parse(const std::vector<uint8_t>& frame, AudioFrameVersion ver, AudioFrameView* out) {
    return ParseAudioFrame(reinterpret_cast<const char*>(frame.data()), frame.size(), ver, out);
}

// ① AC-17③：v3 帧字段解析正确（route / payload 边界）。
void v3_fields(void) {
    const std::vector<uint8_t> payload = {0xDE, 0xAD, 0xBE};
    const auto frame = MakeV3(0, 5, payload);
    AudioFrameView v;
    TEST_ASSERT_TRUE(Parse(frame, AudioFrameVersion::kV3, &v));
    TEST_ASSERT_EQUAL_UINT8(5, v.route_id);
    TEST_ASSERT_EQUAL_size_t(3, v.payload_size);
    TEST_ASSERT_EQUAL_UINT8(0xDE, v.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(0xAD, v.payload[1]);
    TEST_ASSERT_EQUAL_UINT8(0xBE, v.payload[2]);
}

// ② AC-17③：route_id=0 为默认（等价既有单一消费者）。
void v3_route_default(void) {
    const std::vector<uint8_t> payload = {0x01, 0x02};
    const auto frame = MakeV3(0, 0, payload);
    AudioFrameView v;
    TEST_ASSERT_TRUE(Parse(frame, AudioFrameVersion::kV3, &v));
    TEST_ASSERT_EQUAL_UINT8(0, v.route_id);
    TEST_ASSERT_EQUAL_size_t(2, v.payload_size);
}

// ③ AC-19②：长度不足 ⇒ 安全拒绝（不越界读）。
void v3_length_short(void) {
    const std::vector<uint8_t> payload = {0x01, 0x02, 0x03};
    auto frame = MakeV3(0, 1, payload);
    frame.pop_back();  // 声明 3 字节却只给 2 字节
    AudioFrameView v;
    TEST_ASSERT_FALSE(Parse(frame, AudioFrameVersion::kV3, &v));
}

// ④ AC-19②：非音频 type（1=JSON）⇒ 拒绝，不投给音频监听者。
void v3_json_type_rejected(void) {
    const auto frame = MakeV3(1, 3, {0x7B, 0x7D});
    AudioFrameView v;
    TEST_ASSERT_FALSE(Parse(frame, AudioFrameVersion::kV3, &v));
}

// ⑤ AC-14 / AC-17②：裸流（未协商 / 老服务端）⇒ route 0，整帧即 payload。
void raw_fallback(void) {
    const std::vector<uint8_t> frame = {0x11, 0x22, 0x33};
    AudioFrameView v;
    TEST_ASSERT_TRUE(Parse(frame, AudioFrameVersion::kRaw, &v));
    TEST_ASSERT_EQUAL_UINT8(0, v.route_id);
    TEST_ASSERT_EQUAL_size_t(3, v.payload_size);
    TEST_ASSERT_EQUAL_UINT8(0x11, v.payload[0]);
}

// ⑥ AC-17③：v2 帧 route 取 reserved 最低字节，payload_size 为大端。
void v2_route_low_byte(void) {
    const std::vector<uint8_t> payload = {0xAA, 0xBB};
    const auto frame = MakeV2(2, 0, 7, 1234, payload);
    AudioFrameView v;
    TEST_ASSERT_TRUE(Parse(frame, AudioFrameVersion::kV2, &v));
    TEST_ASSERT_EQUAL_UINT8(7, v.route_id);
    TEST_ASSERT_EQUAL_size_t(2, v.payload_size);
    TEST_ASSERT_EQUAL_UINT8(0xAA, v.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(0xBB, v.payload[1]);
}

// ⑦ AC-19②：v2 长度不足 ⇒ 安全拒绝。
void v2_length_short(void) {
    auto frame = MakeV2(2, 0, 1, 0, {0x01, 0x02});
    frame.pop_back();
    AudioFrameView v;
    TEST_ASSERT_FALSE(Parse(frame, AudioFrameVersion::kV2, &v));
}

// ⑧ AC-19②：空指针 / 零长度 ⇒ 安全拒绝，不崩溃。
void null_and_empty(void) {
    AudioFrameView v;
    TEST_ASSERT_FALSE(ParseAudioFrame(nullptr, 16, AudioFrameVersion::kV3, &v));
    TEST_ASSERT_FALSE(ParseAudioFrame("", 0, AudioFrameVersion::kV3, &v));
    TEST_ASSERT_FALSE(ParseAudioFrame("", 0, AudioFrameVersion::kRaw, &v));
    const auto frame = MakeV3(0, 2, {0x01});
    TEST_ASSERT_FALSE(ParseAudioFrame(reinterpret_cast<const char*>(frame.data()), frame.size(),
                                      AudioFrameVersion::kV3, nullptr));
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(v3_fields);
    RUN_TEST(v3_route_default);
    RUN_TEST(v3_length_short);
    RUN_TEST(v3_json_type_rejected);
    RUN_TEST(raw_fallback);
    RUN_TEST(v2_route_low_byte);
    RUN_TEST(v2_length_short);
    RUN_TEST(null_and_empty);
    return UNITY_END();
}
