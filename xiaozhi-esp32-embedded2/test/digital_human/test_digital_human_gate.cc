// test_digital_human_gate.cc — 开发期直入门控判定（AC-5 / T-UT5 相关 / AC-14）。
//
// host 纯逻辑测试：直接包含纯门控模块 digital_human_gate.h（仅依赖 framework::MainState
// 纯枚举与 app::kClock/kIdle/kAiChatting 纯 constexpr，无 RTOS / AppManager / 引擎依赖）。
// 覆盖：自动进入开关、运行界面 + 会话态接管集合（会话全程接管，2026-10-15）、非接管态交还、
// 边沿幂等、一级态不误触、会话全程不交还序列。
//
// 运行：ctest --test-dir <build> -R digital_human_gate --output-on-failure

#include "unity.h"

#include "digital_human_gate.h"

namespace {

using app::DigitalHumanGate;
using app::digital_human_gate;

// 开关开启 + 接管态集合 {kClock, kIdle, kAiChatting} + 未接管 → 进入接管（会话全程接管）。
void gate_auto_enter_running_and_session_states(void) {
    TEST_ASSERT_TRUE(digital_human_gate(true, app::kClock, false) == DigitalHumanGate::kEnter);
    TEST_ASSERT_TRUE(digital_human_gate(true, app::kIdle, false) == DigitalHumanGate::kEnter);
    TEST_ASSERT_TRUE(digital_human_gate(true, app::kAiChatting, false) == DigitalHumanGate::kEnter);
}

// 开关开启 + 非接管态（熄屏 / 低功耗 / 配网 / OTA / 告警 / 睡眠 …）+ 已接管 → 交还画面。
// 注：kAiChatting 自 2026-10-15 会话全程接管起不再交还，已移出本集合。
void gate_non_takeover_states_release(void) {
    const framework::MainState states[] = {
        framework::MainState::kBooting,
        framework::MainState::kProvisioning,
        framework::MainState::kScreenOff,
        framework::MainState::kDeviceBindingMode,
        framework::MainState::kLowPower,
        framework::MainState::kFault,
        framework::MainState::kPowerOff,
        app::kSleepMode,
        app::kOtaUpgrading,
        app::kAlarmRinging,
        app::kFactoryReset,
    };
    for (size_t i = 0; i < sizeof(states) / sizeof(states[0]); ++i) {
        TEST_ASSERT_TRUE(digital_human_gate(true, states[i], true) == DigitalHumanGate::kExit);
        // 未接管时同样不动作（边沿去重，避免重复交还）。
        TEST_ASSERT_TRUE(digital_human_gate(true, states[i], false) == DigitalHumanGate::kNoop);
    }
}

// 开关关闭 → 完全回到「仅 REPL 命令驱动」（恒不动作，双向）。
void gate_disabled_switch_never_acts(void) {
    TEST_ASSERT_TRUE(digital_human_gate(false, app::kClock, false) == DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(digital_human_gate(false, app::kIdle, true) == DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(digital_human_gate(false, app::kAiChatting, true) == DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(digital_human_gate(false, framework::MainState::kBooting, true) ==
                     DigitalHumanGate::kNoop);
}

// 边沿幂等：已在接管态集合 → 无动作（防止重复接管 / 重复交还）。
void gate_edges_are_idempotent(void) {
    TEST_ASSERT_TRUE(digital_human_gate(true, app::kClock, true) == DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(digital_human_gate(true, app::kIdle, true) == DigitalHumanGate::kNoop);
    // 会话态已接管时保持（会话全程接管，不重复 EnterDigitalHuman）。
    TEST_ASSERT_TRUE(digital_human_gate(true, app::kAiChatting, true) == DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(digital_human_gate(true, framework::MainState::kScreenOff, false) ==
                     DigitalHumanGate::kNoop);
}

// 一级 kRunning 本身不是二级运行界面态：迁移落点永远是二级态（默认 kClock），
// 裸 kRunning 不得触发进入（与 application.cc 原行为一致）。
void gate_framework_running_state_is_not_running_ui(void) {
    TEST_ASSERT_TRUE(digital_human_gate(true, framework::MainState::kRunning, false) ==
                     DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(digital_human_gate(true, framework::MainState::kRunning, true) ==
                     DigitalHumanGate::kExit);
}

// 会话全程接管序列仿真：开机 → 钟表（进入）→ 会话（**保持接管，不交还**）→ 待机（保持）
// → 回钟表（保持）→ 熄屏（交还）。验证 kClock→kAiChatting→kClock 全程 takeover 不变。
void gate_session_full_takeover_sequence(void) {
    bool takeover = false;
    auto step = [&takeover](framework::MainState to) {
        const DigitalHumanGate g = digital_human_gate(true, to, takeover);
        if (g == DigitalHumanGate::kEnter) takeover = true;
        if (g == DigitalHumanGate::kExit) takeover = false;
        return g;
    };
    TEST_ASSERT_TRUE(step(framework::MainState::kBooting) == DigitalHumanGate::kNoop);
    TEST_ASSERT_TRUE(step(app::kClock) == DigitalHumanGate::kEnter);      // 开机进钟表：自动呈现
    TEST_ASSERT_TRUE(step(app::kClock) == DigitalHumanGate::kNoop);       // 幂等
    TEST_ASSERT_TRUE(step(app::kAiChatting) == DigitalHumanGate::kNoop);  // wake 进会话：保持接管
    TEST_ASSERT_TRUE(takeover);                                           // 全程未交还
    TEST_ASSERT_TRUE(step(app::kIdle) == DigitalHumanGate::kNoop);        // 待机：保持接管
    TEST_ASSERT_TRUE(step(app::kClock) == DigitalHumanGate::kNoop);       // 会话结束回钟表：保持
    TEST_ASSERT_TRUE(takeover);                                           // 仍未交还（跨态保持）
    TEST_ASSERT_TRUE(step(framework::MainState::kScreenOff) == DigitalHumanGate::kExit);  // 熄屏才交还
    TEST_ASSERT_FALSE(takeover);
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(gate_auto_enter_running_and_session_states);
    RUN_TEST(gate_non_takeover_states_release);
    RUN_TEST(gate_disabled_switch_never_acts);
    RUN_TEST(gate_edges_are_idempotent);
    RUN_TEST(gate_framework_running_state_is_not_running_ui);
    RUN_TEST(gate_session_full_takeover_sequence);
    return UNITY_END();
}
