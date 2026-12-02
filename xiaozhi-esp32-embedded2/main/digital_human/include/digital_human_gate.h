#pragma once
/* digital_human_gate.h — 开发期直入数字人的纯门控判定（specs/digital-human AC-5）。
 *
 * 自 application.cc 的 App::SyncDigitalHumanForState 抽出（T-UT5 / AC-14）：判定逻辑
 * 不依赖 RTOS / AppManager / 引擎，仅依赖 framework::MainState 纯枚举，可在 host 直接
 * 编译进 Unity 单元测试。application.cc 只保留边沿执行（EnterDigitalHuman 接管/交还）。
 *
 * 语义（design §9 / REQ-4，2026-10-15 修订：会话全程接管）：
 *   - 单开关 kDigitalHumanAutoEnter 关闭 → 完全回到「仅 REPL 命令驱动」（恒 kNoop）；
 *   - 开启时运行界面态 {kClock, kIdle} 与语音会话态 {kAiChatting} 均呈现数字人并跨态保持
 *     接管（会话全程小猫可见，kClock→kAiChatting→kClock 不交还）；仅 kSleepMode / kScreenOff
 *     等熄屏/低功耗态一律交还画面；
 *   - 边沿去重：已在目标态（takeover 与 want 一致）→ kNoop，保证幂等。
 */

#include "main_state.h"   // framework::MainState（纯枚举，无 RTOS 依赖）
#include "app_states.h"   // app::kClock / app::kIdle（纯 constexpr 二级态）

namespace app {

enum class DigitalHumanGate {
    kNoop,   // 无需动作（开关关闭 / 已处于目标态）
    kEnter,  // 应进入接管态（EnterDigitalHuman("on")）
    kExit,   // 应交还画面（EnterDigitalHuman("off")）
};

/* 纯门控判定：给定自动进入开关、目标主轴状态与当前接管态，返回应执行的动作。 */
inline DigitalHumanGate digital_human_gate(bool auto_enter, framework::MainState to,
                                           bool takeover) {
    /* 开关关闭时完全回到「仅 REPL 命令驱动」的既有行为（AC-5 回退判据）。 */
    if (!auto_enter) {
        return DigitalHumanGate::kNoop;
    }
    /* 接管态含运行界面 {kClock, kIdle} 与语音会话 {kAiChatting}（会话全程接管，2026-10-15
     * 修订）：kClock→kAiChatting→kClock 全程保持接管、小猫可见。不含 kSleepMode / kScreenOff
     * —— 屏灭 / 低功耗态呈现数字人会点亮屏幕并阻止熄屏，与既有熄屏 / 睡眠语义冲突
     * （design §5.5.3）；这些态 kExit 交还。 */
    const bool want = (to == kClock || to == kIdle || to == kAiChatting);
    if (want && !takeover) {
        return DigitalHumanGate::kEnter;
    }
    if (!want && takeover) {
        return DigitalHumanGate::kExit;
    }
    return DigitalHumanGate::kNoop;
}

/* 必须**无条件**交还画面（让出屏幕）的目标状态判定（2026-10-24 SleepMode 崩溃修复）。
 *
 * 两个状态同在集合内，但**依据不同，不可混为一谈**（此前俗称"熄屏/低功耗态"是错的，
 * 睡眠态屏幕是开着的——播服务端音乐/白噪声、表盘在显，不是熄屏也不是低功耗）：
 *   · kSleepMode —— 依据是「屏幕单一属主」：睡眠态由表盘独占屏幕（sleep/plan/plan.md
 *     §关键不变式；sleep/spec/spec.md 组件契约 §22 / F-4 / AC-2）。小猫若继续呈现就是
 *     第二个绘制者与表盘抢同一块屏幕/帧缓冲，既花屏也踩内存。
 *   · kScreenOff —— 依据才是「屏幕已灭」：屏幕关闭时节电优先于小猫呈现，且小猫上屏
 *     会点亮屏幕、阻止熄屏（design §5.5.3）。
 *
 * 优先级高于一切接管归属（MANUAL / TEMP / SESSION 一律），不得由 gate 或「会话结束交还」
 * 判定代管 —— 背景（本次崩溃复盘）：AiChatting → SleepMode 迁移时数字人未被交还，仍在
 * 全速渲染（dhuman_render_task prio 3）并播放 LISTENING 预设，与 stop chat / music 下行
 * 并发踩坏堆 ⇒ Double Exception 重启（A0=0x7fffffff 返回地址被踩、EXCVADDR=0x41e591f5）。
 * 未交还的原因有两条，都绕过了本该生效的 kExit：
 *   ① kDigitalHumanAutoEnter=false 时 digital_human_gate 恒 kNoop（见该函数首行）；
 *   ② 服务端表情接管走 dh_takeover_on_activate 的 TEMP / SESSION 归属路径，与 gate 无关，
 *      而「会话结束交还」只在 owner==SESSION 时成立 ⇒ TEMP / MANUAL 在睡眠态仍接管。
 *
 * 纯函数、不依赖 RTOS / AppManager，供 application.cc 执行边沿与 QEMU 目标端 UT
 * （test_sleep_transition_qemu.cc）同源引用，保证两者不会各写一套判定。 */
inline bool digital_human_must_release_state(framework::MainState to) {
    return (to == kSleepMode || to == framework::MainState::kScreenOff);
}

}  // namespace app
