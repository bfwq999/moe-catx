// test_music_playback_state.cc — 音乐播放二级态常量与路由值 host 纯逻辑 UT
// （music-playback T-5，embedded2-api C-1/C-2，AC-11 / AC-12 / AC-2 的可 host 化部分）。
//
// 覆盖（测试名带 AC 号，grep 'AC-1'/'AC-2' 可定位）：
//   AC-11 / AC-12 前提：kMusicPlaying = kUserStateBase + 7（扩展区续接既有 +0..+6）；
//   AC-11 / AC-12 前提：二级态常量与既有 7 个业务态两两互异（AppManager 注册键唯一）；
//   AC-11 日志锚点：app::ToString(kMusicPlaying) == "MusicPlaying"（IT-3 断言①的观测面）；
//   AC-2 路由隔离前提：kAudioRouteChatMusic = 3，与睡眠音乐路由值 2 互不命中（C-2 兼容策略）。
//
// 运行：host ctest（统一入口 test/run_all_host_tests.sh music_playback，无需 IDF 环境）。

#include "unity.h"

#include "app_states.h"
#include "music_routes.h"

#include "main_state.h"

// host 链接桩：app_states.cc 的 default 分支引用 framework::ToString(MainState)（真身落在
// framework/state/state_machine.cc，其依赖 IDF 外设头不可 host 编译）。本测试只断言业务态
// 名（default 分支不会被命中），桩返回固定串满足链接即可。
namespace framework {
const char* ToString(MainState s) {
    (void)s;
    return "Stub";
}
}  // namespace framework

namespace {

// AC-11/AC-12（前提，embedded2-api C-1）：音乐播放二级态取值 = kUserStateBase + 7，
// 续接既有二级态扩展区（kIdle=+0 .. kClock=+6）。
void test_AC11_music_playing_value_is_user_base_plus_7(void) {
    TEST_ASSERT_EQUAL_INT32(static_cast<int32_t>(framework::MainState::kUserStateBase) + 7,
                            static_cast<int32_t>(app::kMusicPlaying));
}

// AC-11/AC-12（前提）：音乐态是 kRunning 的二级态——运行一级态下才有效（C-1 迁移规则的
// 守卫前提：PrimaryStateOf(音乐态) == kRunning，WakeTargetState 运行态分支据此天然覆盖）。
void test_AC11_music_playing_is_running_substate(void) {
    TEST_ASSERT_TRUE(framework::IsRunningSubState(app::kMusicPlaying));
    TEST_ASSERT_TRUE(framework::PrimaryStateOf(app::kMusicPlaying) ==
                     framework::MainState::kRunning);
}

// AC-11/AC-12（前提）：音乐态与既有全部二级业务态互异——AppManager 注册键唯一，
// 注册音乐应用不得覆盖既有应用（C-1 兼容策略：扩展区追加、既有成员不变）。
void test_AC11_music_playing_distinct_from_existing_states(void) {
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kIdle);
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kAiChatting);
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kSleepMode);
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kOtaUpgrading);
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kAlarmRinging);
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kFactoryReset);
    TEST_ASSERT_FALSE(app::kMusicPlaying == app::kClock);
    // 退出落点（C-1：音乐态退出 → 钟表待机）即 kClock，与进入态 kMusicPlaying 互异已含于上式
    // ——两态同值会使迁移无观察面，故注册键唯一性即同时锁死退出落点的可观测性。
}

// AC-11（IT-3 断言①日志锚点）：业务态名解析为 "MusicPlaying"——QEMU e2e 以
// 「主轴状态变化 … -> MusicPlaying」为进入音乐态的观测锚点。
void test_AC11_music_playing_to_string(void) {
    TEST_ASSERT_EQUAL_STRING("MusicPlaying", app::ToString(app::kMusicPlaying));
}

// AC-2（路由隔离前提，C-2）：本组件音频路由值 = 3；与睡眠音乐路由值 2
// （main/sleep/include/sleep_audio.h kAudioRouteSleepMusic）取值互不命中——
// 同一通道按路由多播，两套管线互不误收（AC-2 服务端/设备端两侧共用的数值契约）。
void test_AC2_chat_music_route_value_is_3(void) {
    TEST_ASSERT_EQUAL_UINT8(3, static_cast<unsigned>(app::kAudioRouteChatMusic));
    TEST_ASSERT_TRUE(app::kAudioRouteChatMusic != 2);  // 睡眠音乐 route=2，写死互斥参照
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC11_music_playing_value_is_user_base_plus_7);
    RUN_TEST(test_AC11_music_playing_is_running_substate);
    RUN_TEST(test_AC11_music_playing_distinct_from_existing_states);
    RUN_TEST(test_AC11_music_playing_to_string);
    RUN_TEST(test_AC2_chat_music_route_value_is_3);
    return UNITY_END();
}
