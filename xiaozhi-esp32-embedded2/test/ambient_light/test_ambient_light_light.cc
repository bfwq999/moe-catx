// test_ambient_light_light.cc — 亮灯触发仲裁纯逻辑单测（20261106_split-device-settings 批 B3，T10；
// 20261122_user-brightness-two-dimensions 改写：亮灭与亮度两维度——氛围灯写入只更新亮度幅值、
// 不参与亮灭；会话中表情活跃时按新亮度重发缩放表情色，灯未点亮时零下发（not-lit））。
//
// 被测对象（零 ESP 依赖纯逻辑，与生产装配同一份代码）：
//   main/ambient_light/ambient_light_light.cc —— AmbientLightController / SessionOccupied / LightOutcome。
//
// 断言对齐 specs/ambient-light/specify/integration-test.md IP-2 断言①~⑥的仲裁决策侧
// （下发桩记录完整调用序列；跨装配链路由 IT-2 承接）。

#include <cstdint>
#include <vector>

#include <unity.h>
#include "ambient_light_light.h"
#include "app_states.h"   // app::kAiChatting / kClock / kIdle
#include "main_state.h"   // framework::MainState

void setUp(void) {}
void tearDown(void) {}

namespace {

using ambient_light::AmbientLightController;
using ambient_light::LightOutcome;
using ambient_light::Rgb;

// 下发桩：记录完整调用序列（AC-5 / IT-2⑤ 以序列断言，不以日志当证据）。
class StubSink : public ambient_light::AmbientLightSink {
public:
    ambient_light::LightOutcome SetRgb(int32_t r, int32_t g, int32_t b) override {
        calls.emplace_back(r, g, b);
        return succeed_ ? ambient_light::LightOutcome::kApplied : ambient_light::LightOutcome::kFailed;
    }

    struct Call {
        int32_t r, g, b;
        Call(int32_t rr, int32_t gg, int32_t bb) : r(rr), g(gg), b(bb) {}   // C++17 兼容
        bool operator==(const Call& o) const { return r == o.r && g == o.g && b == o.b; }
    };
    std::vector<Call> calls;
    bool succeed_ = true;
};

}  // namespace

// 亮度维度（不点灯）：非会话态写入 ⇒ 仅更新亮度幅值、零下发调用、回执 not-lit
// （亮灭由 chat 激活态决定，氛围灯写入不触发点灯）。
static void test_brightness_write_idle_no_push() {
    StubSink sink;
    AmbientLightController c(&sink);
    c.OnStateChanged(app::kIdle);
    TEST_ASSERT_EQUAL(LightOutcome::kNotLit, (int)c.OnAmbientWritten(Rgb{10, 20, 30}));
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());   // 灯未点亮：零下发
    TEST_ASSERT_EQUAL_INT(30, (int)c.brightness());      // 亮度幅值 = 三分量最大值
    TEST_ASSERT_TRUE((c.value() == Rgb{10, 20, 30}));    // 数值照常记录
}

// 亮度维度（会话中改亮度）：会话态 + 表情色活跃 ⇒ 写入亮度后按新亮度重发**当前表情色**
// （只改亮度不改颜色），回执为下发事实（applied）。
static void test_brightness_write_in_session_rescales_emotion() {
    StubSink sink;
    AmbientLightController c(&sink);
    c.OnStateChanged(app::kAiChatting);
    c.PushEmotion(Rgb{255, 205, 70});                     // HAPPY 满幅亮灯
    TEST_ASSERT_EQUAL_INT(1, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[0] == StubSink::Call{255, 205, 70}));
    TEST_ASSERT_EQUAL(LightOutcome::kApplied, (int)c.OnAmbientWritten(Rgb{100, 100, 100}));
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size());
    // 表情色峰值 255 缩放至 100：(255,205,70) → (100, 80, 27)，颜色比例不变
    TEST_ASSERT_TRUE((sink.calls[1] == StubSink::Call{100, 80, 27}));
}

// 亮度维度（会话中无表情）：会话态但表情色未活跃 ⇒ 灯未点亮，零下发、回执 not-lit。
static void test_brightness_write_in_session_without_emotion_no_push() {
    StubSink sink;
    AmbientLightController c(&sink);
    c.OnStateChanged(app::kAiChatting);
    TEST_ASSERT_EQUAL(LightOutcome::kNotLit, (int)c.OnAmbientWritten(Rgb{40, 50, 60}));
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
}

// AC-5①（判定表）：会话态判定仅 kAiChatting；kIdle / kClock / 一级 kRunning 均非会话态。
static void test_AC5_1_session_occupied_truth_table() {
    TEST_ASSERT_TRUE(ambient_light::SessionOccupied(app::kAiChatting));
    TEST_ASSERT_FALSE(ambient_light::SessionOccupied(app::kIdle));
    TEST_ASSERT_FALSE(ambient_light::SessionOccupied(app::kClock));
    TEST_ASSERT_FALSE(ambient_light::SessionOccupied(framework::MainState::kRunning));
}

// AC-5②（无灯板降级）：sink = nullptr（QEMU 虚拟板同口径）⇒ 数值链路照常、不阻断、不崩溃；
// 非会话态写入回执 not-lit（零下发）；会话态表情活跃时写入回执 no-lamp（下发尝试降级）。
static void test_AC5_2_no_lamp_skips_without_blocking() {
    AmbientLightController c(nullptr);
    TEST_ASSERT_EQUAL(LightOutcome::kNotLit, (int)c.OnAmbientWritten(Rgb{10, 20, 30}));
    c.OnStateChanged(app::kAiChatting);
    c.PushEmotion(Rgb{255, 205, 70});   // 表情缓存置位（TryPush ⇒ no-lamp，不崩溃）
    // 会话态 + 表情活跃：写入亮度尝试重发缩放表情色 ⇒ no-lamp（数值链路照常）
    TEST_ASSERT_EQUAL(LightOutcome::kNoLamp, (int)c.OnAmbientWritten(Rgb{1, 2, 3}));
    c.OnRestored(Rgb{9, 9, 9});    // 启动恢复：只恢复数值与亮度幅值，不亮灯
    c.OnStateChanged(app::kIdle);  // 切出灭灯路径同样降级（TryPush ⇒ no-lamp），不阻断
    TEST_ASSERT_TRUE((c.value() == Rgb{9, 9, 9}));
    TEST_ASSERT_EQUAL_INT(9, (int)c.brightness());
}

// AC-5④（驱动失败语义）：会话中改亮度下发失败 ⇒ 数值不受影响、可观察一次失败；不重试
// （后续非会话态切换无第二次调用）。
static void test_AC5_4_driver_failure_observable_once_no_retry() {
    StubSink sink;
    sink.succeed_ = false;
    AmbientLightController c(&sink);
    c.OnStateChanged(app::kAiChatting);
    c.PushEmotion(Rgb{255, 205, 70});   // 表情亮灯一次（也失败，但表情通道不判失败）
    TEST_ASSERT_EQUAL(LightOutcome::kFailed, (int)c.OnAmbientWritten(Rgb{7, 8, 9}));
    TEST_ASSERT_TRUE((c.value() == Rgb{7, 8, 9}));      // 数值不受影响
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size());   // 表情一次 + 亮度重发一次
    c.OnStateChanged(app::kClock);                      // 切出灭灯（不受 succeed_ 影响）
    TEST_ASSERT_EQUAL_INT(3, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[2] == StubSink::Call{0, 0, 0}));
}

// AC-5⑤（启动恢复不亮灯）：启动恢复只恢复数值与亮度幅值、**不产生任何 SetRgb 亮灯调用**
// （上电板级驱动已 clear 为灭）；恢复于会话态同样零下发，切出仅灭 (0,0,0) 恰一次。
static void test_AC5_5_restore_recovers_value_without_push() {
    StubSink sink;
    AmbientLightController c(&sink);
    c.OnStateChanged(app::kIdle);
    (void)c.OnAmbientWritten(Rgb{11, 22, 33});  // 非会话态写入：零下发（not-lit）
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    c.OnRestored(Rgb{44, 55, 66});              // 启动恢复：只恢复数值与亮度幅值，零下发
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    TEST_ASSERT_TRUE((c.value() == Rgb{44, 55, 66}));
    TEST_ASSERT_EQUAL_INT(66, (int)c.brightness());

    StubSink sink2;
    AmbientLightController c2(&sink2);
    c2.OnStateChanged(app::kAiChatting);
    c2.OnRestored(Rgb{7, 8, 9});                // 恢复于会话态：同样不亮灯
    TEST_ASSERT_EQUAL_INT(0, (int)sink2.calls.size());
    c2.OnStateChanged(app::kClock);             // 切出 ⇒ 灭 (0,0,0) 恰一次
    TEST_ASSERT_EQUAL_INT(1, (int)sink2.calls.size());
    TEST_ASSERT_TRUE((sink2.calls[0] == StubSink::Call{0, 0, 0}));
}

// AC-5⑤ / IP-2⑥（单写入者·仲裁单决策）：写入与状态切换交错 ⇒ 灯的每次颜色变化均为仲裁
// 单点的单次决策结果——下发桩序列恰为「切出灭灯 (0,0,0)」，无半决策/交错写帧；
// 亮度写入在非会话态零下发、在会话态（表情活跃）恰一次缩放重发。
static void test_AC5_5_interleaved_write_and_state_change_single_decision() {
    StubSink sink;
    AmbientLightController c(&sink);
    c.OnStateChanged(app::kIdle);
    (void)c.OnAmbientWritten(Rgb{1, 1, 1});     // 亮度写入（灯灭）：零下发
    c.OnStateChanged(app::kAiChatting);         // 进会话态（表情未活跃：零下发）
    (void)c.OnAmbientWritten(Rgb{2, 2, 2});     // 亮度写入（会话中无表情）：零下发
    TEST_ASSERT_EQUAL_INT(0, (int)sink.calls.size());
    c.PushEmotion(Rgb{255, 205, 70});           // 表情亮灯（满幅：用户亮度 2 无意义前值→已被 2 更新）
    // 用户亮度已更新为 2 ⇒ 表情按峰值 2 缩放：(255,205,70) → (2, 2, 1)（四舍五入）
    TEST_ASSERT_EQUAL_INT(1, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[0] == StubSink::Call{2, 2, 1}));
    c.OnStateChanged(app::kIdle);               // 决策：切出灭灯 (0,0,0) 恰一次
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size());
    TEST_ASSERT_TRUE((sink.calls[1] == StubSink::Call{0, 0, 0}));
    (void)c.OnAmbientWritten(Rgb{3, 3, 3});     // 亮度写入（非会话态）：零下发
    TEST_ASSERT_EQUAL_INT(2, (int)sink.calls.size());
}

// AC-5（回执标注文本）：四态标注与 DEC-6 口径一致（applied/not-lit/no-lamp/failed）。
static void test_AC5_outcome_labels() {
    TEST_ASSERT_EQUAL_STRING("applied", ambient_light::ToString(LightOutcome::kApplied));
    TEST_ASSERT_EQUAL_STRING("not-lit", ambient_light::ToString(LightOutcome::kNotLit));
    TEST_ASSERT_EQUAL_STRING("no-lamp", ambient_light::ToString(LightOutcome::kNoLamp));
    TEST_ASSERT_EQUAL_STRING("failed", ambient_light::ToString(LightOutcome::kFailed));
}

// 亮度幅值恢复边界：恢复全零值（从未写入 / 用户设灭）⇒ 亮度幅值回落满幅 255。
static void test_restore_zero_value_falls_back_full_brightness() {
    AmbientLightController c(nullptr);
    c.OnRestored(Rgb{0, 0, 0});
    TEST_ASSERT_EQUAL_INT(255, (int)c.brightness());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_brightness_write_idle_no_push);
    RUN_TEST(test_brightness_write_in_session_rescales_emotion);
    RUN_TEST(test_brightness_write_in_session_without_emotion_no_push);
    RUN_TEST(test_AC5_1_session_occupied_truth_table);
    RUN_TEST(test_AC5_2_no_lamp_skips_without_blocking);
    RUN_TEST(test_AC5_4_driver_failure_observable_once_no_retry);
    RUN_TEST(test_AC5_5_restore_recovers_value_without_push);
    RUN_TEST(test_AC5_5_interleaved_write_and_state_change_single_decision);
    RUN_TEST(test_AC5_outcome_labels);
    RUN_TEST(test_restore_zero_value_falls_back_full_brightness);
    return UNITY_END();
}
