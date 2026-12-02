// test_alarm_it_shim.cc — IT-9（AlarmFirmwareIT）/ IT-10（ReminderFirmwareIT）/
// IT-11（PomodoroFirmwareIT）的 C↔C++ 桥（moecat-remind T21 / 第 5 轮）。
//
// 测试体 test/alarm/test_alarm_firmware_it.c（IT-9）与 test_reminder_firmware_it.c /
// test_pomodoro_firmware_it.c（IT-10/11）是 C 文件；生产 C++ 对象（真实 AlarmApp /
// ReminderApp / PomodoroApp / AppStateMachine / McpServer / 存储门面）经本文件的
// extern "C" 桥暴露给测试。桥内**不桩任何生产逻辑**：状态机、存储（littlefs/NVS）、
// MCP 工具、排程与触发、阶段状态机全部为生产同源代码；服务端下发链以 MCP 消息桩直连
//（OnMessage 注入 + 发送出口捕获回包），时间注入只走 settimeofday（RTC 虚拟时钟）。
//
// 唯一替身（IT-10/11 新增，替身的是会话网络层 / 呈现转发，不是生产逻辑）：
//   · ItStubApp : app::App —— SendUserText 记数并返回 true（在线会话上行替身，AC-27
//     在线路径断言用）；PushServerEmotion 记数（替身数字人接管呈现链，避免 IT 触发
//     EnsureLoaded/渲染任务）。基类两方法已在 application.h 改 virtual（生产无派生类，
//     行为不变），经 ReminderApp/PomodoroApp 持有的 app::App* 派发到桩。
//   · ItBoardStub : framework::Board —— 板级聚合的最小装配适配：GetDisplay() 返回
//     test_dh_render_preview_qemu.cc 的**真实共享 QemuDisplayDevice**（dh_ut_shared_display，
//     同一 boot 只建一台），屏显绘制（Clear/DrawTextCentered/Refresh）走真实面板设备；
//     GetCodec() 缺省 nullptr（IT 无音频设备，铃声渲染后走时长折算延迟——与生产降级路径
//     同分支）。

#include "alarm_app.h"

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <sys/time.h>
#include <time.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

#include "app_device_context.h"  // app::DeviceCtx（唯一上下文，IT 直接持有）
#include "app_state_machine.h"   // app::AppStateMachine（真实生产状态机）
#include "app_states.h"          // app::kClock（测试预设运行二级态）
#include "application.h"         // app::App（在线桩基类；SetApp/SetEntryApp 形参类型）
#include "event_bases.h"         // kBoardEventBase
#include "mcp_server.h"          // framework::mcp::McpServer（真实 MCP 层）
#include "pomodoro_app.h"        // app::pomodoro::PomodoroApp（真实生产番茄钟）
#include "qemu_devices.h"        // board_qemu::QemuDisplayDevice（真实共享面板设备）
#include "reminder_app.h"        // app::reminder::ReminderApp（真实生产自定义提醒）
#include "storage.h"             // framework::storage::Storage（真实 littlefs + NVS）

// 共享显示设备取用点（test_dh_render_preview_qemu.cc；同一 boot 只建一台面板设备）。
extern "C" board_qemu::QemuDisplayDevice* dh_ut_shared_display(void);

namespace {

app::DeviceCtx g_it_ctx;                       // IT 唯一上下文（真实 AppStateMachine 引用它）
app::AppStateMachine* g_it_sm = nullptr;       // 真实生产状态机（kAlarmEnter/Exit 迁移）
app::alarm::AlarmApp* g_it_alarm = nullptr;    // 真实生产 AlarmApp（工具 / 副本 / 响铃）
std::string g_it_reply;                        // MCP 发送出口捕获的最新回包

// 回包捕获（sim 只替换服务端网络层：MCP JSON-RPC 文本直接落此处，不再经 WS 上行）。
void AlarmItReplyCapture(const std::string& payload) {
    g_it_reply = payload;
}

// ── IT-10/11：唯一替身（会话网络层 / 呈现转发 / 板级装配适配）─────────────────

// 在线桩（app::App 最小派生）：SendUserText 记数返回 true = 会话通道就绪的替身；
// PushServerEmotion 记数 = 表情呈现转发的替身（不进数字人接管链）。
class ItStubApp : public app::App {
public:
    // online_ 旗标（DEC-13 在线/离线分支切换）：true=会话就绪替身（SendUserText 计数返回
    // true）；false=离线替身（返回 false，调用方回退本地播报分支）。
    bool SendUserText(const std::string& text) override {
        (void)text;
        ++send_user_text_calls_;
        return online_;
    }
    void PushServerEmotion(const char* name) override {
        (void)name;
        ++push_emotion_calls_;
    }
    void SetOnline(bool online) { online_ = online; }
    int send_user_text_calls() const { return send_user_text_calls_; }
    int push_emotion_calls() const { return push_emotion_calls_; }

private:
    int send_user_text_calls_ = 0;
    int push_emotion_calls_ = 0;
    bool online_ = true;
};

// 板级装配适配（最小 Board）：显示返回真实共享 QEMU 面板设备；其余设备缺省降级
//（codec/network/rtc 均 nullptr——IT 无音频 / 网络栈，铃声与排程走生产降级分支）。
class ItBoardStub : public framework::Board {
public:
    esp_err_t Init() override { return ESP_OK; }
    void Poll() override {}
    const char* GetBoardType() const override { return "it_stub"; }
    framework::DisplayDevice* GetDisplay() override { return display_; }
    void SetDisplayForTest(framework::DisplayDevice* d) { display_ = d; }

private:
    framework::DisplayDevice* display_ = nullptr;
};

app::reminder::ReminderApp* g_it_reminder = nullptr;  // 真实生产 ReminderApp
app::pomodoro::PomodoroApp* g_it_pomo = nullptr;      // 真实生产 PomodoroApp
ItStubApp* g_it_stub_app = nullptr;                   // 在线桩（会话网络层替身）
ItBoardStub* g_it_board = nullptr;                    // 板级装配适配（真实显示设备）
std::string g_it_pomo_uplink;                         // evt-pomodoro 上行帧捕获（最新一帧）

void PomodoroItUplinkCapture(const std::string& payload) {
    g_it_pomo_uplink = payload;
}

// 运行二级态预设（钟表待机；等价启动完成后的运行态，供状态机受理 kPomodoroEnter）。
void ItEnsureRunningClockState() {
    g_it_ctx.main = app::kClock;
}

// IT 长驻对象一律落 PSRAM：同二进制的睡眠 T7 用例要 32KB 片内栈分配（IT-10 实测新增片内
// 分配会把它挤到 errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY），IT 对象无 DMA/ISR 诉求，PSRAM 足够。
template <typename T>
T* ItNewInPsram() {
    void* raw = heap_caps_malloc(sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (raw == nullptr) {
        return nullptr;
    }
    return new (raw) T();
}

}  // namespace

extern "C" {

// 环境就绪：Storage（真实 littlefs/NVS）→ 真实 AppStateMachine（自订阅总线）→ 真实
// AlarmApp（装载副本 + 注册四工具 + 本地排程）。幂等。
int alarm_it_env_ready(void) {
    if (framework::storage::Storage::Init() != ESP_OK) {
        return -1;
    }
    if (g_it_sm == nullptr) {
        g_it_sm = new app::AppStateMachine(g_it_ctx);
        if (g_it_sm->Init() != ESP_OK) {
            return -2;
        }
    }
    // 测试预设：运行二级态（钟表）。状态机仅初始化为 kBooting、未跑启动域分支，
    // 由测试显式置为可受理响铃的运行态（等价于启动完成后的钟表待机）。
    g_it_ctx.main = app::kClock;
    if (g_it_alarm == nullptr) {
        g_it_alarm = new app::alarm::AlarmApp();
        g_it_alarm->SetCtx(&g_it_ctx);  // app_ 保持空：呈现层降级，逻辑层全为生产代码
        auto& mcp = framework::mcp::McpServer::GetInstance();
        mcp.Activate();                 // 真实激活（ESP worker 执行策略随之装配）
        mcp.SetSender(&AlarmItReplyCapture);  // 发送出口替换为捕获（sim 服务端网络层）
        if (g_it_alarm->Init() != ESP_OK) {
            return -3;
        }
    }
    return 0;
}

// MCP 消息注入（服务端下发链的消息桩：tools/call / tools/list 均走真实 McpServer）。
int alarm_it_call(const char* jsonrpc) {
    if (jsonrpc == nullptr) {
        return -1;
    }
    g_it_reply.clear();
    framework::mcp::McpServer::GetInstance().OnMessage(std::string(jsonrpc));
    return 0;
}

// 等待回包（worker 执行策略为异步；按 id 记号轮询）。
int alarm_it_wait_reply(const char* id_token, int timeout_ms, char* out, int cap) {
    if (id_token == nullptr || out == nullptr || cap <= 0) {
        return -1;
    }
    for (int i = 0; i < timeout_ms / 10; ++i) {
        if (g_it_reply.find(id_token) != std::string::npos) {
            snprintf(out, (size_t)cap, "%s", g_it_reply.c_str());
            return static_cast<int>(g_it_reply.size());
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return -1;
}

// 本地副本读取（真实存储内存态；经 test-only 只读 getter）。
int alarm_it_copy_count(void) {
    return (g_it_alarm != nullptr) ? g_it_alarm->store_for_test().count() : -1;
}

int alarm_it_entry(int idx, int* slot, int* hour, int* minute, int* repeat, int* enabled,
                   char* label, int label_cap) {
    if (g_it_alarm == nullptr || idx < 0 || idx >= g_it_alarm->store_for_test().count()) {
        return -1;
    }
    const app::alarm::Entry& e = g_it_alarm->store_for_test().entries()[idx];
    if (slot != nullptr) *slot = e.slot;
    if (hour != nullptr) *hour = e.hour;
    if (minute != nullptr) *minute = e.minute;
    if (repeat != nullptr) *repeat = e.repeat;
    if (enabled != nullptr) *enabled = e.enabled;
    if (label != nullptr && label_cap > 0) {
        snprintf(label, (size_t)label_cap, "%s", e.label);
    }
    return 0;
}

// RTC 虚拟时钟注入 / 读取（装配同构：只动 guest 时钟，不动固件墙钟逻辑）。
void alarm_it_wall_set_ms(long long epoch_ms) {
    struct timeval tv {};
    tv.tv_sec = static_cast<time_t>(epoch_ms / 1000);
    tv.tv_usec = static_cast<suseconds_t>((epoch_ms % 1000) * 1000);
    settimeofday(&tv, nullptr);
}

long long alarm_it_wall_get_ms(void) {
    struct timeval tv {};
    gettimeofday(&tv, nullptr);
    return static_cast<long long>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}

// 主状态 / 抢占前状态（真实 AppStateMachine 的 ctx 投影）。
int alarm_it_state(void) {
    return static_cast<int>(g_it_ctx.main);
}

int alarm_it_saved_state(void) {
    return static_cast<int>(g_it_ctx.main_saved);
}

// 到点 / episode 注入（真实 OnTrigger / OnEpisodeTimeout 路径，仅跳过物理等待）。
void alarm_it_fire(void) {
    if (g_it_alarm != nullptr) {
        g_it_alarm->ForceTriggerForTest();
    }
}

void alarm_it_episode_timeout(void) {
    if (g_it_alarm != nullptr) {
        g_it_alarm->ForceEpisodeTimeoutForTest();
    }
}

// 板级触摸语义事件注入（moe 板触摸点击归一为 kVoiceListening 的同一事件通路）。
void alarm_it_post_touch(void) {
    framework::EventBus::Instance().Post(
        framework::kBoardEventBase, static_cast<int32_t>(framework::Board::kVoiceListening));
}

// 响铃会话观察（test-only getter）。
int alarm_it_ringing(void) {
    return (g_it_alarm != nullptr && g_it_alarm->ringing_for_test()) ? 1 : 0;
}

int alarm_it_ring_slot(void) {
    return (g_it_alarm != nullptr) ? g_it_alarm->ringing_slot_for_test() : -1;
}

int alarm_it_tone_kind(void) {
    return (g_it_alarm != nullptr) ? g_it_alarm->tone_kind_for_test() : -1;
}

int alarm_it_tone_renders(void) {
    return (g_it_alarm != nullptr) ? g_it_alarm->tone_renders_for_test() : 0;
}

// DM-7 元数据（live 缓存 + 真实 NVS 重载读回）。
int alarm_it_copy_ver(void) {
    return (g_it_alarm != nullptr) ? static_cast<int>(g_it_alarm->copy_ver_for_test()) : -1;
}

long long alarm_it_last_sync_ms(void) {
    return (g_it_alarm != nullptr) ? static_cast<long long>(g_it_alarm->last_sync_ms_for_test())
                                   : -1;
}

// 全新 AlarmStore 实例 Load（真实 NVS + littlefs 重载，等价重启恢复路径）。
int alarm_it_meta_reload(int* ver, long long* ms) {
    static app::alarm::AlarmStore reload;
    reload.Load();
    if (ver != nullptr) *ver = static_cast<int>(reload.copy_ver());
    if (ms != nullptr) *ms = static_cast<long long>(reload.last_sync_ms());
    return reload.count();
}

// ══ IT-10 ReminderFirmwareIT（moecat-remind 第 5 轮 / IP-10）══════════════════

// 环境就绪：Storage（真实 littlefs/NVS）→ 真实 ReminderApp（SetApp 空 = 离线态起步，
// 装载副本 + 注册四工具 + 本地排程）。MCP 单例与发送出口捕获与 IT-9 共用（幂等重设）。
int reminder_it_env_ready(void) {
    if (framework::storage::Storage::Init() != ESP_OK) {
        return -1;
    }
    if (g_it_reminder == nullptr) {
        g_it_reminder = ItNewInPsram<app::reminder::ReminderApp>();
        if (g_it_reminder == nullptr) {
            return -3;
        }
        g_it_reminder->SetApp(nullptr);  // 缺省离线态（断网口径）；⑥经 set_online 切换
        auto& mcp = framework::mcp::McpServer::GetInstance();
        mcp.Activate();
        mcp.SetSender(&AlarmItReplyCapture);
        if (g_it_reminder->Init() != ESP_OK) {
            return -2;
        }
    }
    return 0;
}

// 在线/离线路径切换（⑥）：online=1 → SetApp(在线桩)；online=0 → SetApp(nullptr)。
// 在线桩惰性创建（一次）；其 SendUserText 记数并返回 true（会话就绪替身）。
int reminder_it_set_online(int online) {
    if (g_it_reminder == nullptr) {
        return -1;
    }
    if (online != 0 && g_it_stub_app == nullptr) {
        g_it_board = ItNewInPsram<ItBoardStub>();
        if (g_it_board == nullptr) {
            return -2;
        }
        g_it_board->SetDisplayForTest(dh_ut_shared_display());
        g_it_stub_app = ItNewInPsram<ItStubApp>();
        if (g_it_stub_app == nullptr) {
            return -2;
        }
        g_it_stub_app->SetBoardForTest(g_it_board);
    }
    g_it_reminder->SetApp(online != 0 ? static_cast<app::App*>(g_it_stub_app) : nullptr);
    return 0;
}

// 在线桩 SendUserText 调用计数（替身侧观察，与 ReminderApp::notify_sends_ 互证）。
int reminder_it_online_sends(void) {
    return (g_it_stub_app != nullptr) ? g_it_stub_app->send_user_text_calls() : 0;
}

// 到点注入（真实 OnTrigger 路径：网格匹配 → 在线上行 / 离线播报，仅跳过物理等待）。
void reminder_it_fire(void) {
    if (g_it_reminder != nullptr) {
        g_it_reminder->ForceTriggerForTest();
    }
}

// 本地副本读取（真实 ReminderStore 内存态；经 test-only 只读 getter）。
int reminder_it_count(void) {
    return (g_it_reminder != nullptr) ? g_it_reminder->store_for_test().count() : -1;
}

// 按下标读条目字段（DM-7.1 形状；title/content 拷入调用方缓冲）。
int reminder_it_entry(int idx, int* slot, int* interval, int* sh, int* sm, int* eh, int* em,
                      int* days, int* enabled, char* title, int title_cap, char* content,
                      int content_cap) {
    if (g_it_reminder == nullptr || idx < 0 || idx >= g_it_reminder->store_for_test().count()) {
        return -1;
    }
    const app::reminder::Entry& e = g_it_reminder->store_for_test().entries()[idx];
    if (slot != nullptr) *slot = e.slot;
    if (interval != nullptr) *interval = e.interval_minutes;
    if (sh != nullptr) *sh = e.start_hour;
    if (sm != nullptr) *sm = e.start_minute;
    if (eh != nullptr) *eh = e.end_hour;
    if (em != nullptr) *em = e.end_minute;
    if (days != nullptr) *days = e.days;
    if (enabled != nullptr) *enabled = e.enabled;
    if (title != nullptr && title_cap > 0) snprintf(title, (size_t)title_cap, "%s", e.title);
    if (content != nullptr && content_cap > 0) snprintf(content, (size_t)content_cap, "%s", e.content);
    return 0;
}

// 播报观察（test-only getter）：在线上行计数 / 离线铃声渲染计数 / 最近屏显文字。
int reminder_it_notify_sends(void) {
    return (g_it_reminder != nullptr) ? g_it_reminder->notify_sends_for_test() : -1;
}

int reminder_it_tone_renders(void) {
    return (g_it_reminder != nullptr) ? g_it_reminder->tone_renders_for_test() : -1;
}

void reminder_it_screen_text(char* out, int cap) {
    if (out == nullptr || cap <= 0) return;
    if (g_it_reminder != nullptr) {
        snprintf(out, (size_t)cap, "%s", g_it_reminder->screen_text_for_test());
    } else {
        out[0] = '\0';
    }
}

// DM-7.1 元数据（live 缓存）。
int reminder_it_copy_ver(void) {
    return (g_it_reminder != nullptr) ? static_cast<int>(g_it_reminder->copy_ver_for_test()) : -1;
}

long long reminder_it_last_sync_ms(void) {
    return (g_it_reminder != nullptr)
               ? static_cast<long long>(g_it_reminder->last_sync_ms_for_test())
               : -1;
}

// 全新 ReminderStore 实例 Load（真实 NVS + littlefs 重载，等价重启恢复路径）。
int reminder_it_meta_reload(int* ver, long long* ms) {
    static app::reminder::ReminderStore reload;
    reload.Load();
    if (ver != nullptr) *ver = static_cast<int>(reload.copy_ver());
    if (ms != nullptr) *ms = static_cast<long long>(reload.last_sync_ms());
    return reload.count();
}

// ══ IT-11 PomodoroFirmwareIT（moecat-remind 第 5 轮 / IP-11）══════════════════

// 环境就绪：Storage → 真实 AppStateMachine（与 IT-9 共用同一实例，幂等）→ 运行二级态
// 预设（钟表待机）→ 真实 PomodoroApp（SetEntryApp(在线桩+板级适配) + 上行出口捕获 +
// 装载配置 + 注册三工具）。kPomodoroEnter/Exit 迁移由真实状态机处理（kAlarmEnter/Exit
// 同款机制：抢占存 DeviceCtx::main_saved、退出恢复）。
int pomodoro_it_env_ready(void) {
    if (framework::storage::Storage::Init() != ESP_OK) {
        return -1;
    }
    if (g_it_sm == nullptr) {
        g_it_sm = new app::AppStateMachine(g_it_ctx);
        if (g_it_sm->Init() != ESP_OK) {
            return -2;
        }
    }
    ItEnsureRunningClockState();
    if (g_it_pomo == nullptr) {
        if (g_it_board == nullptr) {
            g_it_board = ItNewInPsram<ItBoardStub>();
            if (g_it_board == nullptr) {
                return -3;
            }
            g_it_board->SetDisplayForTest(dh_ut_shared_display());
        }
        if (g_it_stub_app == nullptr) {
            g_it_stub_app = ItNewInPsram<ItStubApp>();
            if (g_it_stub_app == nullptr) {
                return -3;
            }
            g_it_stub_app->SetBoardForTest(g_it_board);
        }
        // REQ-22 显示门面装配（20261114_remind-screen-fix）：IT stub 场景无 application.cc
        // 全装配链，此处等价 EmoteView::Start（仅缓存 App 指针，幂等）——RenderFrame 经
        // 门面转发到真实共享 QEMU 面板。**必须无条件执行**（20261114 排查实录：误置于
        // stub 创建守卫内时，IT-10 先建 stub 会导致本行被跳过 → 门面 GetDisplay 恒空 →
        // 番茄钟渲染整体落空，fb 只剩 dh 残留帧）。
        g_it_stub_app->emote_view()->Start(g_it_stub_app);
        g_it_pomo = ItNewInPsram<app::pomodoro::PomodoroApp>();
        if (g_it_pomo == nullptr) {
            return -3;
        }
        g_it_pomo->SetEntryApp(g_it_stub_app);   // 呈现转发经桩；屏显走真实面板设备
        g_it_pomo->SetSender(&PomodoroItUplinkCapture);  // 上行帧出口捕获（sim WS 上行）
        if (g_it_pomo->Init() != ESP_OK) {
            return -2;
        }
    }
    return 0;
}

// 上行帧发送出口绑定切换（⑥ drops 路径）：bound=1 绑捕获、0 解绑（丢弃计数分支）。
void pomodoro_it_set_sender(int bound) {
    if (g_it_pomo == nullptr) return;
    if (bound != 0) {
        g_it_pomo->SetSender(&PomodoroItUplinkCapture);
    } else {
        g_it_pomo->SetSender(nullptr);
    }
}

// 最近捕获的上行帧（notifications/evt-pomodoro JSON 文本）。
void pomodoro_it_last_uplink(char* out, int cap) {
    if (out == nullptr || cap <= 0) return;
    snprintf(out, (size_t)cap, "%s", g_it_pomo_uplink.c_str());
}

// 运行态观察（test-only getter，真实 RunState 投影）。
int pomodoro_it_phase(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->phase_for_test() : -1;
}

int pomodoro_it_round(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->round_for_test() : -1;
}

int pomodoro_it_remaining_sec(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->remaining_sec_for_test() : -1;
}

int pomodoro_it_frames(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->frames_for_test() : -1;
}

int pomodoro_it_phase_alerts(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->phase_alerts_for_test() : -1;
}

int pomodoro_it_uplinks(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->uplinks_for_test() : -1;
}

int pomodoro_it_drops(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->uplink_drops_for_test() : -1;
}

int pomodoro_it_emotions(void) {
    return (g_it_stub_app != nullptr) ? g_it_stub_app->push_emotion_calls() : -1;
}

void pomodoro_it_screen_text(char* out, int cap) {
    if (out == nullptr || cap <= 0) return;
    if (g_it_pomo != nullptr) {
        snprintf(out, (size_t)cap, "%s", g_it_pomo->screen_text_for_test());
    } else {
        out[0] = '\0';
    }
}

// DM-7.2 配置副本读取（真实 PomodoroStore 内存态）。
int pomodoro_it_config(int* focus, int* rest, int* rounds) {
    if (g_it_pomo == nullptr) {
        return -1;
    }
    const app::pomodoro::Config& c = g_it_pomo->store_for_test().config();
    if (focus != nullptr) *focus = c.focus_minutes;
    if (rest != nullptr) *rest = c.rest_minutes;
    if (rounds != nullptr) *rounds = c.rounds;
    return 0;
}

long long pomodoro_it_last_sync_ms(void) {
    return (g_it_pomo != nullptr)
               ? static_cast<long long>(g_it_pomo->last_sync_ms_for_test())
               : -1;
}

// 1s 节拍立即推进一次（真实 OnTick：阶段切换 / 提醒 / 重绘 / 上行帧）。
// 真实 AppManager 入口仿真（20261114 缺陷修复回归锁）：IT 无 AppManager 生命周期编排，
// 由本桥调用生产 Start()（拉起 1s 周期节拍定时器 + 首帧重绘）——真实 esp_timer 周期回调
// 路径用例（pomodoro_it_real_timer_alert）据此跑真实调度上下文。
// 真实显示帧缓冲直读（20261114_remind-screen-fix 像素探针）：返回共享 QEMU 面板的
// framebuffer 指针与几何——探针用例断言 RenderFrame 的整帧像素产物（底色/文字纯度、
// 无残留噪声行）。仅 test-only 只读。
void* alarm_it_display_dev(void) {
    return (void*)dh_ut_shared_display();
}

int alarm_it_pomo_frames(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->frames_for_test() : -1;
}

// BeginDraw 门面可达性探针（经 stub app 的门面转发；1=可拿到绘制权）。
// 番茄钟在线/离线切换（DEC-13 两路径用例）：经共享 stub 的 online_ 旗标（entry_ 保持
// 指向 stub——RenderFrame 与离线回退分支都依赖 entry_ 非空）。
void pomodoro_it_set_online(int online) {
    if (g_it_stub_app != nullptr) {
        g_it_stub_app->SetOnline(online != 0);
    }
}

int pomodoro_it_ticks(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->ticks_for_test() : -1;
}

int pomodoro_it_transitions(void) {
    return (g_it_pomo != nullptr) ? g_it_pomo->transitions_for_test() : -1;
}

int pomodoro_it_notify_sends(void) {
    // 读 PomodoroApp 自己的成功语音计数（DEC-13 语义：在线 AlertRun 成功才 +1）——
    // 不能读共享 stub 的 send_user_text_calls（那是「尝试」计数：离线 AlertRun 调用
    // SendUserText 得到 false 也会 +1，混入即误报额外提醒）。
    return (g_it_pomo != nullptr) ? g_it_pomo->notify_sends_for_test() : -1;
}

int alarm_it_begin_draw_probe(void) {
    if (g_it_stub_app == nullptr) {
        return -1;
    }
    return g_it_stub_app->emote_view()->BeginDraw() ? 1 : 0;
}

void* alarm_it_display_fb(void) {
    framework::DisplayDevice* d = dh_ut_shared_display();
    return (d != nullptr) ? d->GetFramebuffer() : nullptr;
}

int alarm_it_display_w(void) {
    framework::DisplayDevice* d = dh_ut_shared_display();
    return (d != nullptr) ? d->Width() : 0;
}

int alarm_it_display_h(void) {
    framework::DisplayDevice* d = dh_ut_shared_display();
    return (d != nullptr) ? d->Height() : 0;
}

void pomodoro_it_app_start(void) {
    if (g_it_pomo != nullptr) {
        g_it_pomo->Start();
    }
}

// 停 1s 周期节拍（生产 Pause()，幂等）：启动节拍的用例收尾必须调用——否则泄漏的周期
// OnTick 会在后续用例的墙钟注入下产生额外阶段切换/提醒（20261114 排查实录）。
void pomodoro_it_app_pause(void) {
    if (g_it_pomo != nullptr) {
        g_it_pomo->Pause();
    }
}

void pomodoro_it_tick(void) {
    if (g_it_pomo != nullptr) {
        g_it_pomo->ForceTickForTest();
    }
}

}  // extern "C"
