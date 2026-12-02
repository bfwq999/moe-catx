// test_music_playback_signal.cc — music_playback 信令解析纯逻辑 host UT
// （music-playback T-5，data-model.md §1 信令字段表 + embedded2-api C-2）。
//
// 覆盖（测试名带 AC 号，grep 'AC-1'/'AC-2' 可定位）：
//   AC-2/AC-11：start 信令（state=start + track）解析为进入动作，曲目呈现名 UTF-8 原样保留；
//   AC-2：信令类型键 = "music_playback"（与睡眠音乐 "music" 类型互不命中，C-2 兼容策略）；
//   AC-12：stop 信令（state=stop + reason 四枚举）解析为退出动作，reason 映射逐枚举锁定；
//   AC-14：畸形/缺字段信令安全忽略（valid=false）——设备侧消费层据此丢弃，不迁移不崩溃。
//
// 运行：host ctest（统一入口 test/run_all_host_tests.sh music_playback，无需 IDF 环境）。

#include "unity.h"

#include <cstdio>

#include "music_signal.h"

namespace {

// AC-2/AC-11（进入驱动）：start 信令 → kStart 动作 + track 原样保留（曲目呈现名为
// 文件名去扩展名，UTF-8 原样，data-model §1）——解析层产出是音乐应用投递 kMusicEnter
// 的唯一输入（AC-11 进入事件由该动作驱动）。
void test_AC2_start_with_track_parses_to_start_action(void) {
    const app::MusicSignal s = app::ParseMusicSignal(
        R"({"type":"music_playback","state":"start","track":"晴天","session_id":"sess-1"})");
    TEST_ASSERT_TRUE(s.valid);
    TEST_ASSERT_TRUE(s.action == app::MusicSignalAction::kStart);
    TEST_ASSERT_EQUAL_STRING("晴天", s.track.c_str());
}

// AC-2（C-2）：信令类型键逐字等于 "music_playback"（本组件专有类型，与睡眠音乐 "music" 互斥）。
void test_AC2_signaling_type_key_is_music_playback(void) {
    TEST_ASSERT_EQUAL_STRING("music_playback", app::kMusicPlaybackType);
}

// AC-2（错误语义，C-2）：start 缺必填字段 track → 整体无效，消费层安全忽略（不进入音乐态）。
void test_AC11_start_missing_track_is_ignored(void) {
    const app::MusicSignal s =
        app::ParseMusicSignal(R"({"type":"music_playback","state":"start"})");
    TEST_ASSERT_FALSE(s.valid);
}

// AC-2（错误语义）：start 的 track 为空串（必填字段畸形）→ 无效。
void test_AC11_start_empty_track_is_ignored(void) {
    const app::MusicSignal s = app::ParseMusicSignal(
        R"({"type":"music_playback","state":"start","track":""})");
    TEST_ASSERT_FALSE(s.valid);
}

// AC-12（退出 reason 四枚举，data-model §1）：finished / interrupted / replaced / error
// 逐枚举解析锁定——stop 信令 → kStop 动作 + reason 映射（退出事件与 reason 日志口径）。
void test_AC12_stop_four_reasons_parse_to_stop_action(void) {
    struct Case {
        const char* reason;
        app::MusicStopReason expect;
    };
    const Case cases[] = {
        {"finished", app::MusicStopReason::kFinished},
        {"interrupted", app::MusicStopReason::kInterrupted},
        {"replaced", app::MusicStopReason::kReplaced},
        {"error", app::MusicStopReason::kError},
    };
    for (const Case& c : cases) {
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      R"({"type":"music_playback","state":"stop","reason":"%s"})", c.reason);
        const app::MusicSignal s = app::ParseMusicSignal(buf);
        TEST_ASSERT_TRUE_MESSAGE(s.valid, c.reason);
        TEST_ASSERT_TRUE_MESSAGE(s.action == app::MusicSignalAction::kStop, c.reason);
        TEST_ASSERT_TRUE_MESSAGE(s.reason == c.expect, c.reason);
    }
}

// AC-12（边界）：stop 的 reason 取值超出四枚举（服务端前向扩展）→ 动作仍为 kStop 且
// reason 落 kUnknown（最小合理实现：stop 恒为退出驱动，不因未知 reason 拒识）。
void test_AC12_stop_unknown_reason_maps_unknown(void) {
    const app::MusicSignal s = app::ParseMusicSignal(
        R"({"type":"music_playback","state":"stop","reason":"future-reason"})");
    TEST_ASSERT_TRUE(s.valid);
    TEST_ASSERT_TRUE(s.action == app::MusicSignalAction::kStop);
    TEST_ASSERT_TRUE(s.reason == app::MusicStopReason::kUnknown);
}

// AC-12（错误语义）：stop 缺必填字段 reason → 无效（安全忽略，C-2）。
void test_AC12_stop_missing_reason_is_ignored(void) {
    const app::MusicSignal s =
        app::ParseMusicSignal(R"({"type":"music_playback","state":"stop"})");
    TEST_ASSERT_FALSE(s.valid);
}

// AC-14（容错，C-2 错误语义）：畸形 JSON / 缺 state / 未知 state / 空载荷 一律无效——
// 消费层按忽略处理并记日志，不迁移不崩溃（AC-14 状态隔离的入口面）。
void test_AC14_malformed_and_missing_state_ignored(void) {
    const app::MusicSignal broken = app::ParseMusicSignal("{\"state\":");  // 畸形 JSON
    TEST_ASSERT_FALSE(broken.valid);
    const app::MusicSignal no_state =
        app::ParseMusicSignal(R"({"type":"music_playback","track":"x"})");  // 缺 state
    TEST_ASSERT_FALSE(no_state.valid);
    const app::MusicSignal unknown_state = app::ParseMusicSignal(
        R"({"type":"music_playback","state":"pause","track":"x"})");  // 未知 state
    TEST_ASSERT_FALSE(unknown_state.valid);
    const app::MusicSignal empty = app::ParseMusicSignal("");  // 空载荷
    TEST_ASSERT_FALSE(empty.valid);
}

// AC-2（兼容）：多余字段不影响解析（前向兼容：服务端后续增字段不下线设备解析）。
void test_AC2_extra_fields_tolerated(void) {
    const app::MusicSignal s = app::ParseMusicSignal(
        R"({"type":"music_playback","state":"start","track":"a","session_id":"s","future":"v"})");
    TEST_ASSERT_TRUE(s.valid);
    TEST_ASSERT_TRUE(s.action == app::MusicSignalAction::kStart);
    TEST_ASSERT_EQUAL_STRING("a", s.track.c_str());
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC2_start_with_track_parses_to_start_action);
    RUN_TEST(test_AC2_signaling_type_key_is_music_playback);
    RUN_TEST(test_AC11_start_missing_track_is_ignored);
    RUN_TEST(test_AC11_start_empty_track_is_ignored);
    RUN_TEST(test_AC12_stop_four_reasons_parse_to_stop_action);
    RUN_TEST(test_AC12_stop_unknown_reason_maps_unknown);
    RUN_TEST(test_AC12_stop_missing_reason_is_ignored);
    RUN_TEST(test_AC14_malformed_and_missing_state_ignored);
    RUN_TEST(test_AC2_extra_fields_tolerated);
    return UNITY_END();
}
