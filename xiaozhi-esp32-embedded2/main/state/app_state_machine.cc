#include "app_state_machine.h"

#include <esp_err.h>

#include "esp_log.h"

#include "app_states.h"    // app::kIdle / kAiChatting / kFactoryReset / kAlarmRinging（二级业务态）
#include "app_events.h"    // kAppEventBase / AppEventId（应用域出口事件，REQ-41① / REQ-42④）
#include "app_device_context.h"  // app::DeviceCtx（main_saved 抢占前状态，A14 预留口径）
#include "app_provision_need.h"  // app::provision_branch（启动分支纯判定，REQ-24 / AC-38）
#include "binding.h"       // app::Binding（绑定事实：已归应用、云端就绪后判定，REQ-42②③）
#include "device/board.h"    // framework::Board（GetNetwork() 查询，REQ-45①）
#include "device/network.h"  // framework::NetworkDevice（kNetworkConnectFailed，REQ-45③）
#include "device/wake.h"     // framework::WakeDevice（唤醒来源一：物理层检测，REQ-4）
#include "event_bases.h"   // framework::kBoardEventBase / kNetworkEventBase（设备域）
#include "provision.h"     // framework::Provision（NVS 凭据兜底口径，REQ-45①）
#include "provision_event.h"  // framework::kProvisionEventBase / ProvisionEventId（配网出口域，REQ-47）
#include "boot_config.h"   // app::kBootEntryAiChat（开机入口界面编译期开关，REQ-6 / REQ-7）

namespace app {

namespace {

// 睡眠进入前的运行二级态（T-10 / F-4 AC-1：退出回进入前的运行态）。
// 进程内主轴状态机唯一，故以文件内静态量承载即可；会话态进入睡眠记 kClock（CHK-3：
// 退出后回钟表/待机，不重开会话）。
framework::MainState g_sleep_saved = kClock;

// 唤醒事件的方向判定（唯一实现，供两个唤醒来源复用；REQ-7 / REQ-11 / REQ-14）。
// 只回答「此刻该去哪个态」，不做任何业务动作（业务动作在 XiaozhiApp::StartChat，归一在 App）。
// physical_wake = 物理唤醒词来源（true）或板级唤起键来源（false）：
//   F-4 AC-4 —— 唤醒词在睡眠态**退出**睡眠回运行态；
//   F-6 AC-2 —— 板级单击（唤起语义）在睡眠态**保持**睡眠态（由睡眠模块转译为切下一场景）。
framework::MainState WakeTargetState(framework::MainState cur, bool physical_wake) {
    // 响铃态（moecat-remind F-7 / AC-38）：唤醒 / 触摸输入不迁会话——AlarmApp 把它们
    // 统一闭合为「关闭响铃」（经 kAlarmExit 恢复抢占前状态）；用户如需会话，关闭后再次唤醒。
    if (cur == kAlarmRinging) {
        return cur;
    }
    if (cur == kSleepMode) {
        return physical_wake ? g_sleep_saved : cur;
    }
    // 熄屏：先恢复可交互（REQ-14）—— 首次唤醒只亮屏，不直接开会话。
    if (cur == framework::MainState::kScreenOff) {
        return kClock;
    }
    // 运行态（钟表 / 待机 / 会话等）：先判绑定再进会话（REQ-30/D20）——
    // 未绑定不允许启动小智：迁移到绑定模式（提示用户先绑定），不开会话、不上报唤醒词；
    // 已绑定按原行为进入会话（REQ-7）。kCloudUp 兜底判定（REQ-42③）保留。
    if (framework::PrimaryStateOf(cur) == framework::MainState::kRunning) {
        if (!Binding::IsBound()) {
            return framework::MainState::kDeviceBindingMode;
        }
        return kAiChatting;
    }
    // 启动 / 配网 / 绑定 / OTA 等非运行态：不打断、不迁移（REQ-11）。
    return cur;
}

}  // namespace

const char* AppStateMachine::StateName(framework::MainState s) const {
    // 应用级状态名解析（REQ-23）：先判业务态，再回落框架基态名，给出详细子态名。
    return app::ToString(s);
}

framework::MainState AppStateMachine::RunningEntryState() const {
    // 启动完成且设备已开通时的运行入口态（REQ-40③ / REQ-32 / REQ-26 第二轮修订）：覆写框架默认
    // kRunning，进入 kRunning 的二级业务态由 main/include/boot_config.h 的常量 `kBootEntryAiChat`
    // 决定。现按需求**硬编码默认进入钟表态**（kClock，D17）：
    //   - 钟表（REQ-1 / REQ-26）：入口即钟表待机，由表盘应用（待按新实现重建）监听该态上屏；
    //     会话空闲超时（kXiaozhiIdleTimeout）后亦回退到此；
    //   - 小智会话（REQ-7 / REQ-8，非入口）：仅由用户唤醒（语音 / 按键 / REPL wake）经状态机
    //     迁移进入，进入时由 entry action 调 StartChat（design §2.6 / D15）。
    // 框架不感知该业务态语义。
    return app::kBootEntryAiChat ? kAiChatting : kClock;
}

framework::MainState AppStateMachine::NextState(const framework::EventView& ev) {
    // 启动域分支（无凭据 → 配网 / 有凭据未绑定 → 绑定 / 均已 → 运行）已上收框架
    // （framework::StateMachine::NextState 据 framework::Provision 事实判定，REQ-40），
    // 此处不再处理启动域事件，统一交基类兜底。

    // 应用服务语义（REQ-41②）：配网 / 绑定两个**停留态**的出口事件。
    // 注：链路事件 kNetworkUp 只做 W 轴设备信息投影、不改主轴（REQ-27③），故配网出口
    // 只能由「服务判定后的应用事件」驱动，不能用「网络通了」代替。
    // 配网服务语义（REQ-47）：配网服务上提框架后，其出口事件改投**框架级服务事件域**
    // kProvisionEventBase（不再走应用域）；应用侧在此闭合 / 离开配网停留态，迁移规则与
    // 迁移前逐字一致（成功 ⇒ 运行入口态；失败 ⇒ 停留重试、不新增状态）。
    if (ev.base == framework::kProvisionEventBase) {
        switch (static_cast<framework::ProvisionEventId>(ev.id)) {
            case framework::ProvisionEventId::kProvisionOk:
                // A2 出口（序列图阶段 3a）：凭据已写入 ⇒ 直接进运行入口态；
                // **绑定判定留待云端就绪之后**（REQ-42③），此处不再判绑定。
                if (GetMain() == framework::MainState::kProvisioning) {
                    return RunningEntryState();
                }
                break;
            case framework::ProvisionEventId::kProvisionFail:
                break;   // 配网失败：停留 A2 重试（不新建状态）
            default: break;
        }
    }

    if (ev.base == kAppEventBase) {   // 应用域 base 为全局符号（不在 framework 命名空间内）
        switch (static_cast<AppEventId>(ev.id)) {
            case AppEventId::kCloudUp:
                // 云端就绪 ⇒ **此刻才判定是否已绑定**（REQ-42③）：仅「运行中」判定
                // （配网 / 绑定等停留态不被云端事件打断）；已绑定则保持，未绑定 ⇒ 绑定模式。
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning &&
                    !Binding::IsBound()) {
                    return framework::MainState::kDeviceBindingMode;
                }
                break;
            case AppEventId::kCloudDown:
                break;   // 本轮不处理退避 / 重连（REQ-42⑥ 范围边界）
            case AppEventId::kBindStateSynced:
                // OTA 同步绑定状态后的即时重判（REQ-30/D20）：仅「运行中」判定
                // （配网 / 绑定等停留态不被打断）；未绑定 ⇒ 绑定模式（提示先绑定）。
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning &&
                    !Binding::IsBound()) {
                    return framework::MainState::kDeviceBindingMode;
                }
                break;
            case AppEventId::kBindOk:
                // A12 出口（阶段 3b）：绑定成功 ⇒ 运行入口态。
                if (GetMain() == framework::MainState::kDeviceBindingMode) {
                    return RunningEntryState();
                }
                break;
            case AppEventId::kWakeFailed:
                // 唤醒失败出口（REQ-15）：运行态回待机（kClock，可再次唤醒）；其余态保持。
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                    return kClock;
                }
                break;
            case AppEventId::kXiaozhiIdleTimeout:
                // 小智空闲超时（REQ-22）：会话态 ⇒ 退回钟表（默认二级态）。
                if (GetMain() == kAiChatting) {
                    return kClock;
                }
                break;
            case AppEventId::kSleepEnter:
                // 睡眠进入（sleep T-10 / F-4 AC-1）：仅**运行一级态**可进入（配网 / 绑定 /
                // 启动等非运行态由守卫忽略）；已在睡眠态则保持（幂等，不重复迁移）。
                if (GetMain() == kSleepMode) {
                    break;
                }
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                    // 会话态进入：先记钟表为退出目标（CHK-3：会话态进入睡眠，退出不重开会话）。
                    // 结束会话的动作由会话应用在 Pause 侧完成（AppManager 迁移时统一编排）。
                    g_sleep_saved = (GetMain() == kAiChatting) ? kClock : GetMain();
                    return kSleepMode;
                }
                break;
            case AppEventId::kSleepExit:
                // 睡眠退出（F-4 AC-1 / AC-3）：回到进入前的运行二级态；非睡眠态收下保持（幂等）。
                if (GetMain() == kSleepMode) {
                    return g_sleep_saved;
                }
                break;
            case AppEventId::kMusicEnter:
                // 音乐播放进入（music-playback / embedded2-api C-1）：仅**运行一级态**可进入
                // （配网 / 绑定 / 启动等非运行态由守卫收下保持，与睡眠进入同口径）；已在音乐态
                // 则保持（幂等，AC-11：重复进入事件不迁移，播放中重复 start 由音乐应用按替换
                // 语义排空重建管线）。进入前**不保存返回态**（已裁定）：唤醒打断由既有
                // WakeTargetState 运行态分支直接迁会话态（零修改），自然播完固定回钟表待机
                // （kMusicExit 落点 kClock）。会话静默由迁移驱动的生命周期编排结构性达成
                // （embedded2-api C-3：AppManager 对会话应用统一 Pause=停会话，零新增门控代码）。
                if (GetMain() == kMusicPlaying) {
                    break;
                }
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                    return kMusicPlaying;
                }
                break;
            case AppEventId::kMusicExit:
                // 音乐播放退出（music-playback / embedded2-api C-1）：音乐态 → 钟表待机
                // （退出落点已裁定，不回进入前状态）；非音乐态收下保持（幂等，AC-12：唤醒先行
                // 迁出音乐态后到达的停止信令、以及重复 stop 均为空操作）。
                if (GetMain() == kMusicPlaying) {
                    return kClock;
                }
                break;
            case AppEventId::kMusicBargeIn:
                // 音乐播放态打断（20261122_music-afe-bargein）：音乐态 AFE 通路检出唤醒词或
                // VAD 人声起音（本地已先发 abort 停服务端泵再投递本事件）→ 打断即进会话聆听。
                // 方向判定对齐 WakeTargetState 运行态分支（先判绑定再进会话，REQ-30/D20）；
                // 非音乐态收下保持（幂等——kMusicExit 先行迁出后迟到的打断事件为空操作）。
                if (GetMain() == kMusicPlaying) {
                    if (!Binding::IsBound()) {
                        return framework::MainState::kDeviceBindingMode;
                    }
                    return kAiChatting;
                }
                break;
            case AppEventId::kAlarmEnter:
                // 闹钟到点（moecat-remind F-7 / AC-37）：抢占进入响铃二级态。受理范围 =
                // 运行一级态（含钟表 / 会话 / 睡眠 / 音乐等全部二级业务态）与熄屏一级态
                // （到点须亮屏响铃）；配网 / 绑定 / 启动 / OTA / 关机等非运行停留态收下保持
                //（不迁移，AlarmApp 跳过本轮触发）。已在响铃态收下保持（幂等）。
                // 抢占前状态存 app::DeviceCtx::main_saved（A14 预留口径），kAlarmExit 恢复。
                if (GetMain() == kAlarmRinging) {
                    break;
                }
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning ||
                    GetMain() == framework::MainState::kScreenOff) {
                    static_cast<app::DeviceCtx&>(Ctx()).main_saved = GetMain();
                    return kAlarmRinging;
                }
                break;
            case AppEventId::kAlarmExit:
                // 闹钟响铃结束（moecat-remind F-7 / AC-38）：触摸关闭 / 贪睡耗尽 → 恢复
                // 抢占前状态（main_saved，含熄屏态）；非响铃态收下保持（幂等空操作）。
                if (GetMain() == kAlarmRinging) {
                    return static_cast<app::DeviceCtx&>(Ctx()).main_saved;
                }
                break;
            case AppEventId::kPomodoroEnter:
                // 番茄钟 start 下发（moecat-remind 第 5 轮 / AC-44）：进入运行二级态 kPomodoro
                //（DEC-12d 独立全屏 app 状态，AppManager 编排 Start/Resume）。受理范围 =
                // 运行一级态（与闹钟抢占同口径）；非运行停留态收下保持（不迁移）。
                // 已在番茄钟态收下保持（幂等）；抢占前状态存 main_saved，kPomodoroExit 恢复。
                if (GetMain() == kPomodoro) {
                    break;
                }
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                    static_cast<app::DeviceCtx&>(Ctx()).main_saved = GetMain();
                    return kPomodoro;
                }
                break;
            case AppEventId::kPomodoroExit:
                // 番茄钟 stop / 第 rounds 轮完成（AC-44/AC-45）：恢复抢占前状态（main_saved）；
                // 非番茄钟态收下保持（幂等空操作）。
                if (GetMain() == kPomodoro) {
                    return static_cast<app::DeviceCtx&>(Ctx()).main_saved;
                }
                break;
            case AppEventId::kEnterClock:
                // REPL `human clock`（开发期直入钟表）：运行一级态下强制进入钟表态（时钟应用前台），
                // 由 AppManager 统一编排 Start/Resume；非运行态（配网 / 绑定 / 启动 / OTA 等）
                // 收下保持，不打断（与 WakeTargetState 的非运行态口径一致）。
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                    return kClock;
                }
                break;
            default: break;
        }
    }

    // 唤醒来源一（物理层语音检测，REQ-4）：与来源二走**同一**方向判定（上层不区分来源）。
    if (ev.base == framework::kWakeEventBase &&
        static_cast<framework::WakeDevice::EventId>(ev.id) ==
            framework::WakeDevice::EventId::kWakeWordDetected) {
        return WakeTargetState(GetMain(), /*physical_wake=*/true);
    }

    if (ev.base == framework::kBoardEventBase) {   // 板级输入语义事件（REQ-31②）
        switch (static_cast<framework::Board::EventId>(ev.id)) {
            case framework::Board::kVoiceListening:
                // 唤醒来源二（板级输入语义：按键 / 控制台唤醒命令）：方向判定与来源一一致
                // —— 熄屏先恢复可交互（kClock），运行态进会话，非运行态不迁移。
                // **睡眠态保持**（sleep T-10 / F-6 AC-2）：单击不走唤醒退出，由睡眠模块
                // 转译为「切换下一场景」（与唤醒词来源刻意区分，见 WakeTargetState）。
                return WakeTargetState(GetMain(), /*physical_wake=*/false);
            case framework::Board::kScreenToggle:
                // 睡眠态下的熄屏 / 亮屏由睡眠命令与呈现层自行处理（停动画 / 恢复动画），
                // 不迁出睡眠态（sleep T-10 / F-1 AC-7）。
                if (GetMain() == kSleepMode) {
                    return GetMain();
                }
                // 响铃态吞并熄屏切换（moecat-remind F-7）：响铃期间画面由响铃呈现持有，
                // 触摸关闭是唯一交互出口（AC-38），熄屏键不改变响铃态。
                if (GetMain() == kAlarmRinging) {
                    return GetMain();
                }
                return (GetMain() == framework::MainState::kScreenOff) ? kIdle
                                                                      : framework::MainState::kScreenOff;
            case framework::Board::kPowerOff: return framework::MainState::kPowerOff;
            case framework::Board::kFactoryReset: return kFactoryReset;
            case framework::Board::kSkip:
                // 跳过（REQ-41③）：配网 / 绑定界面跳过 ⇒ 离线降级进运行入口态；其余态无意义。
                if (GetMain() == framework::MainState::kProvisioning ||
                    GetMain() == framework::MainState::kDeviceBindingMode) {
                    return RunningEntryState();
                }
                break;
            case framework::Board::kEnterProvision:
                // 手动重配网（REQ-45②）：当前为运行态（含 kRunning 二级业务态）⇒ 强制进 A2；
                // 配网 / 绑定等停留态收下保持（幂等），等待 A2 出口闭合。
                if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                    return framework::MainState::kProvisioning;
                }
                break;
            case framework::Board::kUserAbort:
                // 主动退出会话（REQ-22 修复）：运行态（含会话 kAiChatting）⇒ 回退钟表；
                // 非运行态（配网 / 绑定 / 启动等）收下保持，不打断。
                if (GetMain() == kAiChatting) {
                    return kClock;
                }
                break;
            default: break;   // kFault → 交基类兜底（kFault → kFault 投影）；kConfirm 由应用侧消费
        }
    }

    if (ev.base == framework::kNetworkEventBase) {   // 网络模组设备域（REQ-45③ 运行回退）
        if (static_cast<framework::NetworkDevice::EventId>(ev.id) == framework::NetworkDevice::kNetworkConnectFailed) {
            // 有凭证但连接失败 ⇒ 运行态回退 A2（非运行态保持，待重试）；其余网络事件交基类投影 W 轴。
            if (framework::PrimaryStateOf(GetMain()) == framework::MainState::kRunning) {
                return framework::MainState::kProvisioning;
            }
        }
    }
    return framework::StateMachine::NextState(ev);   // 框架兜底
}

bool AppStateMachine::NeedsProvisioning() const {
    // 启动入口分支（REQ-45① + REQ-24 / AC-38）：
    // ① 先判「能否配网」——网络设备存在且 SupportsProvisioning()；配不了（无网络设备的板、
    //    以太网 / 4G 直连设备）⇒ 直接返回 false，**不进配网态**。
    //    必须前置的理由：配网态是停留态，出口只有成功出口 / 板级跳过输入 / 失败重配，而
    //    ProvisionService::Enter() 对「不支持配网」只打印「跳过配网入口」即 return、不投任何
    //    出口事件 ⇒ 无输入源的设备会永久停留 Provisioning（moe 真机实测：状态停在配网态、
    //    画面停在 boot screen）。该服务分支保持不变，修复落在启动判定：配不了就不进。
    // ② 具备配网能力时沿用既有口径：RequiresProvisioning()（真实 WiFi 设备无凭据 / 连接失败
    //    ⇒ 进 A2；以太网直连返回 false ⇒ 直接 running）。
    framework::Board* board = GetBoard();  // 继承自 framework::StateMachine（App::Init 注入）
    framework::NetworkDevice* net =
        (board != nullptr) ? board->GetNetwork() : nullptr;
    const ProvisionBranch br = provision_branch(
        net != nullptr,
        net != nullptr && net->SupportsProvisioning(),
        net != nullptr && net->RequiresProvisioning());
    // 启动诊断日志（AC-12 同单点前移、纯观测不改判据）：跳过分支须给出原因。
    if (br.skip == ProvisionSkip::kNoNetwork) {
        ESP_LOGI("app", "启动模式: 非配网模式（无网络设备，跳过配网停留态）");
    } else if (br.skip == ProvisionSkip::kUnsupported) {
        ESP_LOGI("app", "启动模式: 非配网模式（设备不支持配网，跳过配网停留态）");
    } else {
        ESP_LOGI("app", "启动模式: %s", br.need ? "配网模式" : "非配网模式");
    }
    return br.need;
}

}  // namespace app
