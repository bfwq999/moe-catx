// alarm_app.cc — 设备端闹钟执行能力实现（moecat-remind F-7 / T19+T20 / AC-35~AC-39）。
//
// 判据全部在 alarm_core.h / alarm_ring.h（零依赖内核，host 测试共用）；本文件只做 IDF 接线：
// MCP 工具注册（user_only 四工具）/ littlefs + NVS 存储 / settimeofday 墙钟校正 /
// esp_timer 本地排程 / 响铃呈现（亮屏亮灯 + 内置铃声 + 开心笑表情）/ 事件闭合（触摸关闭）。

#include "alarm_app.h"

#include <esp_check.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <sys/time.h>
#include <time.h>

#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

#include "app_events.h"        // kAppEventBase / AppEventId（应用域服务语义事件）
#include "app_states.h"        // app::kAlarmRinging（响铃二级态）
#include "application.h"       // app::App（呈现转发：板级 / 表情）
#include "device/board.h"      // framework::Board（GetDisplay / GetLamp / GetCodec 现取）
#include "device/wake.h"       // framework::WakeDevice::kWakeWordDetected
#include "event_bases.h"       // kBoardEventBase / kWakeEventBase
#include "mcp_server.h"        // framework::mcp::McpServer（user_only 工具注册）
#include "shared_download.h"   // app::SharedDownloadService::SubmitUrgent（片内栈前插投递）
#include "state_change.h"      // kStateEventBase / kMainStateChanged
#include "task_launcher.h"     // framework::task::Launch / DeleteWithCaps（铃声任务仍用）

namespace app {
namespace alarm {

namespace {

constexpr const char* kTag = "alarm_app";

// 铃声任务规格：8KB 片内栈。任务内会经 app 入口调 PushServerEmotion（其装载链读
// littlefs）——按 2026-11-05 崩溃复盘纪律，「会读 flash 的任务」栈必须片内（本任务符合）。
constexpr framework::task::TaskSpec kRingTaskSpec{"alarm_ring", 8192, 5, -1,
                                                  framework::task::TaskDomain::kInternalFirst,
                                                  framework::task::TaskCriticality::kOptional};

// 到点分发作业（2026-11-29 复盘）：不再自建 kInternalFirst 短命任务——该域在片内连续块
// 不足时会回退 PSRAM，作业内 SendUserText→StartChat→Binding::IsBound 读 NVS 关 cache 即触发
// esp_task_stack_is_sane_cache_disabled 断言复位。改经 SharedDownloadService::SubmitUrgent
// 投递到共享 worker 的 20KB 片内静态栈（锁片内、不回退 PSRAM），并前插缩短排队延迟。

// 从可选整型字符串参数解析补丁值（C-8 update 的 hour?/minute?/repeat? 经
// kPropertyTypeString 透传：未发送 = 空串，发送 = 数字字串）。
bool ParseOptionalInt(const std::string& s, int* out) {
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    const long v = strtol(s.c_str(), &end, 10);
    if (end == s.c_str()) {
        return false;
    }
    *out = static_cast<int>(v);
    return true;
}

// 可选 enabled 参数（"true"/"false" 字串化透传；空 = 未发送）。
bool ParseOptionalEnabled(const std::string& s, int* out) {
    if (s == "true") {
        *out = 1;
        return true;
    }
    if (s == "false") {
        *out = 0;
        return true;
    }
    return false;
}

// 可选 int64 参数（server_now_epoch_ms 字串化透传；空/非法 = 不校正）。
bool ParseOptionalMs(const std::string& s, int64_t* out) {
    if (s.empty()) {
        return false;
    }
    char* end = nullptr;
    const long long v = strtoll(s.c_str(), &end, 10);
    if (end == s.c_str()) {
        return false;
    }
    *out = static_cast<int64_t>(v);
    return true;
}

// 铃声任务参数（堆分配、任务入口消费后即删；代数随参数下发，杜绝「起停竞态下任务
// 误认自己是当前呈现」——入口读到的代数恒为启动时刻那一代）。
struct RingTaskArg {
    AlarmApp* self;
    uint32_t gen;
    int tone_kind;
    App* app;
};

// 到点分发任务参数（DEC-13：在线叫床语音优先，离线回退响铃态）。
struct DispatchTaskArg {
    AlarmApp* self;
    int slot;
    int repeat;
    char label[kLabelMax];
    App* app;
};

}  // namespace

// ── 装配 ─────────────────────────────────────────────────────────────────────

AlarmApp::~AlarmApp() {
    ringing_ = false;
    pres_gen_.fetch_add(1);  // 在跑铃声任务代数不符即自行退出
    if (trigger_timer_ != nullptr) {
        esp_timer_stop(trigger_timer_);
        esp_timer_delete(trigger_timer_);
    }
    if (episode_timer_ != nullptr) {
        esp_timer_stop(episode_timer_);
        esp_timer_delete(episode_timer_);
    }
}

esp_err_t AlarmApp::Init() {
    if (inited_) {
        return ESP_OK;
    }
    // 本地副本装载（littlefs 本体 + NVS 元数据；首次开机空副本起步）。
    store_.Load();

    // 主状态来源：优先装配注入的 app 入口；QEMU IT（无完整装配链）经 SetCtx 注入。
    if (ctx_ == nullptr && app_ != nullptr) {
        ctx_ = &app_->Ctx();
    }

    // 四个 user_only MCP 工具（AC-35：不在 tools/list 上报，服务端 skip_has_tool=True 直调）。
    RegisterMcpTools();

    // 事件订阅：板级触摸 / 唤醒词 → 关闭响铃（AC-38）；状态变化 → 外部迁出停响（互斥）。
    auto& bus = framework::EventBus::Instance();
    bus.Subscribe(framework::kBoardEventBase,
                  static_cast<int32_t>(framework::Board::kVoiceListening), this);
    bus.Subscribe(framework::kWakeEventBase,
                  static_cast<int32_t>(framework::WakeDevice::EventId::kWakeWordDetected), this);
    bus.Subscribe(framework::kStateEventBase, framework::kMainStateChanged, this);

    // 本地排程定时器（esp_timer 一次性到点；本地墙钟由工具参数校正，AC-36）。
    esp_timer_create_args_t trig_args{};
    trig_args.callback = &AlarmApp::TriggerTimerCb;
    trig_args.arg = this;
    trig_args.name = "alarm_trig";
    if (esp_timer_create(&trig_args, &trigger_timer_) != ESP_OK) {
        ESP_LOGE(kTag, "排程定时器创建失败");
        return ESP_FAIL;
    }
    esp_timer_create_args_t ep_args{};
    ep_args.callback = &AlarmApp::EpisodeTimerCb;
    ep_args.arg = this;
    ep_args.name = "alarm_ep";
    if (esp_timer_create(&ep_args, &episode_timer_) != ESP_OK) {
        ESP_LOGE(kTag, "episode 定时器创建失败");
        return ESP_FAIL;
    }

    RescheduleLocked();
    inited_ = true;
    ESP_LOGI(kTag, "AlarmApp 就绪：本地副本 %d 条（copy_ver=%d）", store_.count(),
             store_.copy_ver());
    return ESP_OK;
}

// ── MCP 工具（AC-35，C-8 契约）───────────────────────────────────────────────

void AlarmApp::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    using framework::mcp::kPropertyTypeBoolean;
    using framework::mcp::kPropertyTypeInteger;
    using framework::mcp::kPropertyTypeString;
    using framework::mcp::Property;
    using framework::mcp::PropertyList;
    using framework::mcp::ReturnValue;

    // user_only：设备默认不在 tools/list 上报（大模型看不到），但 tools/call 仍可执行，
    // 与服务端 skip_has_tool=True 口径一致（AC-35，同 self.assets.update_and_reload 机制）。
    //
    // 参数类型说明：server_now_epoch_ms（≈1.76e12，超 int32）与 sync 的 alarms 数组经
    // kPropertyTypeString 透传（框架 MCP 层把非字符串 JSON 值无失真字串化），回调侧自行解析。
    mcp.AddUserOnlyTool(
        "self.alarm.add",
        "新增闹钟到设备本地离线副本并排程。参数：hour（0-23）、minute（0-59）、"
        "repeat（0-127 周位掩码，0=单次）、enabled（可选，缺省启用）、label（可选标签）、"
        "server_now_epoch_ms（服务端当前毫秒时间戳，供墙钟校正）。"
        "成功返回 JSON 文本携带本地槽位 slot（0-9）；参数非法或已满 10 条返回错误、"
        "不改本地副本。",
        PropertyList({
            Property("hour", kPropertyTypeInteger),
            Property("minute", kPropertyTypeInteger),
            Property("repeat", kPropertyTypeInteger),
            Property("enabled", kPropertyTypeBoolean, true),
            Property("label", kPropertyTypeString, std::string("")),
            Property("server_now_epoch_ms", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const int hour = p["hour"].value<int>();
            const int minute = p["minute"].value<int>();
            const int repeat = p["repeat"].value<int>();
            const bool enabled = p["enabled"].value<bool>();
            const std::string label = p["label"].value<std::string>();
            int64_t server_now_ms = 0;
            const bool has_now =
                ParseOptionalMs(p["server_now_epoch_ms"].value<std::string>(), &server_now_ms);

            // ① 校验前置（AC-35：任一非法即回错误、不改副本）。
            const int v = Validate(hour, minute, repeat, enabled ? 1 : 0);
            if (v != 0) {
                const char* why = (v == kErrTime)   ? "时间越界（hour 0-23 / minute 0-59）"
                                  : (v == kErrRepeat) ? "重复掩码越界（0-127）"
                                  : (v == kErrEnabled) ? "enabled 取值非法"
                                                       : "参数非法";
                return std::string("闹钟参数非法：") + why;
            }
            if (!has_now) {
                return std::string("闹钟参数非法：server_now_epoch_ms 缺失或非法");
            }
            if (store_.count() >= kMaxEntries) {
                return std::string("闹钟已达上限（10 条），拒绝新增");
            }

            // ② 墙钟校正（AC-36 / CHK-20）——先校正再落盘，保证排程基准一致。
            if (!ApplyWallClock(server_now_ms)) {
                return std::string("闹钟参数非法：server_now_epoch_ms 缺失或非法");
            }

            // ③ 内存副本写入（内核判据：分配最小空闲槽位）→ littlefs 持久化。
            std::lock_guard<std::mutex> guard(ops_mutex_);
            const int slot =
                Add(store_.entries(), store_.count_ref(), hour, minute, repeat, enabled ? 1 : 0,
                    label.c_str());
            if (slot < 0) {
                return std::string("闹钟新增失败（参数非法或已达上限）");
            }
            fired_once_[slot] = false;
            if (store_.Persist() != 0) {
                // 存储故障：回滚内存副本并回错误（不留下「内存有、盘上无」的分裂态）。
                Remove(store_.entries(), store_.count_ref(), slot);
                RescheduleLocked();
                return std::string("闹钟落盘失败，请重试");
            }
            // ④ 重排程（墙钟已校正，按本地推算最近触发时刻）。
            RescheduleLocked();
            char reply[192];
            snprintf(reply, sizeof(reply),
                     "{\"slot\":%d,\"message\":\"闹钟已添加\",\"hour\":%d,\"minute\":%d,"
                     "\"repeat\":%d,\"enabled\":%s,\"label\":\"%s\"}",
                     slot, hour, minute, repeat, enabled ? "true" : "false", label.c_str());
            ESP_LOGI(kTag, "self.alarm.add → slot=%d (%02d:%02d)", slot, hour, minute);
            return std::string(reply);
        });

    mcp.AddUserOnlyTool(
        "self.alarm.update",
        "按本地槽位更新设备闹钟（未给出的字段保持不变）并重新排程。参数：slot（0-9）、"
        "hour/minute/repeat/enabled/label（均可选）、server_now_epoch_ms。"
        "成功返回 JSON 文本携带 slot；槽位不存在或参数非法返回错误、不改本地副本。",
        PropertyList({
            Property("slot", kPropertyTypeInteger),
            Property("hour", kPropertyTypeString, std::string("")),
            Property("minute", kPropertyTypeString, std::string("")),
            Property("repeat", kPropertyTypeString, std::string("")),
            Property("enabled", kPropertyTypeString, std::string("")),
            Property("label", kPropertyTypeString, std::string("")),
            Property("server_now_epoch_ms", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const int slot = p["slot"].value<int>();
            Patch patch;
            int iv = 0;
            if (ParseOptionalInt(p["hour"].value<std::string>(), &iv)) {
                patch.has_hour = true;
                patch.hour = iv;
            }
            if (ParseOptionalInt(p["minute"].value<std::string>(), &iv)) {
                patch.has_minute = true;
                patch.minute = iv;
            }
            if (ParseOptionalInt(p["repeat"].value<std::string>(), &iv)) {
                patch.has_repeat = true;
                patch.repeat = iv;
            }
            int ev = 0;
            if (ParseOptionalEnabled(p["enabled"].value<std::string>(), &ev)) {
                patch.has_enabled = true;
                patch.enabled = ev;
            }
            const std::string label = p["label"].value<std::string>();
            if (!label.empty()) {
                patch.label = label.c_str();  // 空串 = 未发送（保持现值）
            }
            int64_t server_now_ms = 0;
            const bool has_now =
                ParseOptionalMs(p["server_now_epoch_ms"].value<std::string>(), &server_now_ms);

            std::lock_guard<std::mutex> guard(ops_mutex_);
            // ① 墙钟校正前置（发送即校正；缺失不阻塞——update 以字段修改为主责）。
            if (has_now) {
                ApplyWallClock(server_now_ms);
            }
            // ② 先在内存副本应用补丁（内核判据：合成新值整体校验，非法不改副本）。
            Entry snapshot[kMaxEntries];
            const int n_before = store_.count();
            memcpy(snapshot, store_.entries(), sizeof(Entry) * static_cast<size_t>(n_before));
            const int r = Update(store_.entries(), store_.count(), slot, patch);
            if (r != 0) {
                memcpy(store_.entries(), snapshot,
                       sizeof(Entry) * static_cast<size_t>(n_before)); // 内核已保证不改，防御性回滚
                return std::string("闹钟更新失败：") +
                       (r == kErrNoSlot ? "槽位不存在" : "参数非法（时间/掩码越界）");
            }
            fired_once_[slot] = false;  // 服务端改写后单次排除集失效
            if (store_.Persist() != 0) {
                memcpy(store_.entries(), snapshot,
                       sizeof(Entry) * static_cast<size_t>(n_before));
                RescheduleLocked();
                return std::string("闹钟落盘失败，请重试");
            }
            RescheduleLocked();
            const int idx = FindBySlot(store_.entries(), store_.count(), slot);
            char reply[192];
            if (idx >= 0) {
                snprintf(reply, sizeof(reply),
                         "{\"slot\":%d,\"message\":\"闹钟已更新\",\"hour\":%d,\"minute\":%d,"
                         "\"repeat\":%d,\"enabled\":%s}",
                         slot, store_.entries()[idx].hour, store_.entries()[idx].minute,
                         store_.entries()[idx].repeat,
                         store_.entries()[idx].enabled != 0 ? "true" : "false");
            } else {
                snprintf(reply, sizeof(reply), "{\"slot\":%d,\"message\":\"闹钟已更新\"}", slot);
            }
            ESP_LOGI(kTag, "self.alarm.update → slot=%d", slot);
            return std::string(reply);
        });

    mcp.AddUserOnlyTool(
        "self.alarm.delete",
        "按本地槽位删除设备闹钟并重新排程。参数：slot（0-9）。成功返回 JSON 文本携带 slot；"
        "槽位不存在返回错误。",
        PropertyList({
            Property("slot", kPropertyTypeInteger),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const int slot = p["slot"].value<int>();
            std::lock_guard<std::mutex> guard(ops_mutex_);
            Entry snapshot[kMaxEntries];
            const int n_before = store_.count();
            memcpy(snapshot, store_.entries(), sizeof(Entry) * static_cast<size_t>(n_before));
            const int r = Remove(store_.entries(), store_.count_ref(), slot);
            if (r != 0) {
                return std::string("闹钟删除失败：槽位不存在");
            }
            fired_once_[slot] = false;
            if (store_.Persist() != 0) {
                memcpy(store_.entries(), snapshot,
                       sizeof(Entry) * static_cast<size_t>(n_before));
                store_.set_count(n_before);  // 回滚条数
                RescheduleLocked();
                return std::string("闹钟落盘失败，请重试");
            }
            RescheduleLocked();
            char reply[96];
            snprintf(reply, sizeof(reply), "{\"slot\":%d,\"message\":\"闹钟已删除\"}", slot);
            ESP_LOGI(kTag, "self.alarm.delete → slot=%d", slot);
            return std::string(reply);
        });

    mcp.AddUserOnlyTool(
        "self.alarm.sync",
        "全量同步闹钟到设备本地离线副本（服务端为配置真相，覆盖本地）并校正墙钟。"
        "参数：server_now_epoch_ms、alarms（条目数组，每条 {slot,hour,minute,repeat,enabled,"
        "label}，≤10 条）。成功返回同步条数；任一条目非法返回错误、不改本地副本。",
        PropertyList({
            Property("server_now_epoch_ms", kPropertyTypeString),
            Property("alarms", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            int64_t server_now_ms = 0;
            if (!ParseOptionalMs(p["server_now_epoch_ms"].value<std::string>(), &server_now_ms)) {
                return std::string("闹钟同步参数非法：server_now_epoch_ms 缺失或非法");
            }
            const std::string alarms_json = p["alarms"].value<std::string>();
            // 内核 DecodeJson 吃 {"alarms":[...]} 包裹形状；工具入参是裸数组 → 包一层。
            const std::string wrapped = "{\"alarms\":" + alarms_json + "}";
            Entry incoming[kMaxEntries];
            const int m = DecodeJson(wrapped.c_str(), incoming, kMaxEntries);
            if (m < 0) {
                return std::string("闹钟同步参数非法：alarms 形状或字段越界（≤10 条）");
            }
            std::lock_guard<std::mutex> guard(ops_mutex_);
            Entry snapshot[kMaxEntries];
            const int n_before = store_.count();
            memcpy(snapshot, store_.entries(), sizeof(Entry) * static_cast<size_t>(n_before));
            // 全量覆盖（内核判据：槽位重复/越界/字段非法不改副本；slot 采用服务端下发值）。
            const int r = SyncReplace(store_.entries(), store_.count_ref(), incoming, m);
            if (r < 0) {
                return std::string("闹钟同步失败：下发列表非法（槽位重复或字段越界）");
            }
            for (bool& f : fired_once_) {
                f = false;  // 服务端为配置真相：全量覆盖后单次排除集重建
            }
            if (store_.Persist() != 0) {
                memcpy(store_.entries(), snapshot,
                       sizeof(Entry) * static_cast<size_t>(n_before));
                store_.set_count(n_before);  // 回滚条数
                RescheduleLocked();
                return std::string("闹钟落盘失败，请重试");
            }
            // DM-7 元数据：记录最后一次全量同步的 server_now_epoch_ms（墙钟校正基准之一）。
            store_.MarkSync(server_now_ms, 0);
            ApplyWallClock(server_now_ms);
            RescheduleLocked();
            char reply[96];
            snprintf(reply, sizeof(reply), "{\"message\":\"已同步 %d 条\"}", r);
            ESP_LOGI(kTag, "self.alarm.sync → %d 条（server_now=%lld）", r,
                     (long long)server_now_ms);
            return std::string(reply);
        });
}

// ── 墙钟与排程（AC-36）───────────────────────────────────────────────────────

bool AlarmApp::ApplyWallClock(int64_t server_now_epoch_ms) {
    int64_t sec = 0, usec = 0;
    if (!WallSplitMs(server_now_epoch_ms, &sec, &usec)) {
        return false;
    }
    struct timeval tv {};
    tv.tv_sec = static_cast<time_t>(sec);
    tv.tv_usec = static_cast<suseconds_t>(usec);
    if (settimeofday(&tv, nullptr) != 0) {
        ESP_LOGW(kTag, "墙钟校正失败（settimeofday）");
        return false;
    }
    ESP_LOGI(kTag, "墙钟已按 server_now_epoch_ms 校正（%lld）", (long long)server_now_epoch_ms);
    return true;
}

AlarmApp::WallNow AlarmApp::WallNowNow() {
    struct timeval tv {};
    gettimeofday(&tv, nullptr);
    const int64_t epoch_ms = static_cast<int64_t>(tv.tv_sec) * 1000 + tv.tv_usec / 1000;
    const time_t now_t = static_cast<time_t>(tv.tv_sec);
    struct tm tm_now {};
    localtime_r(&now_t, &tm_now);
    const int64_t tod_ms =
        (static_cast<int64_t>(tm_now.tm_hour) * 3600 + tm_now.tm_min * 60 + tm_now.tm_sec) * 1000 +
        epoch_ms % 1000;
    WallNow w;
    w.epoch_ms = epoch_ms;
    w.daystart_ms = epoch_ms - tod_ms;
    w.wday = tm_now.tm_wday;
    return w;
}

void AlarmApp::RescheduleLocked() {
    const WallNow now = WallNowNow();
    int64_t best = -1;
    for (int i = 0; i < store_.count(); ++i) {
        const Entry& e = store_.entries()[i];
        if (!ShouldRescheduleEntry(e, fired_once_[e.slot])) {
            continue;  // 停用条目不排程（DM-7）；单次已响条目本会话不再排程
        }
        const int64_t t =
            NextTriggerMs(e.repeat, e.hour, e.minute, now.wday, now.epoch_ms, now.daystart_ms);
        if (t >= 0 && (best < 0 || t < best)) {
            best = t;
        }
    }
    if (trigger_timer_ != nullptr) {
        esp_timer_stop(trigger_timer_);  // 未启动时返回错误：忽略
    }
    if (best < 0) {
        return;  // 无可排程条目
    }
    const int64_t delay_us = (best - now.epoch_ms) * 1000;
    if (delay_us <= 0) {
        return;  // 防御：判据保证严格晚于现在
    }
    esp_timer_start_once(trigger_timer_, delay_us);
}

// ── 到点与响铃（AC-37 / AC-38）───────────────────────────────────────────────

void AlarmApp::TriggerTimerCb(void* arg) {
    static_cast<AlarmApp*>(arg)->OnTrigger();
}

void AlarmApp::EpisodeTimerCb(void* arg) {
    static_cast<AlarmApp*>(arg)->OnEpisodeTimeout();
}

void AlarmApp::OnTrigger() {
    const WallNow now = WallNowNow();
    int hit = -1;
    Entry matched{};  // 锁内拷贝命中条目，锁外分发（降级响铃会再加 ops_mutex_）
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        if (session_.phase != RingPhase::kIdle) {
            return;  // 已在响铃轮次中（贪睡重排由 episode 路径驱动）
        }
        for (int i = 0; i < store_.count(); ++i) {
            const Entry& e = store_.entries()[i];
            if (e.enabled == 0 || fired_once_[e.slot]) {
                continue;
            }
            // 命中判据：HH:MM 等于当前墙钟分钟；repeat!=0 还须当日位匹配（单次条目不判位）。
            const int64_t tod = now.epoch_ms - now.daystart_ms;
            if (e.hour != static_cast<int>(tod / 3600000) ||
                e.minute != static_cast<int>((tod / 60000) % 60)) {
                continue;
            }
            if (e.repeat != 0 && (e.repeat & WeekdayBit(now.wday)) == 0) {
                continue;
            }
            hit = i;
            break;  // 多条同刻命中：取副本序（槽位升序）第一条
        }
        if (hit < 0) {
            RescheduleLocked();  // 无命中（漂移 / 提前触发防御）：按当前墙钟重排
            return;
        }
        matched = store_.entries()[hit];
    }
    // 到点分发（DEC-13）：esp_timer 回调浅栈禁重载，在线判定 / 降级响铃在锁外执行。
    StartDispatchTask(matched);
}

void AlarmApp::StartDispatchTask(const Entry& e) {
    auto* arg = new (std::nothrow) DispatchTaskArg{this, e.slot, e.repeat, {0}, app_};
    if (arg == nullptr) {
        ESP_LOGW(kTag, "分发作业参数分配失败（本轮无提醒，排程不受影响）");
        return;
    }
    strncpy(arg->label, e.label, kLabelMax - 1);
    arg->label[kLabelMax - 1] = '\0';
    // 前插投递共享 worker（20KB 片内静态栈，不回退 PSRAM）；投递成功由作业负责释放 arg。
    // 队列满 / 资源失败：本地降级响铃，保证到点必有提醒（断网照常触发口径）。
    if (SharedDownloadService::Instance().SubmitUrgent(&AlarmApp::DispatchJob, arg) != ESP_OK) {
        delete arg;
        ESP_LOGW(kTag, "分发作业投递失败，本地降级响铃（排程不受影响）");
        FireRinging(e.slot, e.repeat, app_);
    }
}

void AlarmApp::DispatchJob(void* arg) {
    auto* a = static_cast<DispatchTaskArg*>(arg);
    if (a == nullptr) {
        return;
    }
    AlarmApp* self = a->self;
    if (self != nullptr) {
        self->DispatchLoop(a->slot, a->repeat, a->label, a->app);
    }
    delete a;  // 共享 worker 常驻，作业结束只释放参数，不删任务
}

void AlarmApp::DispatchLoop(int slot, int repeat, const char* label, App* app) {
    // 在线叫床语音（DEC-13）：设备端语气模板 + 用户配置 label 拼接，经既有会话管线上行
    //（SendUserText→StartChat 重链在本 16KB 分发任务执行）；成功即以语音为提醒
    //（不再进入响铃态）；失败（离线 / 会话未就绪 / 未绑定）回退本地嘀嘀嘀响铃态。
    if (app != nullptr) {
        char text[192] = {0};
        if (label != nullptr && label[0] != '\0') {
            snprintf(text, sizeof(text), "（元气满满地大声叫床）起床啦～大懒虫！%s", label);
        } else {
            snprintf(text, sizeof(text), "（元气满满地大声叫床）起床啦～大懒虫，新的一天开始啦！");
        }
        if (app->SendUserText(text)) {
            notify_sends_.fetch_add(1);
            std::lock_guard<std::mutex> guard(ops_mutex_);
            if (repeat == 0) {
                fired_once_[slot] = true;  // 单次条目：语音即提醒，本会话不再触发
            }
            ESP_LOGI(kTag, "到点提醒（在线叫床语音）：slot=%d「%s」", slot, text);
            return;
        }
    }
    FireRinging(slot, repeat, app);
}

void AlarmApp::FireRinging(int slot, int repeat, App* app) {
    // 离线响铃态（AC-37 离线口径：嘀嘀嘀 kToneBeep 统一到点提示音）。
    bool began = false;
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        const framework::MainState cur =
            (ctx_ != nullptr) ? ctx_->main : framework::MainState::kRunning;
        PreemptKind kind = PreemptKind::kNo;
        if (framework::PrimaryStateOf(cur) == framework::MainState::kRunning) {
            kind = PreemptKind::kRunning;
        } else if (cur == framework::MainState::kScreenOff) {
            kind = PreemptKind::kScreenOff;
        }
        if (SessionBegin(&session_, kind, static_cast<int64_t>(cur)) != 1) {
            RescheduleLocked();  // 不受理：跳过本轮
            if (repeat == 0) {
                fired_once_[slot] = true;  // 单次条目按已响处理，避免反复触发
            }
            return;
        }
        ringing_slot_ = slot;
        // 单次条目：本会话内响过即止（不持久化——重启后按「下一次 HH:MM」推算，残余窗口
        // 为「响前重启」与「响后跨日重启」，属 DM-7 两键元数据之外的已知边界）。
        fired_once_[slot] = (repeat == 0);
        // 铃声（DEC-13）：统一嘀嘀嘀 kToneBeep（sound 字段转扩展位、不驱动设备到点提示音）。
        tone_kind_ = kToneBeep;
        // 起铃声任务（代数随参数下发；表情 / 交还均在任务内）。
        ringing_ = true;
        StartRingTaskLocked();
        began = true;
    }
    if (!began) {
        return;
    }
    // 状态机抢占迁移（app_state_machine：保存原状态 → kAlarmRinging）。
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kAlarmEnter));
    // 5 分钟 episode 计时（AC-38 贪睡判定）。
    esp_timer_start_once(episode_timer_, kSnoozeMs * 1000);
    ESP_LOGI(kTag, "到点响铃：slot=%d → kAlarmRinging", ringing_slot_);
}

void AlarmApp::OnEpisodeTimeout() {
    bool restored = false;
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        if (session_.phase == RingPhase::kIdle) {
            return;  // 已被触摸关闭等路径收尾
        }
        const int act = SessionEpisodeTimeout(&session_);
        if (act == 1) {
            // 贪睡重响（恰 1 次）：重启铃声任务 + episode 计时（亮屏 / 表情由任务内保持）。
            ringing_ = true;
            StartRingTaskLocked();
            esp_timer_start_once(episode_timer_, kSnoozeMs * 1000);
            ESP_LOGI(kTag, "5 分钟未关：贪睡重响一次");
            return;
        }
        if (act == 0) {
            // 再未关闭：本轮结束 → 恢复抢占前状态（AC-38）。
            EndRoundLocked(/*restore=*/true);
            restored = true;
        }
    }
    if (restored) {
        ESP_LOGI(kTag, "贪睡后再未关闭：本轮结束");
    }
}

void AlarmApp::EndRoundLocked(bool restore) {
    StopPresentationLocked();
    session_.phase = RingPhase::kIdle;
    if (restore && SessionShouldRestore(session_)) {
        // 触摸关闭 / 贪睡耗尽：状态机恢复抢占前状态（app_state_machine 处理 kAlarmExit）。
        framework::EventBus::Instance().Post(kAppEventBase,
                                             static_cast<int32_t>(AppEventId::kAlarmExit));
    }
    RescheduleLocked();
}

void AlarmApp::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    if (base == framework::kBoardEventBase &&
        id == static_cast<int32_t>(framework::Board::kVoiceListening)) {
        // 触摸点击关闭响铃（AC-38；板级把触摸手势归一为 kVoiceListening 语义事件）。
        std::lock_guard<std::mutex> guard(ops_mutex_);
        if (session_.phase != RingPhase::kIdle && SessionCloseByTouch(&session_) == 1) {
            ESP_LOGI(kTag, "触摸关闭响铃 → 恢复抢占前状态");
            EndRoundLocked(/*restore=*/true);
        }
        return;
    }
    if (base == framework::kWakeEventBase &&
        id == static_cast<int32_t>(framework::WakeDevice::EventId::kWakeWordDetected)) {
        // 响铃期间的唤醒词与触摸同口径闭合为「关闭响铃」（状态机对响铃态吞下唤醒迁移，
        // 由本处统一恢复；用户如需会话，关闭后再次唤醒）。
        std::lock_guard<std::mutex> guard(ops_mutex_);
        if (session_.phase != RingPhase::kIdle && SessionCloseByTouch(&session_) == 1) {
            ESP_LOGI(kTag, "唤醒词关闭响铃 → 恢复抢占前状态");
            EndRoundLocked(/*restore=*/true);
        }
        return;
    }
    if (base == framework::kStateEventBase && id == framework::kMainStateChanged &&
        payload != nullptr) {
        // 状态变化观察：本会话之外迁出 kAlarmRinging（如关机抢占）→ 停响且不恢复
        //（新状态已接管画面）；自身 kAlarmExit 驱动的迁移在到达前已置 idle，自然跳过。
        const auto* ch = static_cast<const framework::MainStateChange*>(payload);
        if (ch->from == kAlarmRinging && ch->to != kAlarmRinging) {
            std::lock_guard<std::mutex> guard(ops_mutex_);
            if (session_.phase != RingPhase::kIdle) {
                ESP_LOGI(kTag, "外部迁出响铃态（%s），停响不恢复", framework::ToString(ch->to));
                StopPresentationLocked();
                session_.phase = RingPhase::kIdle;
                RescheduleLocked();
            }
        }
        return;
    }
}

// ── 呈现（AC-37：亮灯 + 本地铃声 + 开心笑表情；各部分独立降级）───────────────

void AlarmApp::StartRingTaskLocked() {
    // 呈现代数：起停自增，任务持有启动时代数、代数不符即自行退出（无 join 等待）。
    const uint32_t gen = pres_gen_.fetch_add(1) + 1;
    auto* arg = new (std::nothrow) RingTaskArg{this, gen, tone_kind_, app_};
    if (arg == nullptr) {
        ESP_LOGW(kTag, "铃声任务参数分配失败（本轮无声音，响铃状态机不受影响）");
        return;
    }
    TaskHandle_t handle = nullptr;
    if (!framework::task::Launch(kRingTaskSpec, &AlarmApp::RingTaskEntry, arg, &handle)) {
        delete arg;
        ESP_LOGW(kTag, "铃声任务创建失败（本轮无声音，响铃状态机不受影响）");
    }
}

void AlarmApp::StopPresentationLocked() {
    ringing_ = false;
    pres_gen_.fetch_add(1);  // 在跑铃声任务代数不符 → 下一轮检查即退出并交还画面
}

void AlarmApp::RingTaskEntry(void* arg) {
    auto* a = static_cast<RingTaskArg*>(arg);
    if (a == nullptr) {
        framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
        return;
    }
    AlarmApp* self = a->self;
    const uint32_t gen = a->gen;
    const int tone_kind = a->tone_kind;
    App* app = a->app;
    delete a;
    if (self != nullptr) {
        self->RingLoop(gen, tone_kind, app);
    }
    // 经 Launch(WithCaps) 创建：走 caps 版删除门面回收栈/TCB（2026-11-05 复盘纪律，
    // 封装内部注销总账 + vTaskDeleteWithCaps，避免悬垂条目）。
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void AlarmApp::RingLoop(uint32_t gen, int tone_kind, App* app) {
    // 「开心笑」表情（AC-37）：直传主题表情名 HAPPY（AC-110 直连直播——原服务端情绪名
    // laughing 经已退役的硬编码映射落 HAPPY，行为等价）。经 8KB 片内栈
    // 任务执行（其装载链读 littlefs——片内栈任务读 flash 属允许路径，见任务规格注释）。
    const bool active = pres_gen_.load() == gen;
    if (active && app != nullptr) {
        app->PushServerEmotion("HAPPY");
    }
    // 亮屏 + 亮灯（熄屏态到点必亮屏；WS2812 暖光；无灯板自然降级）。
    if (active && app != nullptr && app->GetBoard() != nullptr) {
        framework::DisplayDevice* disp = app->GetBoard()->GetDisplay();
        if (disp != nullptr) {
            disp->SetBacklight(true);
        }
        framework::LampDevice* lamp = app->GetBoard()->GetLamp();
        if (lamp != nullptr) {
            lamp->SetRgb(255, 170, 90);
        }
    }

    // 铃声缓冲（PSRAM 优先；按最大单轮长度分配，meow/bird 共用）。
    const size_t cap = ToneSampleCount(kToneMeow) > ToneSampleCount(kToneBird)
                           ? ToneSampleCount(kToneMeow)
                           : ToneSampleCount(kToneBird);
    auto* buf = static_cast<int16_t*>(
        heap_caps_malloc(cap * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) {
        buf = static_cast<int16_t*>(malloc(cap * sizeof(int16_t)));
    }
    if (buf == nullptr) {
        ESP_LOGW(kTag, "铃声缓冲分配失败（本轮静音）");
    }
    framework::CodecDevice* codec =
        (app != nullptr && app->GetBoard() != nullptr) ? app->GetBoard()->GetCodec() : nullptr;
    bool output_started = false;

    // 响铃循环：代数不符 / 关闭即退出（贪睡重响由 episode 路径重新起任务承载）。
    while (buf != nullptr && ringing_ && pres_gen_.load() == gen) {
        const size_t n = (tone_kind >= 0) ? ToneRender(tone_kind, buf, cap) : 0;
        tone_renders_.fetch_add(1);
        if (n == 0) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }
        if (codec == nullptr) {
            // 无音频设备（QEMU UT / 板级降级）：按铃声单轮时长折算延迟，保持循环可观察。
            vTaskDelay(pdMS_TO_TICKS(static_cast<int>(n * 1000 / kToneRate)));
            continue;
        }
        if (!output_started) {
            codec->StartOutput(nullptr, nullptr);  // 使能输出（幂等守护，xiaozhi 同口径）
            output_started = true;
        }
        // 完整投递一轮铃声（写循环 + ring 满退避护栏）；投递期间响铃被关闭则提前退出。
        size_t off = 0;
        while (ringing_ && pres_gen_.load() == gen && off < n) {
            const int written = codec->Write(buf + off, static_cast<int>(n - off));
            if (written <= 0) {
                vTaskDelay(pdMS_TO_TICKS(10));  // ring 满：让出重试
                continue;
            }
            off += static_cast<size_t>(written);
        }
    }
    if (codec != nullptr && output_started) {
        codec->StopOutput();
    }
    if (buf != nullptr) {
        heap_caps_free(buf);  // PSRAM / 片内混用：heap_caps_free 可释放任意堆指针
    }
    if (active && app != nullptr) {
        // 交还画面：数字人接管释放（幂等，未接管早退），前台应用随 kAlarmExit 迁移恢复。
        app->HandleHumanCommand("off");
    }
}

}  // namespace alarm
}  // namespace app
