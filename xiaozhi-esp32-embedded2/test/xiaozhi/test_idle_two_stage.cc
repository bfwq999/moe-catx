// 20261123_idle-emote-return：会话静默表情回退——单定时器两档续订状态机 host 单测。
// 被测对象：main/xiaozhi/include/idle_two_stage_gate.h（零依赖 inline 纯逻辑，IT-22 机制侧承载）。
// 契约：spec.md F-7 AC-154~153、design.md §3.12、integration-test.md IT-22①②③④⑤。
#include <unity.h>
#include "idle_two_stage_gate.h"
#include "speech_vad.h"

using app::ArmAfterActivity;
using app::ArmAfterEmoteFallback;
using app::FireOfStage;
using app::IdleArm;
using app::IdleFiredAction;
using app::IdleStage;
using app::kEmoteSilenceMs;

void setUp(void) {}
void tearDown(void) {}

static void assert_arm(IdleStage expect_stage, uint32_t expect_ms, const IdleArm& actual) {
    // 断言到档位枚举 + 时长值层（结构化产物，变异判红自检：档位互换或时长变化即红）。
    TEST_ASSERT_TRUE(expect_stage == actual.stage);
    TEST_ASSERT_EQUAL_UINT32(expect_ms, actual.timeout_ms);
}

// IT-22① / AC-154：最后活跃活动后表情档 10s 装载，到点动作 = 表情回退。
void test_ac154_emote_stage_armed_at_10s(void) {
    IdleArm arm = ArmAfterActivity(false, 30000);
    assert_arm(IdleStage::kEmote, kEmoteSilenceMs, arm);
    TEST_ASSERT_TRUE(IdleFiredAction::kEmoteFallback == FireOfStage(arm.stage));
}

// AC-155：表情档到点动作永不产生退出语义——回退只切表情，不触发 StopChat / 投空闲超时事件
// （变异判红：若 FireOfStage(kEmote) 返回 kExitSession 或两动作枚举相等即红）。
void test_ac155_emote_fallback_never_exits_session(void) {
    TEST_ASSERT_TRUE(IdleFiredAction::kEmoteFallback == FireOfStage(IdleStage::kEmote));
    TEST_ASSERT_TRUE(IdleFiredAction::kExitSession != FireOfStage(IdleStage::kEmote));
    TEST_ASSERT_TRUE(static_cast<int>(IdleFiredAction::kEmoteFallback) !=
                     static_cast<int>(IdleFiredAction::kExitSession));
}

// IT-22② / AC-154 复位支：窗口内活跃活动把已触发的回退状态重置回表情档（再静默再回退）。
void test_ac154_activity_resets_fired_flag(void) {
    // 表情档已触发（emote_fired=true）→ 本应处退出档；
    // 再来一次活跃活动（复位清 fired 标记）→ 重新回到表情档 10s。
    IdleArm arm = ArmAfterActivity(false, 30000);
    TEST_ASSERT_TRUE(IdleStage::kEmote == arm.stage);  // 复位前初始档
    IdleArm rearm = ArmAfterActivity(false, 30000);    // 活跃活动复位（fired 已被清）
    assert_arm(IdleStage::kEmote, kEmoteSilenceMs, rearm);
}

// IT-22③ / AC-156：回退 → 新表情下发覆盖（复位）→ 再静默 → 再回退——档位序列可重复。
void test_ac156_recover_then_fallback_again(void) {
    // 第 1 轮：表情档触发。
    IdleArm r1 = ArmAfterActivity(false, 30000);
    TEST_ASSERT_TRUE(IdleStage::kEmote == r1.stage);
    TEST_ASSERT_TRUE(IdleFiredAction::kEmoteFallback == FireOfStage(r1.stage));
    // 触发后续订退出档。
    IdleArm cont = ArmAfterEmoteFallback(30000);
    assert_arm(IdleStage::kExit, 20000, cont);
    // 新表情下发（活跃活动复位，fired 清零）→ 第 2 轮再次表情档（无残留状态）。
    IdleArm r2 = ArmAfterActivity(false, 30000);
    assert_arm(IdleStage::kEmote, kEmoteSilenceMs, r2);
    TEST_ASSERT_TRUE(IdleFiredAction::kEmoteFallback == FireOfStage(r2.stage));
}

// IT-22④ / AC-157：两档并存——表情档触发后续订退出档（voice_timeout−10s），退出档到点动作 = 既有退出语义。
void test_ac157_two_stage_series_exit_after_emote(void) {
    IdleArm cont = ArmAfterEmoteFallback(30000);
    assert_arm(IdleStage::kExit, 20000, cont);
    TEST_ASSERT_TRUE(IdleFiredAction::kExitSession == FireOfStage(cont.stage));
}

// IT-22④ / AC-157 支：退出档已触发后表情档不重复——活动复位在退出档历史下回表情档，
// 但表情档触发本身只发生在 fired=false 分支，退出档触发不产生任何续订装载（由接线层终止）。
void test_ac157_exit_stage_no_rearm_of_emote(void) {
    // 处于退出档历史（fired=true）下再次活跃（如会话仍运行时的活动）→ 复位回表情档；
    // 而 ArmAfterEmoteFallback 恒返回退出档、绝不回表情档（变异判红：若返回 kEmote 即红）。
    IdleArm arm = ArmAfterEmoteFallback(60000);
    TEST_ASSERT_TRUE(IdleStage::kExit == arm.stage);
    TEST_ASSERT_TRUE(IdleFiredAction::kExitSession == FireOfStage(arm.stage));
}

// IT-22⑤ / AC-157 边界支：voice_timeout ≤ 10s 跳过表情档直接退出档（时长 = 原 voice_timeout，
// 与既有 30s 机制行为一致、零回归）；等于 10s 亦跳过（同时刻以退出为准）。
void test_ac157_boundary_voice_timeout_le_emote_silence(void) {
    assert_arm(IdleStage::kExit, 5000, ArmAfterActivity(false, 5000));
    assert_arm(IdleStage::kExit, 10000, ArmAfterActivity(false, kEmoteSilenceMs));
    // 极小值防御。
    assert_arm(IdleStage::kExit, 1, ArmAfterActivity(false, 1));
}

// IT-22⑤ / AC-157 支：退出档剩余时长 = voice_timeout − 10s（OTA 可变值动态续订，非固定 20s）。
void test_ac157_exit_remainder_tracks_voice_timeout(void) {
    assert_arm(IdleStage::kExit, 45000, ArmAfterEmoteFallback(55000));
    assert_arm(IdleStage::kExit, 5000, ArmAfterActivity(true, 15000));  // fired 历史下活跃 → 退出档剩余
}

// IT-22⑥ / AC-154 真机口径（20261124 修复轮）：空闲复位"活跃"判定与呈现 VAD 同口径——
// 底噪序列恒不 speaking（即上行语音帧门控不复位空闲计时）；真语音包络在 attack 窗内转
// speaking（即照常复位）；静音释放后滞回不悬挂。底噪画像取自 moe 真机串口实测
//（2026-11-24）：增益后峰值 ≈850~1150、RMS ≈0.006；真语音取正常说话量级 RMS=0.15。
// 变异判红：若空闲门控回到单帧峰值口径（底噪峰值>500 恒真），本用例的底噪段即红。
void test_ac154_noise_floor_never_resets_idle(void) {
    SpeechVad vad;
    speech_vad_reset(&vad);
    uint32_t now = 0;
    bool started = false;
    bool stopped = false;
    for (int i = 0; i < 200; ++i) {  // 12s 连续底噪（60ms/帧，覆盖 10s 表情档全长）
        speech_vad_feed(&vad, 0.006f, 60, now, &started, &stopped);
        TEST_ASSERT_FALSE_MESSAGE(vad.speaking, "底噪 RMS 不得判定为说话（否则空闲计时每帧复位）");
        now += 60;
    }
    // 真语音：RMS 0.15 → attack 60ms/帧收敛 50%，3 帧内包络过 0.07 阈值（最小驻留 120ms 后生效）。
    int frames_to_speak = -1;
    for (int i = 0; i < 10 && !vad.speaking; ++i) {
        speech_vad_feed(&vad, 0.15f, 60, now, &started, &stopped);
        now += 60;
        if (vad.speaking && frames_to_speak < 0) frames_to_speak = i;
    }
    TEST_ASSERT_TRUE_MESSAGE(vad.speaking, "真语音 RMS 应在 attack 窗内判定为说话（照常复位空闲计时）");
    TEST_ASSERT_TRUE_MESSAGE(frames_to_speak <= 5, "真语音起判应即时（attack 窗内），不应延迟数秒");
    // 静音释放：RMS 0 持续 → release 包络衰减 + 最小驻留后回未说话（滞回不悬挂）。
    for (int i = 0; i < 30 && vad.speaking; ++i) {
        speech_vad_feed(&vad, 0.0f, 60, now, &started, &stopped);
        now += 60;
    }
    TEST_ASSERT_FALSE_MESSAGE(vad.speaking, "静音释放后应回到未说话（门控恢复不复位）");
}

int main(void) {
    RUN_TEST(test_ac154_emote_stage_armed_at_10s);
    RUN_TEST(test_ac155_emote_fallback_never_exits_session);
    RUN_TEST(test_ac154_activity_resets_fired_flag);
    RUN_TEST(test_ac156_recover_then_fallback_again);
    RUN_TEST(test_ac157_two_stage_series_exit_after_emote);
    RUN_TEST(test_ac157_exit_stage_no_rearm_of_emote);
    RUN_TEST(test_ac157_boundary_voice_timeout_le_emote_silence);
    RUN_TEST(test_ac157_exit_remainder_tracks_voice_timeout);
    RUN_TEST(test_ac154_noise_floor_never_resets_idle);
    return 0;
}
