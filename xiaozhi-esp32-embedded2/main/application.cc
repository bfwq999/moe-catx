#include "application.h"

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "device/board.h"   // framework::Board / framework::DisplayDevice（display 接口）
#include "device/network.h" // framework::NetworkDevice（主题更新受理前现取板级网络接口）
#include "device/wake.h"    // framework::WakeDevice（唤醒事件 id：kWakeWordDetected）
#include "digital_human_gate.h"  // app::digital_human_gate（直入门控纯判定，host 可单测 AC-5）
#include "dh_release_gate.h" // app::dh_release_gate（交还超时兜底 + 完成事件幂等纯判定）
#include "event_bus.h"      // framework::EventBus（整条总线订阅）
#include "system_event.h"   // framework::kSystemEventBase / SystemEventId（boot 完成转投预装载）
#include "app_states.h"     // app::ToString（业务态名）
#include "main_state.h"     // framework::MainState（检测开关判定）
#include "display_font.h"   // DisplayFontLoadFromFile（矢量字体加载口子，font-render REQ-12）
#include "binding.h"        // app::Binding（绑定缓存键 kBoundKey，REQ-42②）
#include "storage.h"        // framework::storage::Storage（统一存储门面，REQ-38）
#include "device_token.h"           // framework::auth::DeviceToken（设备凭证单点，F-11）
#include "nvs_token_backend.h"      // framework::auth::NvsTokenBackend（凭证持久化装配，F-11）
#include "auth_network_interface.h" // framework::auth::AuthNetworkInterface（HTTP 自动鉴权，F-11）
#include "app_events.h"     // kAppEventBase / AppEventId（应用域出口事件，REQ-41①）
#include "wake_word_display.h"  // app::WakeWordDisplayText（唤醒词词名 → 上报中文文本）
#include "ota_service.h"    // app::OtaService（ota 流程：网络就绪后取 ws 配置并启动 WS）
#include "ws_service.h"
#ifdef XIAOZHI_BOARD_QEMU_REPL
#include "qemu_console_repl.h"  // board_qemu::RegisterReplExtension / ReplOutput（human REPL 扩展）
#endif     // framework::WebSocketService（websocket2 框架级能力，REQ-9）

#include <esp_err.h>    // ESP_ERROR_CHECK
#include <esp_log.h>    // ESP_LOGW
#include <esp_mac.h>    // esp_read_mac（设备标识，F-11：与 WS 握手 / OTA 请求头同源）
#include <nvs_flash.h>  // nvs_flash_deinit / nvs_flash_erase

#include "freertos/FreeRTOS.h"  // vTaskDelay（接管前等待前台渲染任务退出并释放重资源）
#include "freertos/task.h"

namespace app {

// 设备标识（F-11）：与 WS 握手 / OTA 请求头同款 MAC 取法与 12 位十六进制格式
// （esp_read_mac ETH 回落 STA，与 ws_service.cc / ota_service.cc 同源）。
// 置于 app 命名空间公开（非匿名）：today 请求复用同源格式的 MAC，避免另造取法。
std::string DeviceIdString() {
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_ETH) != ESP_OK) {
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
    }
    char mac_str[13] = {0};
    snprintf(mac_str, sizeof(mac_str), "%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return mac_str;
}

namespace {

// 唤醒来源归一日志标记（与表现端口 / StartChat 一致，AC-5 / AC-16 判据依赖）。
constexpr char kWakeTag[] = "wake";
// 板级输入源（按键 / 控制台 wake 命令）不含唤醒词文本：用默认唤醒词串（等效输入源口径）。
constexpr char kDefaultWakeWord[] = "hi";

// 显示字体路径与基础字号（font-render REQ-12 / D-FONT-07）：字体加载由应用层承担，板级与
// 框架只提供绘制口子；后续更换字体只需改这里（路径指向 /assets/font/ 下任意 TTF 子集）。
// 多字体回落：主字体为拉丁子集（font_latin.ttf，ASCII/数字/标点），回落字体为中文常用字子集
// （font_cjk_common.ttf，GB2312 常用字），两者经 display_font 引擎链式回落（D-FONT 多字体方案）。
constexpr const char* kDisplayFontPath = "/assets/font/font_latin.ttf";
constexpr const char* kDisplayCJKFontPath = "/assets/font/font_cjk_common.ttf";
constexpr int kDisplayFontBaseSize = 40;

// 数字人自动接管总开关（specs/digital-human REQ-4 单开关；app-manager REQ-9/10，2026-10-15 修订）：
// true  = 进入运行界面（钟表 / 待机 / 会话）即自动呈现数字人并全程接管画面；
// false = 关闭自动接管：启动后屏幕呈现钟表应用画面（钟面），wake 后呈现小智会话界面
//         （用户 2026-10-15 拍板"启动后进入钟表状态，wake 后进入 xiaozhi"落实到显示层）。
//         数字人呈现能力不废除——REPL `human <emotion|on|off>` 命令驱动与服务端表情
//         临时呈现（PushServerEmotion + 3s 交还定时器）均保留；本开关正是 REQ-4 认可的
//         "关闭即完全回到仅命令驱动行为"回归路径（不删代码、不改其他逻辑）。
constexpr bool kDigitalHumanAutoEnter = false;

}  // namespace

// 返回本类持有的派生上下文（借用语义：框架只引用、不释放，REQ-32⑤）。
framework::DeviceCtx* App::CreateContext() { return &ctx_; }

// 返回本类持有的派生状态机；该实例已在构造时绑定唯一上下文（sm_{ctx_}），故不使用形参。
framework::StateMachine* App::CreateMainStateMachine(framework::DeviceCtx& ctx) {
    (void)ctx;
    return &sm_;
}

// 应用侧事件监听：基类已负责主轴状态机的通配自订阅（REQ-30④），此处只登记应用侧订阅者。
void App::SetupEventListeners() {
    // 矢量中文字体加载（font-render REQ-12 / D-FONT-07）：framework::App::Init 的装配顺序为
    // 步 0 Storage::Init（挂载 /assets）→ 步 ③ 本方法 → 步 ④ 板级 Init → OnBoardReady 首绘，
    // 故此处是应用侧「存储已挂载、尚未有任何绘制」的唯一切口，字体在此加载可保证启动文案
    // 即用矢量字形。加载失败仅告警不阻断启动（文字按占位宽度前进，REQ-4/11 目标保留）。
    if (!DisplayFontLoadFromFile(kDisplayFontPath, kDisplayFontBaseSize)) {
        ESP_LOGW("app", "display font load failed: %s", kDisplayFontPath);
    }
    if (!DisplayFontLoadCJKFromFile(kDisplayCJKFontPath, kDisplayFontBaseSize)) {
        ESP_LOGW("app", "cjk display font load failed: %s", kDisplayCJKFontPath);
    }

    // 主题更新 / 睡眠主题 / 唤醒词下载 / OTA 四个低频下载已合并为共享下载 worker
    // （app::SharedDownloadService，2026-11-21 内存治理）：各自不再开机预创建常驻任务，
    // 改为首次投递时懒加载一块统一 20KB 片内栈（省 ~52KB、消除碎片、避开 esp_wifi_init
    // 抢占）。此扩展点不再需要 Startup() 预创建；栈锁片内、不回退 PSRAM（读 flash 红线）。

    // 网络轴（云端会话）与主轴**并列订阅同一网络 base**：同一事件被两个订阅者各自完整
    // 收到（REQ-14②）。
    Listen(framework::kNetworkEventBase, &net_sm_);
    // C 轴真源（`ctx.net.cloud`）由**应用域云端会话事件**维护（`app_net_state` 的 NextState
    // 默认实现认 kAppEventBase：kCloudUp ⇒ C2 / kCloudConnecting ⇒ C1 / kCloudDown ⇒ C0，
    // REQ-42④）；故网络轴**必须同时订阅应用域 base** —— 仅订阅网络链路 base 时 C 轴真源永不
    // 更新，会使所有「云端是否就绪」的判定（唤醒上报 / 开机自动会话 REQ-8/9）恒落入离线分支。
    Listen(kAppEventBase, &net_sm_);

    // 配网服务（wifi-provisioning REQ-11）：已由 framework::App 默认装配启动（框架能力，
    // 订阅早于本类，不必在此重复启动）；应用侧只需在 AppStateMachine 内响应配网出口事件
    // （framework::kProvisionEventBase，REQ-47）。

    // OTA / 云端配置服务（ota 流程）：订阅网络链路事件；网络就绪后由本服务请求服务端
    // OTA 接口取得 ws 配置并注入 / 启动 WS（先于本类通配订阅，保证 OTA 流程在网络就绪时
    // 即被驱动）。
    ota_svc_.Start(this);
    reset_svc_.Start(this);  // 20261202_device-info-align 第二轮：factory_reset 命令订阅

    // 应用生命周期管理（app-manager REQ-3/7/8）：装配各应用并注册到管理器；
    // 各应用经 SetApp 获取 framework::App，Init 完成底层订阅（网络校时 / 云端事件 / 空闲定时器）。
    clock_app_.SetApp(this);    // ClockApp：订阅网络就绪一次性校时（clock-theme）
    xiaozhi_app_.SetApp(this);
    sleep_app_.SetApp(this);
    music_playback_app_.SetApp(this);
    alarm_app_.SetApp(this);   // AlarmApp：呈现层经其取板级 / 表情（moecat-remind F-7）
    reminder_app_.SetApp(this);  // ReminderApp：呈现 / 会话上行经其转发（第 5 轮，AC-41~43）
    pomodoro_app_.SetEntryApp(this);  // PomodoroApp：呈现层经其取板级 / 表情（第 5 轮 DEC-12d）
    // 番茄钟上行帧出口（第 5 轮 / AC-46）：notifications/evt-pomodoro 经小智会话 MCP 消息
    // 封装上行；会话未建时由 PomodoroApp 丢弃计数并记日志（不影响本地运行）。
    pomodoro_app_.SetSender(
        [this](const std::string& payload) { xiaozhi_app_.SendMcpMessage(payload); });
    // 睡眠状态上报出口（sleep T-12 / embedded2-api §1.6）：经小智会话的 MCP 消息发送封装
    // 上行 notifications/sleep-state-changed；会话未建时由 SleepApp 丢弃并记日志（不阻塞迁移）。
    sleep_app_.SetSender(
        [this](const std::string& payload) { xiaozhi_app_.SendMcpMessage(payload); });
    clock_app_.Init();         // ClockApp：订阅网络就绪（一次性校时）
    xiaozhi_app_.Init();       // XiaozhiApp：装配会话协议 + 订阅云端事件 + 建空闲定时器
    sleep_app_.Init();         // SleepApp：订阅 music 信令 + 建 1s 节拍（时间文字 / 睡眠倒计时）
    music_playback_app_.Init();  // MusicPlaybackApp：订阅 music_playback 信令 + kCloudDown（断连退出）
    alarm_app_.Init();         // AlarmApp：装载本地副本 + 注册四工具 + 本地排程（F-7 / AC-35~36）
    reminder_app_.Init();      // ReminderApp：装载本地副本 + 注册四工具 + 间隔网格排程（AC-41~43）
    pomodoro_app_.Init();      // PomodoroApp：装载配置副本 + 注册三工具 + 状态机订阅（AC-44）
    app_manager_.Register(app::kClock, &clock_app_);
    app_manager_.Register(app::kAiChatting, &xiaozhi_app_);
    // 睡眠态（sleep T-9）：注册到睡眠二级态，由状态迁移（kSleepEnter / 手势）驱动 Start/Pause。
    app_manager_.Register(app::kSleepMode, &sleep_app_);
    // 音乐播放态（music-playback T-7 / embedded2-api C-1）：注册到音乐播放二级态，由状态迁移
    // （kMusicEnter / kMusicExit 信令事件）驱动 Start/Pause；进入态时 AppManager 对会话应用
    // 统一 Pause=停会话（C-3 结构性会话静默，零新增上行门控代码）。
    app_manager_.Register(app::kMusicPlaying, &music_playback_app_);
    // 番茄钟运行态（第 5 轮 / DEC-12d）：注册到独立全屏二级态，由状态迁移
    //（kPomodoroEnter / kPomodoroExit）驱动 Start/Pause/Resume/Stop 编排。
    app_manager_.Register(app::kPomodoro, &pomodoro_app_);

    // 共用视图门面（REQ-22，D-wake-view）：全画面唯一显示出口——表情暂态呈现（小智内部动作，
    // ShowEmote/ReleaseEmote 直接调用）与钟表常规画面（BeginDraw 事务）都经本视图渲染，
    // 互斥在视图内建；不订阅任何事件总线，应用之间零感知。
    emote_view_.Start(this);

    // 数字人 REPL 扩展（specs/digital-human REQ-5）：承载 `human` 命令，须早于步④ REPL 启动注册
    // （步③本方法先于板级 Init / REPL 启动）。仅选中 qemu 板（XIAOZHI_BOARD_QEMU_REPL）生效。
#ifdef XIAOZHI_BOARD_QEMU_REPL
    human_repl_ = std::make_unique<DigitalHumanRepl>(this);
    board_qemu::RegisterReplExtension(human_repl_.get());
#endif

    // 唤醒（收编重构 D-wake-absorb，design §2.2）：来源归一与检测开关已并入本类 —— 本类下方
    // 的通配订阅（kAnyEventBase / kAnyEventId）天然覆盖唤醒设备域 / 板级输入域 / 状态变化域，
    // 无需再装配独立 WakeService。
    // 本类自身即总线上的通用事件监听者：订阅「全部域的全部事件」，state 变化只是它收到的
    // 其中一个事件（kStateEventBase / kMainStateChanged），与设备事件 / 应用事件并列经同一套
    // (base, id) 过滤处理 —— 不存在「直接监听状态」的第二套机制（REQ-25）。
    // 状态机自身虽通配自订阅也会收到该事件，但 StateMachine::OnEvent 对其早返回，
    // 从机制上杜绝自激 / 递归（REQ-25④）。
    Bus().Subscribe(framework::kAnyEventBase, framework::kAnyEventId, this);
}

// 扩展点⑤（REQ-48）：板级就绪、启动域收尾之前的一次性呈现时机 —— 把启动文案画上屏。

// V11：服务端表情临时接管的交还定时器回调（REQ-10.5 / design §13.3）——表情播放
// 1–3s 结束回中性底座后，把画面交还前台（会话不被长期抢占）。arg 为 App 实例。
void App::EmoteReturnTimerCb(void* arg) {
    App* self = static_cast<App*>(arg);
    if (self == nullptr) {
        return;
    }
    // V19（REQ-20.1 / AC-42）：仅**临时接管**（TEMP）到点才交还。会话期归属为 SESSION，
    // 即便有残留定时器到点也不撤画面——否则播报中段被撤下、RenderTask 停转、口型不动。
    if (!dh_takeover_on_return_timer(self->dh_owner_)) {
        return;
    }
    self->EnterDigitalHuman("off");   // 内部将归属归零
}

// 交还完成事件的桥接回调（2026-11-05 关 cache 断言修复）：由 dhuman 渲染任务
// （TaskDomain::kPsramOnly，栈在 PSRAM）在 ReleaseVolatile 轻量释放后同步调用。
// 本函数**只做纯内存的事件投递**，绝不读 littlefs / NVS：真正的 Resume 在事件循环
// 任务 fw_evt（16KB 片内栈）的 App::OnEvent 中执行。若把 Resume 直接放在这里，
// 时钟皮肤重载会在 PSRAM 栈上下文触发 esp_task_stack_is_sane_cache_disabled() 断言并复位。
void App::PostDhReleaseDone(void* arg) {
    App* self = static_cast<App*>(arg);
    if (self == nullptr) return;
    // 正常释放路径与超时兜底路径可能并发到达，只允许一次投递（防重复 Resume 抢屏）。
    if (!dh_release_gate::ClaimOnce(self->dh_release_posted_)) return;
    const esp_err_t err = framework::EventBus::Instance().Post(
        kAppEventBase, static_cast<int32_t>(AppEventId::kDigitalHumanReleased), nullptr, 0);
    if (err != ESP_OK) {
        ESP_LOGW("app", "数字人交还完成事件投递失败（%d），前台恢复延后", static_cast<int>(err));
    }
}

void App::DhReleaseTimeoutCb(void* arg) {
    App* self = static_cast<App*>(arg);
    if (self == nullptr) return;
    // 定时器本身即超时判据；这里只再核「交还在途且渲染未空闲」，避免抢跑正常释放路径。
    if (!dh_release_gate::ShouldForceRelease(
            self->digital_human_.Unloading(), self->digital_human_.RenderIdle(),
            dh_release_gate::kDefaultTimeoutUs, dh_release_gate::kDefaultTimeoutUs)) {
        return;
    }
    ESP_LOGW("app", "数字人交还等待超时（渲染任务未回空闲），强制收尾并恢复前台");
    self->digital_human_.CancelUnloadForTimeout();
    self->PostDhReleaseDone(arg);
}

// 交还完成后的真正后置动作：仅由 App::OnEvent 在片内栈的 fw_evt 任务中调用。此时 PSRAM
// 已归位，再 Resume 被暂停前台（钟表）使其皮肤能重新装回。仅当被暂停者仍是当前前台才
// Resume，避免与会话应用抢屏（详见 EnterDigitalHuman off 分支注释）。数字人接管期间若被会话取代，
// AppManager 已将钟表置入 previous_，此处 Resume 会让两者争抢帧缓冲，故以 current() 校验拦截。
void App::ResumeAfterDhRelease(void* arg) {
    App* self = static_cast<App*>(arg);
    if (self == nullptr) return;
    Application* paused = self->dh_pending_resume_;
    self->dh_pending_resume_ = nullptr;
    if (paused == nullptr) {
        // 兜底恢复（2026-11-27 修复：30s 空闲退出会话后画面卡在数字人最后一帧）：
        // 会话期接管（SESSION）不暂停会话前台（EnterDigitalHuman 的会话特判），故
        // human_paused_app_ 为空 ⇒ dh_pending_resume_ 也为空，交还完成时无人恢复前台。
        // 而 AppManager 在状态迁回 kClock 时已把钟表置为 current_，其 Start/Resume 在
        // 数字人仍占 PSRAM 的那一刻执行，装载可能失败（foreground_=true / running_=false）；
        // 此后既没有状态迁移、也没有前台恢复，钟表就永久静止 = 屏幕冻结数字人末帧。
        // 故此处以当前前台上兜底重试一次（幂等：已在跑时 Resume 无副作用）。
        paused = self->app_manager_.current();
    }
    if (paused == nullptr || paused != self->app_manager_.current()) {
        return;   // 无前台可恢复，或期间已被其它应用取代（避免抢屏）
    }
    // 会话前台不得在此无唤醒词重启（会话中的临时表情交还走 3s 定时器路径，
    // 恢复会话会被当成新一次唤醒启动——REQ-10 违背项）。
    if (paused->State() == app::kAiChatting) {
        return;
    }
    paused->Resume();
}

// V19（REQ-20.1）：会话中判定——主轴当前态为会话态，或小智会话应用已运行（覆盖唤醒后
// 状态迁移尚未落定的窗口，保证会话首帧 neutral 也按会话口径处理，不被 3s 定时交还撤下）。
bool App::InSession() {
    return (Ctx().main == app::kAiChatting) || xiaozhi_app_.running();
}

void App::OnBoardReady() {
    framework::DisplayDevice* display =
        (GetBoard() != nullptr) ? GetBoard()->GetDisplay() : nullptr;
    if (display == nullptr) {
        return;
    }
    constexpr uint32_t kInk = 0xFFFFFFFF;  // 白
    display->Clear();
    display->DrawTextCentered("Booting...", kInk);
    display->Refresh();
    printf("[app] boot screen on: Booting...\n");

    // 时钟画布预留（2026-11-27 真机复盘）：boot 期 PSRAM 尚完整，先为钟面一次性切出
    // 2 × align16(边²×2B) 的常驻池，之后每次回钟表只做池内借还、零分配——根治
    // 「数字人长驻 + 堆碎片化 ⇒ 回钟表拿不到 2×259200B 连续块、钟表停在静止画面」。
    // 时序要求：必须早于数字人长驻预装载（kBootComplete → kDigitalHumanPreload），
    // 否则内存已被数字人工作集切碎；本回调正是板级 Init 成功、尚未广播 kBootComplete 的点。
    if (!clock_app_.PreallocateCanvas(display->Width(), display->Height())) {
        ESP_LOGW("app", "时钟画布预留失败（内存不足），回退运行期按需分配");
    }

    // 数字人渲染任务（specs/digital-human）：任务只在此装配一次；mode 默认关（轻睡不绘制），
    // 首条 REPL `human <动作>` 命令激活。显示无帧缓冲直取能力时任务内部静默降级。
    digital_human_.Start(this);

    // V21：语音活动事件装配（design §12.11；20261020_listen-on-uplink 起按来源分两路）——
    //   上行（用户说话）⇒ 数字人聆听反应（叠加聆听形态参数，嘴不动）；
    //   下行（服务端播报）⇒ 数字人口型开合。两向互斥，呈现层据此分辨"谁在说话"。
    xiaozhi_app_.SetUplinkSpeechListener(
        [this](bool speaking) { digital_human_.OnUplinkSpeechActivity(speaking); });
    xiaozhi_app_.SetDownlinkSpeechListener(
        [this](bool speaking) { digital_human_.OnSpeechActivity(speaking); });
    xiaozhi_app_.SetDownlinkAudioListener(
        [this](float rms, uint32_t dt_ms) { digital_human_.OnDownlinkAudio(rms, dt_ms); });
}

void App::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    // 数字人交还完成（2026-11-05）：本方法运行在 fw_evt 事件循环任务（16KB 片内栈），
    // 可安全执行时钟皮肤重载；dhuman 渲染任务（PSRAM 栈）只负责投递事件。
    if (base == kAppEventBase &&
        id == static_cast<int32_t>(AppEventId::kDigitalHumanReleased)) {
        ResumeAfterDhRelease(this);
        return;
    }

    // 唤醒失败出口：本次唤醒未成会话，撤销门禁受理标记（避免残留到后续无唤醒的云端会话）。
    if (base == kAppEventBase &&
        id == static_cast<int32_t>(AppEventId::kWakeFailed)) {
        wake_accepted_.store(false, std::memory_order_release);
    }

    // 数字人主题资源开机长驻预装载（20261110_dh-resident-load / AC-98~100）：boot 完成即
    // 转投预装载事件，把「读 littlefs 的装载」切到本片内栈事件循环上下文执行（关 cache
    // 红线：PSRAM 栈任务禁读 flash）。装载走与接管路径同一入口 EnsureLoaded（幂等；
    // 水位门禁不过 / 装载失败仅告警，回退「首次接管时装载」的延迟语义，不阻断启动）。
    // 时序（AC-98，事件队列顺序保证）：kBootComplete 分发中状态机 handler 先投
    // kMainStateChanged（驱动 AppManager 启动钟表装载皮肤），本事件后投、后处理，
    // 故数字人装载发生在时钟皮肤之后。
    if (base == kAppEventBase &&
        id == static_cast<int32_t>(AppEventId::kDigitalHumanPreload)) {
        if (!digital_human_.EnsureLoaded()) {
            ESP_LOGW("app", "数字人开机长驻预装载未完成（水位门禁/装载失败），回退首次接管时装载");
        }
        return;
    }

    // boot 完成（20261110_dh-resident-load）：转投数字人长驻预装载事件（见上分支）。
    // 本方法经通配订阅（kAnyEventBase）收到启动域事件；同轮 kBootComplete 分发中
    // 状态机 handler（订阅在前）已先投 kMainStateChanged，此处后投 ⇒ 预装载排在其后。
    if (base == framework::kSystemEventBase &&
        id == static_cast<int32_t>(framework::SystemEventId::kBootComplete)) {
        const esp_err_t post_err = framework::EventBus::Instance().Post(
            kAppEventBase, static_cast<int32_t>(AppEventId::kDigitalHumanPreload), nullptr, 0);
        if (post_err != ESP_OK) {
            ESP_LOGW("app", "数字人预装载事件投递失败（%s），回退首次接管时装载",
                     esp_err_to_name(post_err));
        }
        return;
    }

    // websocket2 / xiaozhi-service：云端会话轴（C 轴）的事件翻译已由小智会话服务承担
    // （main/xiaozhi）—— 传输层 `kConnected` 触发 hello 协商，协商成功才投「会话就绪」，
    // 断开 / 错误 / 协商超时投「会话回落」（websocket2 REQ-20）。本类不再翻译。

    // 网络链路就绪（kNetworkUp）：打印当前 IP（诊断）。
    if (base == framework::kNetworkEventBase &&
        id == static_cast<int32_t>(framework::NetworkDevice::kNetworkUp)) {
        framework::NetworkDevice* net =
            (GetBoard() != nullptr) ? GetBoard()->GetNetwork() : nullptr;
        if (net != nullptr) {
            const std::string ip = net->GetIp();
            printf("[framework-demo] network up, ip = %s\n",
                   ip.empty() ? "(unknown)" : ip.c_str());
        }
        // websocket2 / xiaozhi-service：云端会话轴（C 轴）由小智会话服务据**会话协商结果**
        // 驱动（连接中 / 就绪 / 回落三个应用事件），此处不再以 demo 桩直接投「会话就绪」。
        return;
    }

    // 有凭据但连接失败 ⇒ 回退配网态（REQ-45③ 迁移的触发翻译，20261025_moe-net-fix）：
    // 板级只广播断开事实（kNetworkDown + 结构化 kind），而「kNetworkConnectFailed ⇒ Running
    // 回退 A2」迁移（AppStateMachine::NextState）需要一个 Running 态的翻译者 —— ProvisionService
    // 只在配网态内消费网络事实，Running 下的确定性连接失败（密码错 / 认证 / 找不到 AP / 连接
    // 总超时）无人翻译时设备滞留 Clock 且永远无法重配网（moe 真机实测：坏凭据重启 30s 超时即卡死）。
    // 临时断线（kTemporary/kUnknown）不翻译：Running 稳态由消费方按既有降级路径处理，不抢重配。
    if (base == framework::kNetworkEventBase &&
        id == static_cast<int32_t>(framework::NetworkDevice::kNetworkDown)) {
        const auto* info =
            (payload != nullptr) ? framework::PayloadAs<framework::NetworkDownInfo>(payload) : nullptr;
        const bool deterministic =
            (info != nullptr) &&
            (info->kind == framework::NetworkFailureKind::kPassword ||
             info->kind == framework::NetworkFailureKind::kAuth ||
             info->kind == framework::NetworkFailureKind::kNoAp ||
             info->kind == framework::NetworkFailureKind::kTimeout);
        if (deterministic &&
            framework::PrimaryStateOf(Ctx().main) == framework::MainState::kRunning) {
            printf("[app] 网络确定性连接失败（kind=%d），回退配网态\n",
                   static_cast<int>(info->kind));
            Bus().Post(framework::kNetworkEventBase,
                       static_cast<int32_t>(framework::NetworkDevice::kNetworkConnectFailed),
                       nullptr, 0);
        }
        return;
    }

    // 演示桩的另一条触发路径（REQ-41⑥）：板级「确认键」⇒ 按当前停留态投递对应出口事件。
    // QEMU 板 REPL 落地后，可用 `ok` 命令人工驱动；与上面的自动投递互斥（当前态已迁移则无动作）。
    if (base == framework::kBoardEventBase &&
        id == static_cast<int32_t>(framework::Board::kConfirm)) {
        const framework::MainState cur = Ctx().main;
        if (cur == framework::MainState::kDeviceBindingMode) {
            printf("[demo] 模拟绑定服务：绑定成功 → 投递 kBindOk\n");
            Bus().Post(kAppEventBase,
                       static_cast<int32_t>(AppEventId::kBindOk),
                       nullptr, 0);
        }
        return;
    }

    // 唤醒来源归一（收编重构 D-wake-absorb + D-wake-direct，design §2.2，AC-5）：物理层语音检测
    // 与板级输入语义（按键 / REPL wake）均为板内归一后的逻辑事件，走同一收敛入口 EmitWakeRequest
    // 同步直调 StartChat，上层不区分"喊出来的还是按出来的"（不再经总线投归一事件）。
    if (base == framework::kWakeEventBase &&
        id == static_cast<int32_t>(framework::WakeDevice::EventId::kWakeWordDetected)) {
        const auto* info = framework::PayloadAs<framework::WakeWordInfo>(payload);
        EmitWakeRequest((info != nullptr) ? info->word : nullptr);
        return;
    }
    if (base == framework::kBoardEventBase &&
        id == static_cast<int32_t>(framework::Board::EventId::kVoiceListening)) {
        EmitWakeRequest(kDefaultWakeWord);
        return;
    }

    // 注：say / human 等「应用相关」REPL 命令已不經板级 kUserText / kHumanAction 语义事件中转，
    // 改由各应用在自身目录实现 board_qemu::ReplExtension（XiaozhiRepl / DigitalHumanRepl），
    // 经 app::App::SendUserText / HandleHumanCommand 直接进入应用（应用命令归位）。

    // 本类订阅了整条总线，此处只过滤出 state 变化事件（kStateEventBase / kMainStateChanged）；
    // 设备事件、应用事件等其它事件直接忽略 —— state 只是总线上的一个普通事件。
    if (base != framework::kStateEventBase) return;
    if (id != framework::kMainStateChanged) return;

    const auto* change = framework::PayloadAs<framework::MainStateChange>(payload);
    if (change == nullptr) return;

    // 无唤醒门禁（2026-11-28）：唤醒受理 / 音乐打断进会话态置位，会话结束复位。
    // 必须早于 app_manager_.OnStateChange——Start(xiaozhi) 会同步触发会话首帧表情，
    // 若晚于编排则首帧表情已被门禁拦下。kCloudUp 不改主轴，故无唤醒的自动会话不会置位。
    if (change->to == app::kAiChatting) {
        wake_accepted_.store(true, std::memory_order_release);
    } else if (change->from == app::kAiChatting) {
        wake_accepted_.store(false, std::memory_order_release);
    }

    // 检测开关随状态开合（收编重构 D-wake-absorb，REQ-5 / AC-16）：钟表 / 待机 / 睡眠 / 熄屏 ⇒ 开，
    // 其余（会话 / 配网 / 绑定 / 启动 / OTA 等）⇒ 关。该策略为**状态级**判定（覆盖非应用态
    // idle/sleep/screenoff），故保留在此，不归入应用生命周期（app-manager 偏差记录）。
    // 检测开合与生命周期编排的先后按**目标态检测位**动态决定（20261112 修复轮，wake D-CHA-02）：
    // 进关检测态（会话等）：先关检测（关唤醒采集），再编排（StartChat 随后自开编解码输入）；
    // 进开检测态（音乐播放/睡眠等）：先编排后开检测——会话 Pause=StopChat 会 StopInput 关编解码
    // 输入，若先开检测会被随后的 StopInput 压掉（音乐态喊唤醒词无响应，真机真检测路径）。
    if (DetectionEnabledFor(change->to)) {
        app_manager_.OnStateChange(change->from, change->to);
        SyncDetection(true);
    } else {
        SyncDetection(false);
        app_manager_.OnStateChange(change->from, change->to);
    }

    // 应用生命周期编排（app-manager REQ-4/5/6）：已在上面的检测开合分支内按「目标态检测位」
    // 决定先后顺序调用过一次（Pause/Start/Resume 全部在其中完成，Stop 由应用内部触发，见
    // XiaozhiApp 空闲超时）。**此处不得再次调用**——重复调用会让第二次必然命中
    // 「next 已是前台，忽略」，把小智空闲超时退出会话的真实编排日志淹没在误导性日志里
    // （2026-11-27 复盘：日志只剩「忽略」，误判为钟表未被恢复）。

    // 开发期直入数字人（REQ-8 / design §5.5.3，D-HUMAN-05）：**必须在 OnStateChange 之后**调用
    // —— AppManager 先完成本次迁移的前台切换（Start/Resume/Pause），数字人才拿得到正确的
    // current() 并暂停它；若顺序颠倒，暂停的会是上一个应用，画面随即被新前台应用覆盖。
    SyncDigitalHumanForState(change->to);

    // 演示桩（REQ-41⑥）：配网 / 绑定服务尚未落地（REQ-40⑤），此处在主轴**进入停留态后**
    // 模拟服务判定并投递出口事件，用于验证 A2 / A12 的出口闭合。
    if (change->to == framework::MainState::kDeviceBindingMode) {
        // 绑定前置提示（REQ-30/D20）：进入绑定模式即提示用户先绑定才能使用小智
        //（唤醒入口被 WakeTargetState 拦截、OTA 同步 kBindStateSynced 与 kCloudUp 兜底路径共用此处呈现）。
        ESP_LOGW("app", "设备未绑定：请先绑定才能使用小智");
        PlayPrompt(PromptId::kNeedBinding);
        // 绑定成功的完整语义包含本地缓存置位（REQ-42②：NVS 标记是绑定关系的本地缓存）。
        // 桩此前漏写 ⇒ 每次 kCloudUp 都重判"未绑定"反复弹绑定态并打断会话（REQ-27 修复）。
        printf("[demo] 模拟绑定服务：绑定成功 → 写入绑定缓存并投递 kBindOk\n");
        framework::storage::Storage::nvs().SetInt<uint8_t>(Binding::kBoundKey, 1);
        Bus().Post(kAppEventBase,
                   static_cast<int32_t>(AppEventId::kBindOk),
                   nullptr, 0);
    }
}

::NetworkInterface* WithDeviceAuth(::framework::NetworkDevice* net) {
    if (net == nullptr) {
        return nullptr;
    }
    // 进程内缓存一份包装（板级底层接口与设备 MAC 恒定）；底层接口未就绪透传空、不缓存。
    static framework::auth::AuthNetworkInterface* wrapped = nullptr;
    if (wrapped == nullptr) {
        ::NetworkInterface* inner = net->GetNetworkInterface();
        if (inner == nullptr) {
            return nullptr;
        }
        wrapped = new framework::auth::AuthNetworkInterface(
            inner,
            [] { return framework::auth::DeviceToken::GetToken(); },
            DeviceIdString());
    }
    return wrapped;
}

esp_err_t App::Init() {
    // 设备凭证持久化后端装配（F-11 · 20261109_device-http-auth）：基类装配步 0 已
    // Storage::Init（NVS 硬依赖失败早于本方法中断），此处把生产后端交给凭证单点——
    // 此后 OTA setToken 写穿透 NVS（data-model §12），重启直载兜底（AC-91）。
    static framework::auth::NvsTokenBackend s_nvs_token_backend;
    framework::auth::DeviceToken::SetBackend(&s_nvs_token_backend);

    // 调试用：每次启动清空整个 NVS 分区，强制设备进入配网模式（正式发布需移除）。
    // ESP_LOGW("app", "Erasing NVS flash at boot to force provisioning mode");
    // nvs_flash_deinit();
    // ESP_ERROR_CHECK(nvs_flash_erase());

    const esp_err_t err = framework::App::Init();
    if (err != ESP_OK) {
        return err;
    }
    // V11：服务端表情临时接管的 3s 交还定时器（REQ-10.5）。一次性、不休眠唤醒。
    const esp_timer_create_args_t emote_timer_args = {
        .callback = &App::EmoteReturnTimerCb,
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "emote_return",
        .skip_unhandled_events = false,
    };
    if (esp_timer_create(&emote_timer_args, &emote_return_timer_) != ESP_OK) {
        ESP_LOGW("app", "emote_return 定时器创建失败（服务端表情将不自动交还）");
        emote_return_timer_ = nullptr;
    }
    // 交还超时兜底定时器（2026-12-01 真机复盘）：一次性、不休眠唤醒；渲染任务卡在板级送显时
    // 由 esp_timer 任务（片内栈）强制收尾，避免 unloading_ 无人清理、前台永不恢复。
    const esp_timer_create_args_t dh_release_timer_args = {
        .callback = &App::DhReleaseTimeoutCb,
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "dh_release_timeout",
        .skip_unhandled_events = false,
    };
    if (esp_timer_create(&dh_release_timer_args, &dh_release_timeout_timer_) != ESP_OK) {
        ESP_LOGW("app", "dh_release_timeout 定时器创建失败（交还卡死时无兜底）");
        dh_release_timeout_timer_ = nullptr;
    }
    // 模拟注入绑定状态（REQ-30/D21，用户指定的开发期演示桩）：开发环境 NVS 无绑定缓存
    // （或 OTA 不可达）时，云端事件一达即判未绑定弹绑定模式打断调试；此处启动即把绑定
    // 缓存置为已绑定。必须在 framework::App::Init() 之后（Storage::Init 步 0 已挂载 NVS）、
    // 任何云端事件（OTA kBindStateSynced / kCloudUp）到达之前；真实绑定服务落地后移除。
    Binding::SetBound(true);
    ESP_LOGI("app", "开发期演示桩：已模拟注入绑定状态（bound=1）到 NVS");
    // 运行入口态（默认 kClock，由 AppStateMachine::RunningEntryState 决定）的首个应用，
    // 由 AppManager 在收到 kBootComplete → 入口态的 kMainStateChanged 时统一启动
    // （SetupEventListeners 已注册应用；本类只把状态变化转交管理器，app-manager REQ-7）。
    // 若入口态为 kAiChatting（开机自动会话），同样由该次状态变化驱动 Start(xiaozhi)。
    return ESP_OK;
}

bool App::UpdateDigitalHumanTheme(const char* url) {
    if (url == nullptr || url[0] == '\0') {
        ESP_LOGW("app", "UpdateDigitalHumanTheme: url 为空");
        return false;
    }
    DigitalHuman* dh = digital_human();
    if (dh == nullptr) {
        ESP_LOGW("app", "UpdateDigitalHumanTheme: 数字人未就绪");
        return false;
    }
    // 受理前现取板级网络接口（与 ClockApp::InjectNetworkIfNeeded 同款）：
    // ThemeUpdater 的 g_net_if 原先只在 DigitalHuman::EnsureLoaded() 注入，而开机
    // kDigitalHumanAutoEnter=false 且钟表态不接管画面 ⇒ EnsureLoaded() 永不执行，
    // 主题下发即报 "update failed: create http"（2026-11-07 moe 真机复盘）。
    // 注入放在受理入口而非 Init：framework::App::Init 步③ 早于步④ 板级装配，
    // 那时 GetBoard() 恒为 nullptr，注入会被静默跳过。
    framework::Board* board = GetBoard();
    framework::NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    if (net != nullptr) {
        ThemeUpdater::SetNetworkInterface(app::WithDeviceAuth(net));  // F-11：凭证包装接口
    } else {
        ESP_LOGW("app", "UpdateDigitalHumanTheme: 板级网络未就绪，本次下载将失败");
    }
    return dh->theme_updater().Update(url, /*reload=*/true);
}

// ── 唤醒收编（收编重构 D-wake-absorb，design §2.2，原 main/wake/ WakeService 并入）──

void App::EmitWakeRequest(const char* word) {
    const char* text = (word != nullptr && word[0] != '\0') ? word : kDefaultWakeWord;
    // 词名归一（2026-11-27 真机复盘）：esp-sr 的 get_word_name() 返回拼音词名，
    // 原样上报无语义——原始词值仅日志展示用途（WakeWordDisplayText 映射）。
    const std::string display = WakeWordDisplayText(text);
    // 上报文本解析（20261203_wakeword-match-source / AC-34）：取持久化词文本
    // （装载成功出口写入 NVS，与服务端识别匹配集合——wakenet.json 词表派生——
    // 恒同源），缺省回退默认词文本；等效输入源（按键/控制台 wake）同口径。
    char persisted[64] = {0};
    size_t persisted_len = sizeof(persisted);
    const esp_err_t got = framework::storage::Storage::nvs().GetStr(
        kWakeWordTextNvsKey, persisted, &persisted_len);
    const std::string report = ResolveWakeReportText(
        (got == ESP_OK) ? std::string(persisted) : std::string());
    ESP_LOGI(kWakeTag, "wake request: %s (report=%s)", display.c_str(),
             report.c_str());
    // 无唤醒门禁（2026-11-28）：受理即置位，覆盖「状态迁移尚未落定、会话首帧已推表情」的窗口。
    wake_accepted_.store(true, std::memory_order_release);
    // 唤醒词暂存（app-manager REQ-8）：状态机（亦订阅唤醒事件）会据其迁移到 kAiChatting，
    // 由 AppManager 经 Start(xiaozhi) 把唤醒词随会话上报。本类不再直接开会话，避免与
    // 状态驱动的启停编排重复触发。
    xiaozhi_app_.SetPendingWakeWord(report);
    // 20261128_speaking-half-duplex-wake / AC-172：会话内（播报期）唤醒命中时，主轴目标态
    // 仍是 kAiChatting、不会迁移 → 状态机不会再触发 Start。故会话内直接重入 StartChat
    // （其 is_wake && running_ 分支已实现 abort + 本地反馈 + 唤醒词上报，REQ-13/AC-13）；
    // 非会话态仍只暂存唤醒词，交给状态机迁移驱动。
    if (InSession()) {
        xiaozhi_app_.StartChat(report);
    }
}

void App::SetPlaybackWakeDetection(bool enable) {
    // 20261128_speaking-half-duplex-wake / AC-172：播报期由 XiaozhiApp 在 playing_ 边沿调用，
    // 只做硬件 wake 启停（不改主轴状态机的 DetectionEnabledFor 策略）。
    SyncDetection(enable);
    ESP_LOGI(kWakeTag, "playback wake detection=%s", enable ? "on" : "off");
}

void App::SyncDetection(bool enable) {
    framework::WakeDevice* wake =
        (GetBoard() != nullptr) ? GetBoard()->GetWake() : nullptr;
    if (wake == nullptr) {
        return;   // 能力缺失（未选板 / 板未提供）：静默跳过，不崩（AC-3）
    }
    const esp_err_t err = enable ? wake->StartDetection() : wake->StopDetection();
    if (err != ESP_OK) {
        ESP_LOGW(kWakeTag, "detection 切换失败 (err=%d)", static_cast<int>(err));
        return;
    }
    ESP_LOGI(kWakeTag, "detection=%s", enable ? "on" : "off");
}

bool App::DetectionEnabledFor(framework::MainState state) {
    // 需要检测的态：钟表（待机界面）/ 待机 / 睡眠 / 熄屏（REQ-5 / AC-16）。
    // 音乐播放态（20261122_music-afe-bargein 修订）：**移出独立检测集合**——音乐态唤醒/
    // 打断改由 MusicPlaybackApp 的 AFE 通路承载（AEC 后信号检出，裸麦路径被大音量音乐
    // 削波致聋的根治）；且 I2S RX 不支持多消费者，独立检测与音乐采集并发读会互相取半速
    // 碎帧，必须单宿主。监听通路装配失败时音乐态无语音打断（日志明示，按键/触摸出口不受影响）。
    if (state == kClock || state == kIdle || state == kSleepMode ||
        state == framework::MainState::kScreenOff) {
        return true;
    }
    // 会话 / 音乐 / 配网 / 绑定 / 启动 / OTA / 关机 / 故障 等：关闭检测（避免误触发 / 多消费者冲突）。
    return false;
}

// ── 开发期直入数字人（REQ-8 / design §5.5，D-HUMAN-01~05）──

// 接管 / 交还画面的唯一入口（D-HUMAN-02）：REPL `human` 命令与状态驱动的自动路径共用。
// 修复 2026-10-09：原实现误用 digital_human_.Active()（启动即为 true，仅供渲染 Loop）做接管边沿，
// 导致 human on 永不触发前台暂停、钟表持续盖屏。改用 human_takeover_ 标志表达「屏幕接管态」，
// 与引擎运行态解耦。
void App::EnterDigitalHuman(const char* action) {
    if (action == nullptr || action[0] == '\0') return;
    const bool is_off = (std::strcmp(action, "off") == 0);
    const bool is_on = (std::strcmp(action, "on") == 0);

    if (is_off) {
        if (!human_takeover_) {
            return;  // 未接管，无需交还
        }
        human_takeover_ = false;
        // V19（REQ-20.4 / AC-44）：交还即归零接管归属——`human off` 无条件交还，优先于
        // 会话（SESSION）与临时（TEMP）归属，避免残留归属让后续会话接管判定失效。
        dh_owner_ = dh_takeover_on_manual_off();
        digital_human_.SetPresenting(false);  // 渲染 Loop 回到低频空转，不再抢 CPU
        // 内存预算（20261025）：交还画面即释放数字人主题 + 画布（约 5.5MB），
        // 让被暂停前台（钟表）能把时钟皮肤容器（约 1.3MB）重新装回 PSRAM。
        // 非阻塞 Unload（标记 unloading_，由渲染任务 idle 后真正释放），被暂停前台须等数字人内存
        // 真正归位再 Resume——否则 Resume 时 5.5MB 尚未释放、皮肤拿不到连续块而 NO_MEM 降级。
        // 故把 Resume 延后到「交还完成事件」（渲染任务释放资源后投递，见 digital_human.cc），
        // 既保证内存时序，又避免 Unload 调用方（esp_timer 定时器上下文）同步阻塞数秒。
        // 关键：回调只投递事件，真正的 Resume 由 fw_evt（片内栈）执行——dhuman 渲染任务
        // 栈在 PSRAM，不得在其上下文重载时钟皮肤（见 PostDhReleaseDone 注释）。
        Application* paused = human_paused_app_;
        human_paused_app_ = nullptr;
        dh_pending_resume_ = paused;
        dh_release_posted_.store(false, std::memory_order_release);
        digital_human_.SetReleaseDoneHandler(&App::PostDhReleaseDone, this);
        digital_human_.Unload();
        // 兜底计时在置标记之后启动：正常路径若先完成，PostDhReleaseDone 的幂等标记会吞掉
        // 定时器后续触发；异常路径则由定时器在 1s 后强制收尾。
        if (dh_release_timeout_timer_ != nullptr) {
            esp_timer_start_once(dh_release_timeout_timer_, dh_release_gate::kDefaultTimeoutUs);
        }
        return;
    }

    // 进入 / 保持在接管态：首入边沿暂停当前前台应用（钟表等）并补回中性底图，避免其与数字人
    // 抢写同一帧缓冲、且底图被前台 Clear 擦掉后只剩叠加层（无底图的脸）。
    if (!human_takeover_) {
        human_takeover_ = true;
        Application* fg = app_manager_.current();
        // 会话应用特判（app-manager REQ-10/11，design §8.1）：前台为小智会话（kAiChatting）时
        // 小猫与会话共存——不 Pause、不记 human_paused_app_。会话应用的启停只归 AppManager
        // 驱动：呈现层临时接管若停掉会话（Pause→StopChat），3s 交还时又会以无唤醒词方式
        // Resume 重启，唤醒进入的会话即被呈现层杀死（REQ-10 违背项，2026-10-15 修复）。
        // 非会话前台（钟表等）仍照旧暂停，避免与小猫争抢同一帧缓冲。
        if (fg != nullptr && fg->State() != app::kAiChatting) {
            fg->Pause();
            human_paused_app_ = fg;
            // 内存预算（20261025）：接管前先让被暂停的前台交还其大块常驻资源（时钟皮肤约
            // 1.3MB），再由 SetPresenting(true) 按需加载数字人主题（约 5MB）——8MB PSRAM 上
            // 两者不可同时常驻（实测皮肤会因拿不到连续块而降级为文本钟面）。
            // 2026-11-03 随机切换复盘：渲染任务收尾退出需要时间，首轮 Release 可能因任务
            // 未退而保守保留皮肤 ⇒ 紧接的数字人装载 NO_MEM 降级。改为「轮询到真正释放为止」：
            // 阻塞等时钟渲染任务退出并交还皮肤（约 1.3MB），上限放宽到约 1.5s（远小于任何会话/
            // 动画超时），确保内存时序正确再加载数字人。运行在接管路径（app 任务），不阻塞 esp_timer。
            int release_tries = 0;
            // 单次 ReleaseHeavyResources 内含 3s join 等待（kTaskJoinWaitMs，已覆盖 QEMU 慢帧），
            // 时钟任务最迟在一帧内退出并交还皮肤；留 3 次重试作兜底，上限约 9s（远小于会话/动画超时）。
            while (!fg->ReleaseHeavyResources() && release_tries++ < 3) {
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            if (release_tries >= 3) {
                ESP_LOGW("app", "接管前时钟皮肤释放超时（仍占 ~1.3MB），数字人装载可能 NO_MEM");
            }
        }
        digital_human_.ResetBase();  // 补回被前台擦掉的中性底图
        if (!digital_human_.SetPresenting(true)) {  // 接管：渲染 Loop 全速出画（仍 prio 3，但此时钟表已暂停）
            // 接管未成立（多为主题/画布加载失败）：必须把已施加到前台的动作全部回滚。
            // 否则「前台已停刷 + 皮肤已释放 + 数字人不出画」三相叠加 ⇒ 屏幕冻结在最后一帧，
            // 违背 F-7 的降级口径（两槽均不可用 ⇒ 降级为无渲染，不得阻断其他功能）。
            human_takeover_ = false;
            Application* paused = human_paused_app_;
            human_paused_app_ = nullptr;
            // 钟表 Resume ⇒ EnableForeground ⇒ EnterClock ⇒ EnsureSkin（ReleaseHeavyResources
            // 已把 skin_tried_ 复位），故释放掉的大块资源会在这里按需重装。
            if (paused != nullptr && paused == app_manager_.current()) {
                paused->Resume();
            }
            printf("[dhuman] 接管失败已回滚: fg=%s active=%d presenting=%d\n",
                   app_manager_.current() != nullptr ? "yes" : "none",
                   static_cast<int>(digital_human_.Active()),
                   static_cast<int>(digital_human_.Presenting()));
            return;
        }
        printf("[dhuman] 接管画面: fg=%s active=%d presenting=%d\n", fg != nullptr ? "yes" : "none",
               static_cast<int>(digital_human_.Active()),
               static_cast<int>(digital_human_.Presenting()));
    } else {
        // 幂等自愈：已在接管态时再敲 `human on` 也重画一次底图并确保渲染打开
        // （便于从花屏 / 底图被污染的状态恢复，且不必先 off 再 on）。
        digital_human_.ResetBase();
        const bool ok = digital_human_.SetPresenting(true);
        printf("[dhuman] 已在接管态(幂等重绘): active=%d presenting=%d\n",
               static_cast<int>(digital_human_.Active()),
               static_cast<int>(digital_human_.Presenting()));
        (void)ok;  // 已接管态下 presenting_ 必为真，SetPresenting 不会再走加载分支
    }
    // "on" 仅待机呈现（引擎默认中性态），不切情绪；其余为情绪/动作名，驱动引擎播放。
    if (!is_on) {
        digital_human_.PlayByName(action);
    }
}

// REPL `human clock`（开发期直入钟表）：手动进入钟表应用前台。
void App::EnterClockApp() {
    // 数字人正手动接管画面时，先交还（否则数字人 RenderTask 与钟表抢写同一帧缓冲，钟表进不了前台）；
    // 交还即 Resume 被暂停的前台（多为钟表本身），画面权属回到常规绘制路径。
    if (human_takeover_) {
        EnterDigitalHuman("off");
    }
    // 经状态机迁移到钟表态：仅运行一级态生效，由 AppManager 统一编排 Start/Resume；
    // 非运行态（配网 / 绑定 / 启动 / OTA 等）投递被状态机安全忽略（不切换、不打断）。
    Bus().Post(kAppEventBase,
               static_cast<int32_t>(AppEventId::kEnterClock),
               nullptr, 0);
}

// 随主轴状态迁移同步数字人呈现（D-HUMAN-05）：运行界面态自动呈现，其余态自动交还画面。
// 纯门控判定（开关 / 运行界面态集合 / 边沿去重）抽至 digital_human_gate.h，host 单元测试
// 直接覆盖（specs/digital-human AC-5 / T-UT5）；本函数只保留边沿执行。
void App::SyncDigitalHumanForState(framework::MainState to) {
    // D（2026-10-24 SleepMode 崩溃修复）：睡眠 / 熄屏两态**无条件**交还画面，优先级高于
    // 一切接管归属（MANUAL / TEMP / SESSION 一律），先于下面所有判定执行。
    // 依据不是"屏幕关了"——睡眠态屏幕是开着的（播服务端音乐/白噪声、表盘在显）——而是
    // sleep 组件的「屏幕单一属主」不变式：睡眠态由表盘独占屏幕，数字人若继续呈现即第二
    // 个绘制者，与表盘抢同一块屏幕/帧缓冲（见 digital_human_gate.h 的逐态说明）。
    // 缺口的成因（此前只在 owner==SESSION 时由会话结束分支交还，且 gate 在本开关下恒
    // kNoop）：AiChatting → SleepMode 时数字人未被交还，仍全速渲染并播放 LISTENING，
    // 与 stop chat / music 下行并发踩堆 ⇒ Double Exception 重启。
    if (app::digital_human_must_release_state(to)) {
        if (human_takeover_) {
            EnterDigitalHuman("off");   // 内部将归属归零（含 MANUAL / TEMP / SESSION）
        }
        return;
    }
    // V19（REQ-20.4 / AC-43）：会话结束交还——仅当接管由会话期表情激活引发（归属 SESSION）
    // 才在离开会话态时交还画面给前台（钟表等）；手动（MANUAL）与临时（TEMP）归属不动，
    // 分别由 `human off` 与 3s 定时器负责。本判定先于既有 gate，两者互不干扰（gate 在
    // kDigitalHumanAutoEnter=false 下恒 kNoop，本条仍生效）。
    if (to != app::kAiChatting && dh_takeover_on_session_end(dh_owner_)) {
        EnterDigitalHuman("off");   // 内部将归属归零
    }
    const DigitalHumanGate gate = digital_human_gate(kDigitalHumanAutoEnter, to, human_takeover_);
    if (gate == DigitalHumanGate::kEnter) {
        EnterDigitalHuman("on");    // 进入运行界面：自动待机呈现
    } else if (gate == DigitalHumanGate::kExit) {
        EnterDigitalHuman("off");   // 离开运行界面：交还画面给会话 / 熄屏等前台
    }
}

}  // namespace app
