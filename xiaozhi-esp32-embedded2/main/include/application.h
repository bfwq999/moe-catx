#ifndef APP_APPLICATION_H_
#define APP_APPLICATION_H_

#include "app.h"               // framework::App（框架入口基类，REQ-32；经 framework 的 app/include 可达）
#include "device_context.h"    // framework::DeviceCtx（唯一上下文）
#include "event_bases.h"       // framework::kNetworkEventBase（网络模组设备域）
#include "state_change.h"      // framework::kStateEventBase（状态变化事件域）
#include "state_machine.h"     // framework::StateMachine（主轴状态机基类）

#include "esp_log.h"           // 应用侧内联取用点的告警日志（时钟 / 睡眠主题更新入口）

#include "app_device_context.h"   // app::DeviceCtx（派生上下文）
#include "app_net_state.h"        // app::NetStateMachine（网络轴 / 云端会话，REQ-24）
#include "app_state_machine.h"    // app::AppStateMachine（应用主轴状态机，REQ-33①）
#include "app_events.h"           // kAppEventBase / AppEventId（应用域出口事件，REQ-41①）
#include "reset_service.h"  // 20261202_device-info-align 第二轮（恢复出厂）
#include "ota_service.h"           // app::OtaService（ota 流程：网络就绪后取 ws 配置并启动 WS）
#include "ws_service.h"        // framework::WebSocketService（websocket2 框架级能力，REQ-9）
#include "app_manager.h"       // app::AppManager（应用生命周期管理器，app-manager）
#include "clock_app.h"            // app::clock::ClockApp（星期表盘，specs/clock-theme）
#include "digital_human.h"        // app::DigitalHuman（卡通数字人视图，specs/digital-human）
#include "emote_view.h"        // app::EmoteView（全画面共用视图门面，表情/钟面互斥内建，REQ-22）
#include "xiaozhi_app.h"       // app::XiaozhiApp（小智应用适配，app-manager REQ-8）
#include "sleep_app.h"         // app::SleepApp（睡眠模式前台应用，sleep T-9 / app-manager REQ-8）
#include "music_playback_app.h"  // app::MusicPlaybackApp（音乐播放前台应用，music-playback T-7）
#include "alarm_app.h"          // app::alarm::AlarmApp（设备端闹钟执行能力，moecat-remind F-7）
#include "reminder_app.h"       // app::reminder::ReminderApp（设备端自定义提醒执行，第 5 轮）
#include "pomodoro_app.h"       // app::pomodoro::PomodoroApp（设备端番茄钟执行，第 5 轮）
#include "app_states.h"        // app::kAiChatting（二级态常量，会话态判定）
#include "dh_takeover_owner.h" // V19：数字人接管归属纯逻辑（REQ-20 / design §14.8）

#include <atomic>
#include <memory>
#include "esp_timer.h"
// XIAOZHI_BOARD_QEMU_REPL：由 main/CMakeLists.txt 在 BOARD=qemu 时定义（specs/board-moe REQ-10）。
// 非 qemu 板不编译 REPL 源、不链接 board_qemu，故此处必须同步守卫，否则头不可达。
#ifdef XIAOZHI_BOARD_QEMU_REPL
#include "digital_human_repl.h"  // app::DigitalHumanRepl（数字人 REPL 扩展，specs/digital-human REQ-5）
#endif

namespace app {

// 应用（application）：重载框架入口基类，扩展上下文 / 状态机 / 事件监听（REQ-32②⑦）。
//
// 装配顺序由 `framework::App::Init()` 统一编排：上下文 → 主轴状态机（含自订阅）→ 本类的
// 应用侧事件监听 → 板级初始化；本类只提供「与默认不同的部分」。
// 上层（`main/main.cc` 的 `app_main`）只做「创建入口实例 + `Init()`」。
//
// 落位与命名：
//   - 声明落 `main/include/`、实现就近聚合在 `main/application.cc`（REQ-36：主工程顶层声明头
//     统一入 `include/`，与 `main/state/include/` + `main/state/*.cc` 同构；引用为裸名）；
//   - 入口类与 `main/include/app_events.h`、`main/state/app_*.{h,cc}` 同属「应用」词族（REQ-34）；
//     **不得**取名为 `app.h` —— 框架入口基类头即 `components/framework/app/include/app.h`，
//     同名会让 `#include "app.h"` 先命中**所属目录**下的自身文件（包含守卫短路）而取不到
//     `framework::App` 声明（REQ-33③）。
//
// 同时作为总线上的**全局事件监听者**：本类直接实现 `framework::Subscriber`，自身经
// `SetupEventListeners()` 订阅「全部域的全部事件」（kAnyEventBase / kAnyEventId）；
// 「state 变化」只是收到的其中一个事件（kStateEventBase / kMainStateChanged），与设备事件 /
// 应用事件并列、用同一套 (base, id) 过滤处理（取代原独立的 `app::StateChangeListener` 订阅者）。

// 设备标识（与 WS 握手 / OTA 请求头同源的 12 位 MAC 字符串）：today 请求复用此取法。
std::string DeviceIdString();

// 设备凭证网络接口包装访问点（F-11 · 20261109_device-http-auth，api C-1 §10）：把板级
// 网络接口包上框架 `AuthNetworkInterface`（HTTP 自动注入设备凭证 + Device-Id/Client-Id，
// 显式 Authorization 让位）后返回；`net` 为空或其底层接口未就绪透传空。包装实例进程内
// 缓存一次（设备 MAC 与凭证来源进程内恒定）。clock / digital_human / sleep / ota 等
// 全部 HTTP 消费方经本点取接口——业务侧直连 `GetNetworkInterface()` 的调用点归零（AC-94，
// 白名单：包装实现内部与第三方组件）。
::NetworkInterface* WithDeviceAuth(::framework::NetworkDevice* net);

class App : public framework::App, public framework::Subscriber {
public:
    App() = default;

protected:
    // 扩展点①：派生上下文（app::DeviceCtx）—— 由本类持有，框架只引用不释放（REQ-32⑤）。
    framework::DeviceCtx* CreateContext() override;

    // 扩展点②：派生主轴状态机（AppStateMachine）—— 同样由本类持有。
    framework::StateMachine* CreateMainStateMachine(framework::DeviceCtx& ctx) override;

    // 扩展点③：应用侧事件监听（主轴状态机的自订阅已由基类在装配第②步完成）。
    void SetupEventListeners() override;

    // 扩展点⑤：板级就绪（REQ-48）—— 框架在「板级 Init() 成功、尚未广播 kBootComplete」时回调，
    // 供启动态内容（开机文案）上屏。文案由本侧传入，框架不持有任何显示文案（REQ-37①）。
    void OnBoardReady() override;

    // 全局事件监听：本类作为总线上的通用订阅者，订阅「全部域的全部事件」，state 变化只是
    // 收到的其中一个事件（kStateEventBase / kMainStateChanged），与设备事件 / 应用事件并列、
    // 用同一套 (base, id) 过滤处理 —— 不存在「直接监听状态」的第二套机制。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

public:
    // 装配收尾：板级初始化完成后触发一次启动态迁移（演示框架链路）。
    esp_err_t Init() override;

    // 播报期板级裸麦 wake 检测开关（20261128_speaking-half-duplex-wake / AC-172）：
    // 由 XiaozhiApp 在 playing_ 真出声边沿调用，内部复用 SyncDetection；仅播报期开，
    // 其余会话子态关（会话外仍由 DetectionEnabledFor 主控）。
    void SetPlaybackWakeDetection(bool enable);

    // 语音静默超时取用点（REQ-15）：经 OtaService 读取，不在会话服务硬编码。
    int GetVoiceTimeoutMs() const { return ota_svc_.GetVoiceTimeoutMs(); }

    // REPL 业务命令 say（REQ-9）：把文本当作用户说的话经云端会话上行；转发到小智应用。
    // 未就绪（云端未连接）返回 false，由命令 func 给出明确提示。
    // virtual：QEMU IT（moecat-remind IT-10）以最小派生桩替身会话网络层（SetApp 注入），
    // 经基类指针派发到桩；生产无派生类，行为不变。
    virtual bool SendUserText(const std::string& text) { return xiaozhi_app_.SendUserText(text); }

    // REPL 业务命令 human（specs/digital-human REQ-2）：数字人动作指令经 DigitalHumanRepl 注册到
    // board_qemu REPL，统一经本方法进入接管/交还唯一入口（EnterDigitalHuman，与状态驱动自动路径共用）。
    void HandleHumanCommand(const char* action) {
        if (action != nullptr && action[0] != '\0') {
            // V19（REQ-20.1 / AC-44）：手动命令驱动的接管归属置 MANUAL——优先于会话与临时
            // 接管，此后服务端表情不改写归属、会话结束也不交还，只有 `human off` 才交还
            // （"off" 的归零由 EnterDigitalHuman 执行）。
            if (std::strcmp(action, "off") != 0) {
                dh_owner_ = dh_takeover_on_manual_on();
            }
            EnterDigitalHuman(action);
        }
    }

    // 无唤醒门禁（2026-11-28）：仅本次由唤醒受理（或已进入会话态）才允许表情驱动数字人接管
    // 画面。云端就绪但没唤醒时，空闲表情回退 / 服务端 emote / LLM 情感 / 闹钟提醒一律不出数字人。
    // 原子跨任务：置位在 fw_evt（EmitWakeRequest / 状态迁移），读取可能在消息任务、esp_timer 回调。
    bool WakeAcceptedForDigitalHuman() const {
        return wake_accepted_.load(std::memory_order_acquire);
    }

    // 服务端情绪驱动数字猫（REQ-10 / design §13；AC-110 / DEC-2：PushServerEmotion 语义换代
    // 为**直连直播**——入参即形象名）：XiaozhiApp 收到 llm.emotion 或 emote 消息时经 main_app_
    // 回调本方法。name 为**当前主题的表情形象名**（服务端已完成「符号→表情卡→形象」全部解析；
    // 原 23 名服务端情绪硬编码映射表已退役——退役守护见 test/digital_human/
    // test_server_emotion_retired.cc，设备不做任何跨语义映射）：
    //   ① 名字即形象名：空串/空指针 ⇒ 忽略；主题未声明该名 ⇒ PlayByName 既有拒绝路径告警，
    //      不切表情不崩溃（忽略不兜底——服务端下发应可信，未知即协议不同步，REQ-10.2）；
    //      灯色照传形象名，12 预设灯色表对未知名内部忽略（无灯色）。
    //   ② 交还时机由**接管归属**决定（V19 / REQ-20，design §14.8，取代 2026-10-14 的
    //      「未接管即起 3s 定时器」无条件口径）：
    //        - 非会话态激活 ⇒ 归属 TEMP，起 3s 一次性定时器交还（不长期抢占钟表画面）；
    //        - 会话中激活   ⇒ 归属 SESSION，**不**起定时器并取消在途定时器——数字人是会话
    //          的呈现载体，须播报全程在屏，否则 RenderTask 停转、口型事件无人消费（口型不动）；
    //        - 手动接管（MANUAL）⇒ 不改写归属、不占定时器，交还只由 `human off` 驱动。
    // 与 REPL human off 竞争安全：EnterDigitalHuman 幂等（未接管早退）。
    // virtual：QEMU IT（moecat-remind IT-11）以最小派生桩替身呈现转发（数字人接管链），
    // 经基类指针派发到桩；生产无派生类，行为不变。
    virtual void PushServerEmotion(const char* name) {
        if (name == nullptr || name[0] == '\0') {
            return;  // 空名：忽略，保持当前表情
        }
        if (!WakeAcceptedForDigitalHuman()) {
            // 无唤醒受理：不接管数字人（空闲表情回退 / 服务端 emote / 本地提醒同理）。
            return;
        }
        EnterDigitalHuman("on");   // 幂等：已接管则仅重绘底图；未接管则走接管边沿
        // 归属决策（纯逻辑）：arm=true 才起固定时长交还定时器。
        int arm = 0;
        dh_owner_ = dh_takeover_on_activate(dh_owner_, InSession() ? 1 : 0, &arm);
        if (emote_return_timer_ != nullptr) {
            if (arm) {
                // 临时接管：起一次性交还定时器（定时器创建失败时退化为不自动交还——
                // ESP-IDF 的 esp_timer_stop/start_once 不接受 nullptr）。
                esp_timer_stop(emote_return_timer_);   // 重入：取消上一次未到点的交还
                esp_timer_start_once(emote_return_timer_, 3 * 1000 * 1000);
            } else {
                // 会话期 / 手动接管：取消在途交还，防止定时器到点把播报中的画面撤下。
                esp_timer_stop(emote_return_timer_);
            }
        }
        digital_human_.PlayByName(name);   // 未声明名：rig 拒绝并告警，保持当前表情（忽略不兜底）
        // F-17：表情呈现落点直接经 XiaozhiApp 下发表情灯色（本类持有 xiaozhi_app_，
        // 表情呈现与灯色联动唯一汇聚点均在此；非虚钩子，避免挂载到不继承本类的 XiaozhiApp）。
        // AC-110：照传形象名——未知名由 12 预设灯色表内部忽略（无灯色，忽略不兜底）。
        xiaozhi_app_.OnEmotionColorPushed(name);
    }

    // V19（REQ-20.1）：是否处于语音会话中——会话态的数字人是会话呈现载体，播报全程在屏。
    // 判定取「主轴当前态 == kAiChatting」或「小智会话应用运行中」（后者覆盖唤醒后状态迁移
    // 尚未落定、但会话已启动的窗口，避免会话首帧 neutral 被误判为非会话而套用 3s 交还）。
    bool InSession();

    // V16：数字人主题包下发更新入口（REQ-16.1，design §16.2）——服务端 xiaozhi 消息
    // 或本地调用经此进入：受理后由 ThemeUpdater 下载-校验-翻槽，成功后热替换
    // （committed 回调 → ReloadTheme，REQ-15.3/REQ-17）。忙拒/空 url 返回 false。
    // 实现落 application.cc：受理前需现取板级网络接口注入 ThemeUpdater（Init 阶段
    // 板级尚未装配，详见实现处 2026-11-07 moe 真机复盘注释）。
    bool UpdateDigitalHumanTheme(const char* url);

    // 时钟主题更新入口（clock-theme 20261027_rebuild-clock-theme）：服务端下行经小智应用
    // 分发到此；受理后由 ClockUpdater 下载—校验—覆盖—重装（无需重启）。忙拒/空 url 返回 false。
    bool UpdateClockTheme(const char* url) {
        if (url == nullptr || url[0] == '\0') {
            ESP_LOGW("app", "UpdateClockTheme: url 为空");
            return false;
        }
        return clock_app_.UpdateTheme(url);
    }

    // 睡眠主题包下发更新入口（sleep 20261103_sleep-theme-package / F-1 AC-10）：
    // 服务端 xiaozhi 消息 action=update_sleep_theme 经此进入 → 下载容器 → 校验 →
    // 解包落槽 → 翻槽 → 热替换生效（无需重启）。空 url / 非容器地址返回 false。
    bool UpdateSleepTheme(const char* url) {
        if (url == nullptr || url[0] == '\0') {
            ESP_LOGW("app", "UpdateSleepTheme: url 为空");
            return false;
        }
        return sleep_app_.UpdateThemeFromUrl(url);
    }

    // 数字人接管态查询（2026-10-15 会话全程接管）：供 EmoteView::BeginDraw 在接管态全局
    // 抑制常规绘制（REQ-4 跨态保持协调，防切回时钟与数字人 RenderTask 抢帧缓冲）。
    bool HumanTakeover() const { return human_takeover_; }

    // REPL `human clock`（开发期直入钟表）：手动进入钟表应用。若数字人正手动接管画面（human
    // 接管态）先交还，再经状态机投递 kEnterClock，由 AppManager 统一编排 Start/Resume 进入
    // 钟表态（与 wake 等路径一致，状态驱动的应用生命周期单一入口）。
    void EnterClockApp();

    // 共用视图门面取用点（REQ-22，D-wake-view）：钟表 / 小智应用经此获取唯一显示出口
    // （表情经 view 转发数字人呈现并持有，互斥在 view 内建，应用之间零感知）。
    EmoteView* emote_view() { return &emote_view_; }

    // 数字人视图取用点（specs/digital-human）：REPL human 命令经应用域消费后驱动动作。
    DigitalHuman* digital_human() { return &digital_human_; }

private:
    app::DeviceCtx ctx_{};               // 唯一上下文（REQ-28① / REQ-32④）
    AppStateMachine sm_{ctx_};           // 主轴状态机：引用唯一上下文（REQ-27④）
    app::NetStateMachine net_sm_{ctx_};  // 网络轴状态机（REQ-24 / REQ-28⑤）
    // 配网服务已上提为**框架能力**（wifi-provisioning REQ-11 / REQ-47）：由 framework::App
    // 默认装配持有并启动（经基类 protected 取用点 Provision() 可达），本类不再声明成员。
    OtaService ota_svc_{};
    ResetService reset_svc_{};  // 20261202_device-info-align 第二轮（恢复出厂）
    // OTA / 云端配置服务：网络就绪后取 ws 配置并启动 WS
    AppManager app_manager_;              // 应用管理器：维护 current/previous 句柄，统一编排生命周期（app-manager）
    clock::ClockApp clock_app_;           // 星期表盘（clock-theme，每日底图 + 时间日期 + 动态层）
    XiaozhiApp xiaozhi_app_;              // 小智应用（app-manager 适配，合并原 XiaozhiService）
    SleepApp sleep_app_;                  // 睡眠模式前台应用（sleep T-9，注册于睡眠二级态 kSleepMode）
    MusicPlaybackApp music_playback_app_;  // 音乐播放前台应用（music-playback T-7，注册于二级态 kMusicPlaying）
    alarm::AlarmApp alarm_app_;           // 设备端闹钟执行（moecat-remind F-7）：四 MCP 工具 + 本地副本 + 响铃
    reminder::ReminderApp reminder_app_;  // 设备端自定义提醒执行（第 5 轮）：四 MCP 工具 + 本地副本 + 间隔网格排程
    pomodoro::PomodoroApp pomodoro_app_;  // 设备端番茄钟执行（第 5 轮）：三 MCP 工具 + 阶段状态机 + 全屏屏显 + 上行帧
    EmoteView emote_view_{};              // 全画面共用视图门面（REQ-22）：display 唯一写者，表情持有 / 常规绘制事务内建互斥
    DigitalHuman digital_human_{};        // 卡通数字人视图（specs/digital-human）：REPL human 命令驱动，QEMU 帧缓冲直绘
#ifdef XIAOZHI_BOARD_QEMU_REPL
    // 数字人 REPL 扩展（specs/digital-human REQ-5）：承载 `human` 命令
    std::unique_ptr<DigitalHumanRepl> human_repl_;
#endif
    // V11：服务端表情临时接管的 3s 交还定时器（REQ-10.5 / design §13.3）。
    // 必须在 #ifdef 外：PushServerEmotion 为无条件编译的 public 内联（非 QEMU 板同样可达）。
    // 表情预设动作 1–3s 结束回中性底座，到点交还前台，不长期抢占会话画面。
    esp_timer_handle_t emote_return_timer_ = nullptr;
    // 交还超时兜底定时器（2026-12-01 真机复盘）：交还开始后 1s 仍未收到渲染任务完成，
    // 则由片内 esp_timer 任务强制清交还标记并投递完成事件，避免交还链永久卡死。
    esp_timer_handle_t dh_release_timeout_timer_ = nullptr;
    // 交还完成事件幂等标记：正常释放路径与超时兜底路径共用，防止重复 Resume 前台抢屏。
    std::atomic<bool> dh_release_posted_{false};
    // 无唤醒门禁的事实源（2026-11-28）：唤醒受理 / 进入会话态置位，离开会话态或唤醒失败复位。
    std::atomic<bool> wake_accepted_{false};
    // 唤醒来源归一与检测开关（收编重构 D-wake-absorb，原 main/wake/ WakeService 并入本类，
    // design §2.2）：本类通配订阅整条总线，OnEvent 内按 (base, id) 过滤直接承载。

private:
    // ── 唤醒收编（design §2.2，REQ-4 / REQ-5 / REQ-7）──
    // 来源归一：物理层 / 板级两来源（均为板内归一后的逻辑事件）→ 同步收敛直调
    // StartChat(word)（D-wake-direct，不经总线投归一应用事件）。
    void EmitWakeRequest(const char* word);
    // 按目标态开 / 关硬件唤醒检测（REQ-5 / AC-16）。
    void SyncDetection(bool enable);
    static bool DetectionEnabledFor(framework::MainState state);

private:
    // ── 开发期直入数字人（REQ-8 / design §5.5，D-HUMAN-01~05）──
    // 数字人接管画面时被暂停的前台应用句柄：接管时记账，交还时据此恢复。
    // 跨状态迁移存活，故须为成员而非调用内局部（D-HUMAN-04）。
    Application* human_paused_app_ = nullptr;

    // 数字人是否正在接管画面（屏幕呈现态）：区别于引擎运行态 digital_human_.Active()
    // （后者自启动即 true，仅供渲染 Loop 运行）。本标志用于驱动前台应用的 Pause/Resume 边沿：
    // 原设计误用 Active() 做边沿，导致启动即 Active、human on 永不触发前台暂停，钟表持续盖屏
    // （specs/digital-human 修复 2026-10-09）。
    bool human_takeover_ = false;

    // V19（REQ-20 / design §14.8）：数字人**接管归属**——决定交还时机。
    // NONE=未接管；MANUAL=REPL 手动接管（交还只由 human off 驱动）；TEMP=非会话态服务端
    // 表情临时接管（固定时长定时器交还）；SESSION=会话期激活（会话结束才交还，播报全程在屏
    // 使口型可见）。决策纯逻辑见 dh_takeover_owner.h，本类只持有状态、不写判定分支。
    dh_owner_t dh_owner_ = DH_OWNER_NONE;

    // 接管 / 交还画面的**唯一入口**（D-HUMAN-02）：REPL `human` 命令路径与状态驱动的自动
    // 路径共用本方法，避免两处各写一套 Pause/Resume 而行为漂移。
    // action 语义与引擎一致："on" 待机呈现、"off" 交还、其余为情绪名 / 动作名。
    void EnterDigitalHuman(const char* action);
    // V11：emote_return 定时器回调（REQ-10.5）——静态函数，经 arg 取回 App 实例。
    static void EmoteReturnTimerCb(void* arg);
    // 交还超时兜底回调（2026-12-01）：运行在 esp_timer 任务的片内栈上，渲染任务未回空闲时
    // 强制清交还标记并投递完成事件；不读 flash、不释放主题。
    static void DhReleaseTimeoutCb(void* arg);
    // 交还完成桥接回调（2026-11-05 修复）：由 dhuman 渲染任务（栈在 PSRAM）在释放资源后
    // 同步调用，**只投递事件、绝不读 flash/NVS**。
    static void PostDhReleaseDone(void* arg);
    // 交还完成后的真正后置动作：在事件循环任务（fw_evt，16KB 片内栈）由 OnEvent 调用，
    // 此时 PSRAM 已归位，再 Resume 被暂停前台（钟表）使其皮肤能重新装回。必须延后到释放
    // 完成之后，否则 Resume 与释放并发、皮肤拿不到连续块而 NO_MEM 降级。
    static void ResumeAfterDhRelease(void* arg);
    // 待交还完成后 Resume 的前台应用（非阻塞 Unload 期间暂存，由 ResumeAfterDhRelease 取走）。
    Application* dh_pending_resume_ = nullptr;

    // 随主轴状态迁移同步数字人呈现（D-HUMAN-05）：运行界面态（kClock / kIdle）自动呈现，
    // 其余态（会话 / 睡眠 / 熄屏 / OTA / 配网 / 绑定 / 启动）自动交还画面。
    // 由 OnEvent 在 app_manager_.OnStateChange 之后调用，确保接管时已有前台应用可暂停。
    void SyncDigitalHumanForState(framework::MainState to);
};

}  // namespace app

#endif  // APP_APPLICATION_H_
