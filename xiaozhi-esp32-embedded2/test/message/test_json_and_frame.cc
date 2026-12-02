// test_json_and_frame.cc — 验证「下行音频咔咔声」修复的关键链路（host，秒级）。
//
// 复现并锁死两个根因：
//   ① 协商 bug：服务端 hello 响应 audio_route 是布尔字面量 true，旧 JsonGetInt 仅认数字会漏判为 0
//     → frame_version_ 停在 kRaw → 带 4 字节 v3 帧头的音频被当裸流整帧喂解码器 → 咔咔声。
//     新 JsonGetBool 正确识别 true ⇒ frame_version_=kV3。
//   ② 剥帧：frame_version_=kV3 时，按 channel 交付的整帧（含 4 字节头）剥头取 opus 净荷，
//     与 XiaozhiProtocol::OnBinary 行为一致（design D4：协议层按协商版本自行解封）。
//
// 运行：
//   cmake -S test/message -B /tmp/msg_wire
//   cmake --build /tmp/msg_wire -j"$(nproc)"
//   ctest --test-dir /tmp/msg_wire -R json_and_frame --output-on-failure

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

#include "audio_route.h"
#include "json_util.h"

#include <unity.h>

using framework::message::AudioFrameVersion;
using framework::message::AudioFrameView;
using framework::message::ParseAudioFrame;
using framework::message::JsonGetBool;
using framework::message::JsonGetInt;

namespace {

// 服务端 build_audio_frame 的等价构造（type|route|payload_size(2,BE)|payload）。
std::vector<uint8_t> MakeServerFrame(uint8_t type, uint8_t route,
                                     const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> f;
    f.push_back(type);
    f.push_back(route);
    f.push_back(static_cast<uint8_t>((payload.size() >> 8) & 0xFF));
    f.push_back(static_cast<uint8_t>(payload.size() & 0xFF));
    f.insert(f.end(), payload.begin(), payload.end());
    return f;
}

// ① 新 JsonGetBool：布尔字面量 true/false 正确识别。
void json_get_bool_literal(void) {
    TEST_ASSERT_TRUE(JsonGetBool(R"({"audio_route":true})", "audio_route", false));
    TEST_ASSERT_FALSE(JsonGetBool(R"({"audio_route":false})", "audio_route", true));
}

// ② 新 JsonGetBool：数字形式（1/0）也兼容。
void json_get_bool_number(void) {
    TEST_ASSERT_TRUE(JsonGetBool(R"({"audio_route":1})", "audio_route", false));
    TEST_ASSERT_FALSE(JsonGetBool(R"({"audio_route":0})", "audio_route", true));
    // 缺字段 ⇒ 回退默认值
    TEST_ASSERT_TRUE(JsonGetBool(R"({"other":1})", "audio_route", true));
}

// ③ 旧 JsonGetInt 对布尔字面量的经典 bug：把 true 漏判为 0（即此导致 frame_version_ 停 kRaw）。
void json_get_int_boolean_misclassified(void) {
    // 这正是修复前的 ParseServerHello 写法：JsonGetInt(json, "audio_route", 0) != 0
    const int as_int = JsonGetInt(R"({"audio_route":true})", "audio_route", 0);
    TEST_ASSERT_EQUAL_INT(0, as_int);  // 旧实现确实得到 0
    // 用旧写法推导的 "audio_route" 布尔恒为 false ⇒ 协商帧格式停在 kRaw（bug）
    TEST_ASSERT_FALSE(as_int != 0);
}

// ④ 真实服务端 hello 响应：audio_route=true 协商出 kV3，且 audio_params 内 sample_rate 可被解析。
void negotiate_from_real_hello(void) {
    // 仿 xiaozhi-esp32-server 实际下发（audio_route 为布尔；audio_params 内嵌 sample_rate）。
    const std::string hello =
        R"({"audio_params":{"format":"opus","sample_rate":16000,"channels":1,)"
        R"("frame_duration":60},"audio_route":true,"session_id":"abc"})";

    // —— 协商帧格式（修复后路径）——
    const bool audio_route = JsonGetBool(hello, "audio_route", false);
    TEST_ASSERT_TRUE(audio_route);  // 修复后：true ⇒ frame_version_=kV3
    const AudioFrameVersion ver = audio_route ? AudioFrameVersion::kV3 : AudioFrameVersion::kRaw;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(AudioFrameVersion::kV3), static_cast<int>(ver));

    // —— 采样率解析（与 ParseServerHello 同款逻辑）——
    int sample_rate = JsonGetInt(hello, "sample_rate", -1);
    const size_t ap_pos = hello.find("\"audio_params\"");
    if (ap_pos != std::string::npos) {
        if (sample_rate <= 0) sample_rate = JsonGetInt(hello.substr(ap_pos), "sample_rate", -1);
    }
    TEST_ASSERT_EQUAL_INT(16000, sample_rate);  // QEMU 虚拟声卡需 16k，否则过载咔咔
}

// ⑤ 剥帧：frame_version_=kV3 时，按协商版本剥 4 字节头，得到干净 opus 净荷。
void strip_v3_header_yields_clean_opus(void) {
    const std::vector<uint8_t> opus = {0x78, 0x9A, 0xBC, 0xDE, 0x01, 0x23, 0x45, 0x67};
    const auto frame = MakeServerFrame(0, 0, opus);  // type=0(OPUS), route=0, 8 字节净荷
    AudioFrameView v;
    TEST_ASSERT_TRUE(
        ParseAudioFrame(reinterpret_cast<const char*>(frame.data()), frame.size(),
                        AudioFrameVersion::kV3, &v));
    TEST_ASSERT_EQUAL_UINT8(0, v.route_id);
    TEST_ASSERT_EQUAL_size_t(opus.size(), v.payload_size);
    TEST_ASSERT_EQUAL_UINT8(opus[0], v.payload[0]);
    TEST_ASSERT_EQUAL_UINT8(opus[7], v.payload[7]);
    // 净荷视图首地址必须位于帧头之后（4 字节），证明帧头已被剥除
    TEST_ASSERT_TRUE(v.payload == frame.data() + 4);
}

// ⑥ 端到端对比：修复后（协商 kV3）剥头得净荷；旧 bug（kRaw）整帧含头 → 喂解码器即咔咔。
//    此段逻辑 1:1 对应 XiaozhiProtocol::OnBinary 的分支选择（design D4）。
void onbinary_negotiated_vs_raw(void) {
    const std::vector<uint8_t> opus = {0x11, 0x22, 0x33, 0x44, 0x55};
    const auto frame = MakeServerFrame(0, 0, opus);

    // 修复后：audio_route=true ⇒ kV3 ⇒ OnBinary 剥头 ⇒ 干净 opus
    {
        const AudioFrameVersion ver = AudioFrameVersion::kV3;  // JsonGetBool(true) ⇒ kV3
        AudioFrameView v;
        TEST_ASSERT_TRUE(ParseAudioFrame(reinterpret_cast<const char*>(frame.data()),
                                         frame.size(), ver, &v));
        TEST_ASSERT_EQUAL_size_t(opus.size(), v.payload_size);
        TEST_ASSERT_EQUAL_UINT8(0x11, v.payload[0]);  // 首字节是 opus，而非帧头 0x00
    }

    // 旧 bug：audio_route 被漏判 ⇒ kRaw ⇒ OnBinary 整帧当裸流 ⇒ 首字节是帧头 0x00（非 opus）
    {
        const AudioFrameVersion ver = AudioFrameVersion::kRaw;
        AudioFrameView v;
        TEST_ASSERT_TRUE(ParseAudioFrame(reinterpret_cast<const char*>(frame.data()),
                                         frame.size(), ver, &v));
        TEST_ASSERT_EQUAL_size_t(frame.size(), v.payload_size);  // 含 4 字节头
        TEST_ASSERT_EQUAL_UINT8(0x00, v.payload[0]);  // 帧头 type 字节被当 opus ⇒ 噪声
    }
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(json_get_bool_literal);
    RUN_TEST(json_get_bool_number);
    RUN_TEST(json_get_int_boolean_misclassified);
    RUN_TEST(negotiate_from_real_hello);
    RUN_TEST(strip_v3_header_yields_clean_opus);
    RUN_TEST(onbinary_negotiated_vs_raw);
    return UNITY_END();
}
