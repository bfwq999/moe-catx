// 20261130_offline-wake-prompt：离线提示纯逻辑门控 host 单测。
// 被测对象：main/xiaozhi/include/offline_prompt_gate.h（零依赖 inline 纯逻辑，IT-29 机制侧承载）。
// 契约：spec.md F-28 AC-196~200、design.md §3.20、integration-test.md IP-29/IT-29。
// 20261201_offline-prompt-asset-ogg（AC-201）：资源口径由内嵌裸帧常量改为 assets 分区 ogg
// 文件——资源断言改读 main/assets/xiaozhi/network_unavailable.ogg（构建期脚本已断言
// 24kbps/60ms/尾部静音，host 档补容器结构与"无裸帧引用"静态断言）。
#include <unity.h>
#include "offline_prompt_gate.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// 工程根由测试 CMake 传入（xiaozhi-esp32-embedded2 目录）
#ifndef XZ_PROJ_ROOT
#define XZ_PROJ_ROOT "."
#endif

using app::offline_prompt_gate::ArmReturn;
using app::offline_prompt_gate::CanPreempt;
using app::offline_prompt_gate::kReturnTimeoutMs;
using app::offline_prompt_gate::Owner;
using app::offline_prompt_gate::ShouldArmOnFailure;
using app::offline_prompt_gate::ShouldArmOnPlaybackEnd;
using app::offline_prompt_gate::TryAcquire;

void setUp(void) {}
void tearDown(void) {}

// AC-201/AC-196：assets ogg 资产存在、≤8KB、OggS 容器合法、OpusHead pre_skip 合理
// （变异判红：资产缺失/超限/容器破坏/pre_skip 异常任一变化即红）。
void test_ac201_ogg_asset_valid(void) {
    const fs::path asset = fs::path(XZ_PROJ_ROOT) / "main/assets/xiaozhi/network_unavailable.ogg";
    TEST_ASSERT_TRUE_MESSAGE(fs::exists(asset), "assets ogg 资产缺失（先跑 make_offline_prompt.py --mode ogg）");
    const auto size = fs::file_size(asset);
    TEST_ASSERT_TRUE(size > 0);
    TEST_ASSERT_TRUE(size <= 8192);
    std::ifstream in(asset, std::ios::binary);
    std::vector<char> data(size);
    in.read(data.data(), static_cast<std::streamsize>(size));
    // OggS 页头魔数 + 首包 OpusHead（payload 起点 = 27 + n_segs）
    TEST_ASSERT_EQUAL_CHAR('O', data[0]);
    TEST_ASSERT_EQUAL_CHAR('g', data[1]);
    TEST_ASSERT_EQUAL_CHAR('g', data[2]);
    TEST_ASSERT_EQUAL_CHAR('S', data[3]);
    const size_t payload = 27 + static_cast<uint8_t>(data[26]);
    TEST_ASSERT_TRUE_MESSAGE(payload + 12 <= data.size() &&
                             std::string(data.data() + payload, 8) == "OpusHead",
                             "首包非 OpusHead：pre_skip 无法处理");
    // pre_skip（48kHz 域 LE）>0 且 ≤120ms（5760 样本）：保证 warm-up 丢弃口径成立
    const uint16_t pre_skip = static_cast<uint8_t>(data[payload + 10]) |
                              (static_cast<uint16_t>(data[payload + 11]) << 8);
    TEST_ASSERT_TRUE(pre_skip > 0);
    TEST_ASSERT_TRUE(pre_skip <= 5760);
}

// AC-201：固件源码不再引用裸帧常量资源（改文件方案后应零残留引用）。
void test_ac201_no_raw_frame_reference(void) {
    const fs::path app_src = fs::path(XZ_PROJ_ROOT) / "main/xiaozhi/xiaozhi_app.cc";
    TEST_ASSERT_TRUE(fs::exists(app_src));
    std::ifstream in(app_src);
    const std::string src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    TEST_ASSERT_EQUAL(std::string::npos, src.find("network_unavailable_prompt"));
    TEST_ASSERT_EQUAL(std::string::npos, src.find("kOpusFrames"));
    // 旧资源文件已物理删除
    TEST_ASSERT_FALSE(fs::exists(fs::path(XZ_PROJ_ROOT) / "main/xiaozhi/network_unavailable_prompt.cc"));
}

// AC-197：10s 定时器时长恒 10000ms，与 voice_timeout 无关（变异判红：改时长即红）。
void test_ac197_return_timeout_fixed_10s(void) {
    TEST_ASSERT_EQUAL_UINT32(10000, kReturnTimeoutMs);
    const auto arm = ArmReturn();
    TEST_ASSERT_EQUAL_UINT32(10000, arm.timeout_ms);
}

// AC-197：只在本地播报结束时装载；播报中(无占用) / 被 TTS 抢占后均不装载。
void test_ac197_arm_only_on_local_playback_end(void) {
    TEST_ASSERT_TRUE(ShouldArmOnPlaybackEnd(Owner::kLocalHint));
    TEST_ASSERT_FALSE(ShouldArmOnPlaybackEnd(Owner::kNone));
    TEST_ASSERT_FALSE(ShouldArmOnPlaybackEnd(Owner::kServerTts));
}

// AC-199：codec 占用互斥——同一时刻只有一路持有，第三方请求被拒。
void test_ac199_codec_owner_exclusive(void) {
    TEST_ASSERT_TRUE(TryAcquire(Owner::kNone, Owner::kLocalHint));
    TEST_ASSERT_TRUE(TryAcquire(Owner::kNone, Owner::kServerTts));
    TEST_ASSERT_FALSE(TryAcquire(Owner::kLocalHint, Owner::kServerTts));
    TEST_ASSERT_FALSE(TryAcquire(Owner::kServerTts, Owner::kLocalHint));
    TEST_ASSERT_TRUE(TryAcquire(Owner::kLocalHint, Owner::kLocalHint));  // 幂等
}

// AC-199：服务端 TTS 到达可抢占本地提示（须停播 + 取消定时器）。
void test_ac199_server_tts_preempts_local_hint(void) {
    TEST_ASSERT_TRUE(CanPreempt(Owner::kLocalHint, Owner::kServerTts));
    TEST_ASSERT_FALSE(CanPreempt(Owner::kServerTts, Owner::kLocalHint));
    TEST_ASSERT_FALSE(CanPreempt(Owner::kNone, Owner::kServerTts));
}

// AC-196 降级支 / AC-198：播放失败仍装载定时器，保证一定回钟表。
void test_ac196_failure_still_arms_return(void) {
    TEST_ASSERT_TRUE(ShouldArmOnFailure(true));
    TEST_ASSERT_FALSE(ShouldArmOnFailure(false));
}

int main(int argc, char** argv) {
    UNITY_BEGIN();
    RUN_TEST(test_ac201_ogg_asset_valid);
    RUN_TEST(test_ac201_no_raw_frame_reference);
    RUN_TEST(test_ac197_return_timeout_fixed_10s);
    RUN_TEST(test_ac197_arm_only_on_local_playback_end);
    RUN_TEST(test_ac199_codec_owner_exclusive);
    RUN_TEST(test_ac199_server_tts_preempts_local_hint);
    RUN_TEST(test_ac196_failure_still_arms_return);
    return UNITY_END();
}
