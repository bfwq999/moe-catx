#ifndef APP_APP_EVENTS_H_
#define APP_APP_EVENTS_H_

#include "event_base.h"

// 应用事件域（REQ-14③）：由**主工程**定义与产生的事件，与「设备域」（框架统一发牌，
// 见 event_bases.h）并列，构成两条可过滤的订阅域。
//
// 归属（REQ-31 后的口径）：
//   - 设备域 = 硬件事实 + **板级输入归一后的语义事件**（`framework::Board::EventId`：
//     唤起 / 熄屏 / 关机 / 恢复出厂 / 故障），由设备自产自发；
//   - 应用域 = **应用服务语义**（OTA / 配网 / 绑定 / 云端会话 / 音乐 / 睡觉 …）——
//     由主工程业务在判定后产生。板级不可能依赖主工程头（依赖方向 main → board_<x> →
//     framework），故「输入语义」不在此域，只有「服务语义」在此域。
//
// 本域当前**只保留 base 作为扩展点**（REQ-31④：原 4 项输入语义事件已归设备域）：
// 具体 id 随对应应用服务落地时在此追加 `enum AppEventId { … }` 并同步 `ToString()`。
//
// esp_event_base_t 按指针比较 → base 必须全局唯一：此处声明，app_events.cc 定义。
//
// 落位（REQ-36）：声明头统一在 `main/include/`（裸名引用），实现就近聚合在 `main/app_events.cc`。
ESP_EVENT_DECLARE_BASE(kAppEventBase);

// 应用服务语义事件 id（REQ-41①）：绑定**停留态**（kDeviceBindingMode）的出口事件 —— 由应用
// 服务在业务判定后产生，经 `kAppEventBase` 投递，主轴状态机据此退出停留态（对应
// device-lifecycle-sequence.md 阶段 3b 的 EV_BIND_OK）。base 内 id 从 0 起（与设备域各设备
// `EventId` 同一约定）。
//
// 注：配网的两个出口事件（成功 / 失败）已随配网服务上提为**框架级服务事件域**
// （framework::kProvisionEventBase / ProvisionEventId，wifi-provisioning REQ-11 / REQ-12），
// 本域不再承载 —— 服务语义与承载者同域（框架）。
enum class AppEventId : int32_t {
    kBindOk = 0,        // 绑定成功（A12 的出口）
    kCloudUp,           // 云端会话就绪（C 轴 C2；**绑定判定的触发时机**，REQ-42③）
    kCloudDown,         // 云端会话断开（C 轴回落 C0）
    kCloudConnecting,   // 云端会话发起 / 握手中（C 轴 C1；使 N1 可达，REQ-44②）
    kWakeFailed,        // 唤醒失败出口（REQ-15：云端不可用时投递，驱动状态回可再次唤醒态）
    kXiaozhiIdleTimeout,  // 小智空闲超时（REQ-22：运行态超时未活跃，驱动状态退回二级态）
    kBindStateSynced,   // OTA 同步绑定状态完成（REQ-30/D20：状态机据此即时重判绑定）
    // ── 睡眠（sleep，20261021_sleep-mode）─────────────────────────────────────
    // 睡眠模式**服务语义**入口（板级长按手势属设备域输入语义，不在此域，见 framework
    // framework::Board::EventId；二者在状态机汇合）。无载荷：退出原因由 SleepApp 本地
    // 记录用于上报（notifications/sleep-state-changed）。
    kSleepEnter,        // 进入睡眠态意图（服务端工具 / 定时到点 / 手势转译）
    kSleepExit,         // 退出睡眠态意图（服务端工具 / 睡眠定时 / 手势 / 通道断开）
    // REPL `human clock`（开发期直入钟表）：运行一级态下强制进入钟表态（时钟应用前台），
    // 由 App::EnterClockApp 经状态机迁移驱动 AppManager 统一编排 Start/Resume（与 wake 等路径一致）。
    kEnterClock,        // 进入钟表应用意图（REPL 手动驱动，不绑定任何输入设备语义）
    // 数字人资源交还完成（2026-11-05 崩溃修复）：由 dhuman 渲染任务投递，应用侧在事件
    // 循环任务（片内栈）中恢复被暂停前台。PSRAM 栈任务不得读 littlefs，故经本事件把
    // 「恢复」动作切到片内栈上下文执行。
    kDigitalHumanReleased,
    // 数字人主题资源开机长驻预装载（20261110_dh-resident-load / AC-98）：kBootComplete 由
    // 应用通配订阅转投本事件，App::OnEvent 在 fw_evt（16KB 片内栈）中执行 EnsureLoaded
    // （装载读 littlefs 须片内栈；事件队列顺序保证排在 kMainStateChanged 驱动的时钟皮肤
    // 装载之后）。预装载失败仅告警、不阻断启动（回退延迟装载语义）。
    kDigitalHumanPreload,
    // ── 音乐播放（music-playback，20261111_music-wakeup）─────────────────────
    // 音乐播放**服务语义**事件（embedded2-api C-1/C-2）：由音乐播放应用在收到
    // music_playback 信令后投递，主轴状态机据此在运行一级态内迁移二级态
    // （进入 kMusicPlaying / 退出落点钟表待机）。无载荷：曲目名等业务数据由应用本地持有。
    kMusicEnter,        // 进入音乐播放态意图（音乐应用收到起播信令 state=start 后投递）
    kMusicExit,         // 退出音乐播放态意图（音乐应用收到停止信令 state=stop 或断连后投递）
    // 音乐播放态**打断**（20261122_music-afe-bargein）：音乐态 AFE 通路（AEC 后信号）检出
    // 唤醒词或 VAD 人声起音（大音量音乐削波致聋裸麦唤醒的根治）后投递——主轴状态机据此
    // kMusicPlaying → 绑定判定 → kAiChatting（打断即进会话聆听，空词 listen auto）；设备侧
    // 打断受理（发 abort 停服务端音乐泵）由音乐应用在投递本事件前完成。无载荷。
    kMusicBargeIn,
    // ── 闹钟响铃（moecat-remind F-7，20261102_moecat-remind 第 4 轮扩范围）────────
    // 闹钟**服务语义**事件（P-5 设备到点响铃）：由 AlarmApp 在本地排程到点（AC-36）后投递，
    // 主轴状态机据此在运行一级态（或熄屏一级态）内抢占迁移二级态 kAlarmRinging；触摸关闭
    // / 贪睡耗尽本轮结束后投递退出事件恢复抢占前状态（AC-38）。无载荷：响铃条目等业务
    // 数据由 AlarmApp 本地持有。
    kAlarmEnter,        // 进入闹钟响铃态意图（AlarmApp 本地排程到点后投递，AC-37）
    kAlarmExit,         // 退出闹钟响铃态意图（触摸关闭 / 贪睡耗尽本轮结束后投递，AC-38）
    // ── 番茄钟运行（moecat-remind 第 5 轮 / DEC-12c/d）──────────────────────────
    // 番茄钟**服务语义**事件：由 PomodoroApp 在 self.pomodoro.start 下发受理（AC-44）/
    // stop 或第 rounds 轮休息归零（AC-45）后投递，主轴状态机据此迁移二级态 kPomodoro
    //（抢占存 main_saved、退出恢复，与 kAlarmEnter/Exit 同机制）。无载荷。
    kPomodoroEnter,     // 进入番茄钟运行态意图（PomodoroApp start 受理后投递，AC-44）
    kPomodoroExit,      // 退出番茄钟运行态意图（stop / 第 rounds 轮完成后投递，AC-45）
};

// 注（D-wake-view，2026-09-28）：原 kEmoteChanged / EmoteChange（表情上屏指令事件）已废除——
// 表情互斥收敛在全画面共用视图门面（main/emote/ EmoteView）内建（REQ-22），应用域不再承载
// 呈现指令；应用之间不得为呈现目的新增事件。



// 应用事件名（日志 / 调试用）：`'kAppEventBase::' + id 名`；未知 id 回落 "Unknown"。
const char* ToString(AppEventId id);

#endif  // APP_APP_EVENTS_H_
