// pomodoro_app.cc — 设备端番茄钟执行能力实现（moecat-remind 第 5 轮 / AC-44~46 / AC-21）。
//
// 判据全部在 pomodoro_core.h（零依赖内核，host 测试共用）；本文件只做 IDF 接线：
// MCP 工具注册（user_only 三工具，C-10 契约）/ littlefs + NVS 存储 / settimeofday 墙钟
// 校正 / 1s 节拍阶段状态机 / kPomodoro 全屏 app 状态屏显（DEC-12d，AppManager 编排）/
// 阶段结束铃声+表情提醒 / notifications/evt-pomodoro 上行帧（AC-46，失败不阻断本地运行）。

#include "pomodoro_app.h"

#include <esp_log.h>
#include <esp_check.h>
#include <esp_heap_caps.h>
#include <sys/time.h>
#include <time.h>

#include <cstdlib>
#include <cstring>
#include <new>

#include "alarm_ring.h"       // 内置铃声合成（meow，CHK-19 离线可响，复用）
#include "application.h"      // app::App（呈现转发：板级 / 表情）
#include "app_events.h"       // kAppEventBase / AppEventId（kPomodoroEnter/Exit）
#include "app_states.h"       // app::kPomodoro（二级业务态）
#include "device/board.h"     // framework::Board（GetDisplay / GetCodec 现取）
#include "mcp_server.h"       // framework::mcp::McpServer（user_only 工具注册）
#include "state_change.h"     // kStateEventBase / kMainStateChanged / MainStateChange
#include "task_launcher.h"    // framework::task（节拍定时器为 esp_timer，无需任务）

namespace app {
namespace pomodoro {

namespace {

constexpr const char* kTag = "pomodoro_app";

// 阶段名（上行帧 params.phase；kIdle/kDone 仅出现在终态收尾帧）。
const char* PhaseName(Phase p) {
    switch (p) {
        case kFocus:
            return "focus";
        case kRest:
            return "rest";
        case kDone:
            return "done";
        default:
            return "idle";
    }
}

// 阶段结束提醒任务规格：8KB 片内栈（20261114 缺陷修复）——PhaseAlert 的表情装载链读
// littlefs + 铃声 codec 阻塞写循环、SendUplink 网络发送均为重活，不得在 esp_timer 回调
//（~4KB 浅栈任务）执行（沿 AlarmApp「esp_timer 任务栈浅禁重载」先例）。仅阶段切换/完成
// 时 rare-fire（非 1s 常驻）。
constexpr framework::task::TaskSpec kAlertTaskSpec{"pomo_alert", 8192, 5, -1,
                                                   framework::task::TaskDomain::kInternalFirst,
                                                   framework::task::TaskCriticality::kOptional};

constexpr int kPhaseNameMax = 8;

// 提醒任务参数（堆分配、任务入口消费后即删）。
struct AlertTaskArg {
    PomodoroApp* self;
    char phase[kPhaseNameMax];
    int round;
    int remaining;
};

// 屏显阶段文案（DEC-12d：倒计时 + 阶段 + 第 N/rounds 轮）。
const char* PhaseLabel(Phase p) {
    switch (p) {
        case kFocus:
            return "专注";
        case kRest:
            return "休息";
        case kDone:
            return "完成";
        default:
            return "番茄钟";
    }
}

}  // namespace

// ── 装配与生命周期 ───────────────────────────────────────────────────────────

PomodoroApp::~PomodoroApp() {
    if (tick_timer_ != nullptr) {
        esp_timer_stop(tick_timer_);
        esp_timer_delete(tick_timer_);
    }
}

esp_err_t PomodoroApp::Init() {
    if (inited_) {
        return ESP_OK;
    }
    // 本地配置副本装载（缺文件/损坏按缺省 25/5/4，DM-7.2）。
    store_.Load();
    run_.config = store_.config();

    // 三个 user_only MCP 工具（AC-44：不在 tools/list 上报，服务端 skip_has_tool=True 直调）。
    RegisterMcpTools();

    // 1s 节拍定时器（周期；Start/Pause 控启停，Stop 复位）。
    esp_timer_create_args_t tick_args{};
    tick_args.callback = &PomodoroApp::TickTimerCb;
    tick_args.arg = this;
    tick_args.name = "pomo_tick";
    if (esp_timer_create(&tick_args, &tick_timer_) != ESP_OK) {
        ESP_LOGE(kTag, "节拍定时器创建失败");
        return ESP_FAIL;
    }

    // 主状态变化观察：外部迁出 kPomodoro（如关机/熄屏抢占）→ 停机复位（不恢复原态——
    // 新状态已接管画面；自身 kPomodoroExit 驱动的迁移在到达前已停机，自然跳过）。
    framework::EventBus::Instance().Subscribe(framework::kStateEventBase,
                                              framework::kMainStateChanged, this);

    inited_ = true;
    ESP_LOGI(kTag, "PomodoroApp 就绪（配置 %d/%d/%d，last_sync_ms=%lld）", store_.config().focus_minutes,
             store_.config().rest_minutes, store_.config().rounds,
             (long long)store_.last_sync_ms());
    return ESP_OK;
}

framework::MainState PomodoroApp::State() const { return kPomodoro; }

esp_err_t PomodoroApp::Start() {
    // 进入前台：起 1s 节拍 + 立即重绘一帧（DEC-12d 全屏倒计时）。
    if (tick_timer_ != nullptr) {
        esp_timer_stop(tick_timer_);
        // 启动返回值检查（L4 纪律）：周期节拍起不来 = 倒计时静止（用户报告的症状形态之一）。
        if (esp_timer_start_periodic(tick_timer_, 1000000) != ESP_OK) {  // 1s
            ESP_LOGE(kTag, "周期节拍启动失败（倒计时不走）");
        }
    }
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        RenderFrame();
    }
    ESP_LOGI(kTag, "番茄钟前台：phase=%d round=%d", static_cast<int>(run_.phase), run_.round);
    return ESP_OK;
}

esp_err_t PomodoroApp::Pause() {
    // 让出前台：停节拍（运行态保留；Resume 恢复节拍继续推算——阶段终点为墙钟绝对时刻）。
    if (tick_timer_ != nullptr) {
        esp_timer_stop(tick_timer_);
    }
    return ESP_OK;
}

esp_err_t PomodoroApp::Resume() {
    return Start();  // 恢复 = 重起节拍 + 重绘（幂等）
}

esp_err_t PomodoroApp::Stop() {
    // 应用生命周期结束（应用自身决定退出时由管理器路径调用）：终止运行态。
    std::lock_guard<std::mutex> guard(ops_mutex_);
    pomodoro::Stop(&run_);
    return ESP_OK;
}

// ── MCP 工具（AC-44，C-10 契约）─────────────────────────────────────────────

void PomodoroApp::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    using framework::mcp::kPropertyTypeInteger;
    using framework::mcp::kPropertyTypeString;
    using framework::mcp::Property;
    using framework::mcp::PropertyList;
    using framework::mcp::ReturnValue;

    // user_only：设备默认不在 tools/list 上报（大模型看不到），但 tools/call 仍可执行，
    // 与服务端 skip_has_tool=True 口径一致（AC-44）。server_now_epoch_ms 经 String 透传。
    mcp.AddUserOnlyTool(
        "self.pomodoro.config",
        "下发番茄钟配置到设备本地副本（单条幂等覆盖）并校正墙钟。参数：focus_minutes"
        "（15/25/45）、rest_minutes（5/10）、rounds（轮次）、server_now_epoch_ms（服务端"
        "当前毫秒时间戳，供墙钟校正）。成功返回 {ok}；参数非法返回错误、不改本地配置。",
        PropertyList({
            Property("focus_minutes", kPropertyTypeInteger),
            Property("rest_minutes", kPropertyTypeInteger),
            Property("rounds", kPropertyTypeInteger),
            Property("server_now_epoch_ms", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            Config c;
            c.focus_minutes = p["focus_minutes"].value<int>();
            c.rest_minutes = p["rest_minutes"].value<int>();
            c.rounds = p["rounds"].value<int>();
            int64_t server_now_ms = 0;
            const std::string now_s = p["server_now_epoch_ms"].value<std::string>();
            const bool has_now = !now_s.empty() &&
                                 (server_now_ms = strtoll(now_s.c_str(), nullptr, 10)) > 0;
            // ① 校验前置（AC-44：任一非法即回错误、不改配置）。
            if (!Validate(c)) {
                return std::string("番茄钟配置非法：focus_minutes 仅 15/25/45、"
                                   "rest_minutes 仅 5/10、rounds 越界");
            }
            if (!has_now) {
                return std::string("番茄钟配置非法：server_now_epoch_ms 缺失或非法");
            }
            // ② 墙钟校正（CHK-20）——先校正再落盘，保证阶段终点基准一致。
            if (!ApplyWallClock(server_now_ms)) {
                return std::string("番茄钟配置非法：server_now_epoch_ms 缺失或非法");
            }
            // ③ 配置副本更新 + littlefs 持久化（单条幂等覆盖，DEC-12c）。
            std::lock_guard<std::mutex> guard(ops_mutex_);
            const Config before = store_.config();
            store_.config() = c;
            if (store_.Persist() != 0) {
                store_.config() = before;  // 存储故障：回滚内存配置并回错误
                return std::string("番茄钟配置落盘失败，请重试");
            }
            store_.MarkSync(server_now_ms);
            run_.config = c;  // 运行态所用配置同步（下次 start 生效；运行中不改阶段终点）
            ESP_LOGI(kTag, "self.pomodoro.config → %d/%d/%d", c.focus_minutes, c.rest_minutes,
                     c.rounds);
            return std::string("{\"ok\":true,\"message\":\"番茄钟配置已更新\"}");
        });

    mcp.AddUserOnlyTool(
        "self.pomodoro.start",
        "驱动设备进入番茄钟运行态（专注第 1 轮，全屏屏显倒计时）。参数：无。"
        "成功返回 {ok}；本地配置非法返回错误。",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            int r = 0;
            {
                std::lock_guard<std::mutex> guard(ops_mutex_);
                r = pomodoro::Start(&run_, store_.config(), NowMs());
                if (r < 0) {
                    return std::string("番茄钟启动失败：本地配置非法");
                }
                if (r == 0) {
                    RenderFrame();  // 幂等 start：重绘一帧（运行态不变）
                }
            }
            // 投递进入事件须在锁外（状态机同步 Start 本应用 → 可能回调 Pause/Resume 取锁）。
            if (r > 0) {
                ESP_LOGI(kTag, "self.pomodoro.start → 专注第 1 轮（%d 分钟）",
                         store_.config().focus_minutes);
                PostEnter();
            }
            return std::string("{\"ok\":true,\"message\":\"番茄钟已开始\"}");
        });

    mcp.AddUserOnlyTool(
        "self.pomodoro.stop",
        "终止设备番茄钟运行态（DEC-12c：启停仅由服务端经下发链触发）。参数：无。"
        "成功返回 {ok}。",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            bool was_running = false;
            {
                std::lock_guard<std::mutex> guard(ops_mutex_);
                was_running = (run_.phase == kFocus || run_.phase == kRest);
                pomodoro::Stop(&run_);
            }
            // 仅运行中终止才迁出 kPomodoro（空闲态 stop 幂等无迁移）；投递须在锁外。
            if (was_running) {
                ESP_LOGI(kTag, "self.pomodoro.stop（运行中终止）");
                PostExit();
            }
            return std::string("{\"ok\":true,\"message\":\"番茄钟已停止\"}");
        });
}

// ── 墙钟与节拍（AC-44 / AC-45）──────────────────────────────────────────────

bool PomodoroApp::ApplyWallClock(int64_t server_now_epoch_ms) {
    if (server_now_epoch_ms <= 0) {
        return false;
    }
    struct timeval tv {};
    tv.tv_sec = static_cast<time_t>(server_now_epoch_ms / 1000);
    tv.tv_usec = static_cast<suseconds_t>((server_now_epoch_ms % 1000) * 1000);
    if (settimeofday(&tv, nullptr) != 0) {
        ESP_LOGW(kTag, "墙钟校正失败（settimeofday）");
        return false;
    }
    ESP_LOGI(kTag, "墙钟已按 server_now_epoch_ms 校正（%lld）", (long long)server_now_epoch_ms);
    return true;
}

int64_t PomodoroApp::NowMs() {
    struct timeval tv {};
    gettimeofday(&tv, nullptr);
    return static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
}

void PomodoroApp::TickTimerCb(void* arg) {
    static_cast<PomodoroApp*>(arg)->OnTick();
}

void PomodoroApp::OnTick() {
    ticks_.fetch_add(1);
    TickResult ev;
    bool alert = false;
    bool exited = false;
    int round = 0;
    int remaining = 0;
    char phase[kPhaseNameMax] = {0};
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        if (run_.phase != kFocus && run_.phase != kRest) {
            return;  // 非运行态：无重绘、无事件
        }
        // 每秒重绘倒计时（20261114_remind-screen-fix 缺陷修复：原实现在 Tick 事件分支之后
        // 才 RenderFrame——阶段未切换时 Tick 返回 false 直接 return，屏幕永远停在 Start()
        // 首帧，用户报「倒计时不走」）。全屏重绘仅显示绘制原语（无 flash 读/无阻塞 IO/无分配），
        // esp_timer 回调内安全；阶段结束提醒（铃声/表情）与上行帧一律任务化（见任务规格注释）。
        RenderFrame();
        if (!pomodoro::Tick(&run_, NowMs(), &ev)) {
            return;  // 本秒无阶段事件
        }
        // 第 rounds 轮休息归零（AC-18/AC-45）：本轮完成 → 终止运行态并迁出 kPomodoro。
        transitions_.fetch_add(1);
        if (ev.finished) {
            exited = true;
            pomodoro::Stop(&run_);
        }
        round = run_.round;
        remaining = RemainingSec(run_, NowMs());
        snprintf(phase, sizeof(phase), "%s", ev.finished ? "done" : PhaseName(run_.phase));
        alert = ev.phase_ended;  // 含 finished（终态帧 done）
    }
    if (alert) {
        StartAlertTask(phase, round, remaining);  // 锁外 Launch（重活在任务内执行）
    }
    if (exited) {
        ESP_LOGI(kTag, "第 %d 轮休息归零：本轮完成，退出番茄钟", round);
        PostExit();  // 状态机恢复抢占前状态（app_state_machine 处理 kPomodoroExit）
    }
}

// ── 阶段结束提醒任务（20261114 缺陷修复：esp_timer 回调浅栈禁重载）─────────────

void PomodoroApp::StartAlertTask(const char* phase, int round, int remaining) {
    auto* arg = new (std::nothrow) AlertTaskArg{this, {0}, round, remaining};
    if (arg == nullptr) {
        ESP_LOGW(kTag, "提醒任务参数分配失败（本轮无提醒/上行，状态机不受影响）");
        return;
    }
    snprintf(arg->phase, sizeof(arg->phase), "%s", phase);
    TaskHandle_t handle = nullptr;
    if (!framework::task::Launch(kAlertTaskSpec, &PomodoroApp::AlertTaskEntry, arg, &handle)) {
        delete arg;
        ESP_LOGW(kTag, "提醒任务创建失败（本轮无提醒/上行，状态机不受影响）");
    }
}

void PomodoroApp::AlertTaskEntry(void* arg) {
    auto* a = static_cast<AlertTaskArg*>(arg);
    if (a == nullptr) {
        framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
        return;
    }
    PomodoroApp* self = a->self;
    if (self != nullptr) {
        self->AlertRun(a->phase, a->round, a->remaining);
    }
    delete a;
    // 经 Launch(WithCaps) 创建：走 caps 版删除门面回收栈/TCB（2026-11-05 复盘纪律）。
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void PomodoroApp::AlertRun(const char* phase, int round, int remaining) {
    phase_alerts_.fetch_add(1);  // 阶段结束提醒已发生（在线语音 / 离线嘀嘀嘀均计）
    // 阶段结束设备提醒（DEC-13）：在线触发小智发起带感情的人文关怀语音提醒（按阶段取
    // 语气模板，经既有会话管线上行）——成功即以语音为提醒（不再本地嘀嘀嘀/表情）；
    // 失败（离线/会话未就绪）回退本地嘀嘀嘀（kToneBeep）+ 表情。
    bool voiced = false;
    if (entry_ != nullptr) {
        const char* tpl = nullptr;
        if (strcmp(phase, "rest") == 0) {
            tpl = "（温柔地）专注时间到了，喝口水休息休息一下吧～";
        } else if (strcmp(phase, "focus") == 0) {
            tpl = "（元气地）休息结束，准备开始下一轮专注啦～";
        } else if (strcmp(phase, "done") == 0) {
            tpl = "（开心地）番茄钟完成，为自己鼓个掌！";
        }
        if (tpl != nullptr && entry_->SendUserText(tpl)) {
            notify_sends_.fetch_add(1);
            ESP_LOGI(kTag, "阶段结束（在线语音提醒）：phase=%s「%s」", phase, tpl);
            voiced = true;
        }
    }
    if (!voiced) {
        PhaseAlert();  // 离线回退：嘀嘀嘀（kToneBeep）+ 表情
    }
    SendUplink(phase, round, remaining);  // AC-46 上行帧两路径均保持
}

// ── 屏显（DEC-12d：独立全屏 app 状态，倒计时 + 阶段 + 轮次）──────────────────

void PomodoroApp::RenderFrame() {
    frames_.fetch_add(1);
    if (entry_ == nullptr) {
        return;  // IT 逻辑层（无呈现）：状态与上行帧不受影响
    }
    // REQ-22 显示门面（20261114_remind-screen-fix 缺陷修复）：番茄钟屏显经 EmoteView 事务
    // 绘制——表情持有 / 数字人接管态 BeginDraw 返回 false → 放弃本拍（接管优先，REQ-4）。
    // 原实现直绘板级 display，与门面管线（clock / 数字人渲染）并发写帧缓冲 = 真机
    // 「样式错乱」（文字截断 + 底部噪声条纹）的根因。
    EmoteView* view = entry_->emote_view();
    if (view == nullptr || !view->BeginDraw()) {
        return;  // 无门面（装配缺位）/ 表情持有 / 接管态：本拍放弃
    }
    const int remain = RemainingSec(run_, NowMs());
    char line[96];
    snprintf(line, sizeof(line), "%02d:%02d", remain / 60, remain % 60);
    snprintf(screen_text_, sizeof(screen_text_), "%s %02d:%02d 第%d/%d轮", PhaseLabel(run_.phase),
             remain / 60, remain % 60, run_.round, store_.config().rounds);
    view->Clear();
    view->DrawTextCentered(line);                       // 倒计时 MM:SS
    view->DrawTextCenteredAt(PhaseLabel(run_.phase), 40);
    snprintf(line, sizeof(line), "%d/%d", run_.round, store_.config().rounds);
    view->DrawTextCenteredAt(line, 72);                 // 第 N/rounds 轮
    view->Refresh();
    view->EndDraw();
    // 亮屏（非像素内容，沿 AlarmApp 直调先例）。
    framework::DisplayDevice* disp =
        (entry_->GetBoard() != nullptr) ? entry_->GetBoard()->GetDisplay() : nullptr;
    if (disp != nullptr) {
        disp->SetBacklight(true);
    }
}

// ── 阶段结束提醒（DEC-12d：铃声/表情）与上行帧（AC-46）───────────────────────

void PomodoroApp::PhaseAlert() {
    if (entry_ == nullptr) {
        return;
    }
    entry_->PushServerEmotion("HAPPY");  // 表情提醒（本地呈现，离线零依赖）；AC-110 直连主题表情名（原 laughing 经退役映射落 HAPPY，行为等价）
    const size_t cap = alarm::ToneSampleCount(alarm::kToneBeep);
    auto* buf = static_cast<int16_t*>(
        heap_caps_malloc(cap * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) {
        buf = static_cast<int16_t*>(malloc(cap * sizeof(int16_t)));
    }
    if (buf == nullptr) {
        ESP_LOGW(kTag, "提醒铃声缓冲分配失败（本轮静音）");
        return;
    }
    const size_t n = alarm::ToneRender(alarm::kToneBeep, buf, cap);
    framework::CodecDevice* codec =
        (entry_->GetBoard() != nullptr) ? entry_->GetBoard()->GetCodec() : nullptr;
    if (n > 0) {
        if (codec == nullptr) {
            vTaskDelay(pdMS_TO_TICKS(static_cast<int>(n * 1000 / alarm::kToneRate)));
        } else {
            codec->StartOutput(nullptr, nullptr);
            size_t off = 0;
            while (off < n) {
                const int written = codec->Write(buf + off, static_cast<int>(n - off));
                if (written <= 0) {
                    vTaskDelay(pdMS_TO_TICKS(10));
                    continue;
                }
                off += static_cast<size_t>(written);
            }
            codec->StopOutput();
        }
    }
    heap_caps_free(buf);
}

void PomodoroApp::SendUplink(const char* phase, int round, int remaining_sec) {
    // 报文与 sleep-state-changed 同款信封（notifications 通道）；出口未绑定 / 会话未建时
    // 丢弃并计数——上行失败不影响本地运行（AC-46，配置真相在服务端 t_reminders）。
    char buf[192] = {0};
    snprintf(buf, sizeof(buf),
             "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/evt-pomodoro\","
             "\"params\":{\"phase\":\"%s\",\"round\":%d,\"remaining\":%d}}",
             phase, round, remaining_sec);
    if (sender_) {
        sender_(std::string(buf));
        uplinks_.fetch_add(1);
        return;
    }
    uplink_drops_.fetch_add(1);
    ESP_LOGI(kTag, "evt-pomodoro（未绑定发送出口，丢弃）: %s", buf);
}

// ── 状态机迁移与外部迁出 ────────────────────────────────────────────────────

void PomodoroApp::PostEnter() {
    // start 受理 → 抢占进入 kPomodoro（app_state_machine：保存原状态 → kPomodoro；
    // DEC-12d 独立全屏 app 状态，AppManager 随迁移编排 Start/Resume）。
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kPomodoroEnter));
}

void PomodoroApp::PostExit() {
    // stop / 第 rounds 轮完成 → 恢复抢占前状态（app_state_machine 处理 kPomodoroExit）。
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kPomodoroExit));
}

void PomodoroApp::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    if (base == framework::kStateEventBase && id == framework::kMainStateChanged &&
        payload != nullptr) {
        // 状态变化观察：本会话之外迁出 kPomodoro（如熄屏/关机抢占）→ 停机复位且不恢复
        //（新状态已接管画面）；自身 kPomodoroExit 驱动的迁移在到达前已停机，自然跳过。
        const auto* ch = static_cast<const framework::MainStateChange*>(payload);
        if (ch->from == kPomodoro && ch->to != kPomodoro) {
            std::lock_guard<std::mutex> guard(ops_mutex_);
            if (run_.phase == kFocus || run_.phase == kRest) {
                ESP_LOGI(kTag, "外部迁出番茄钟态（%s），停机复位", framework::ToString(ch->to));
                pomodoro::Stop(&run_);
            }
        }
    }
}

}  // namespace pomodoro
}  // namespace app
