// reminder_app.cc — 设备端自定义提醒执行能力实现（moecat-remind 第 5 轮 / AC-41~43 / AC-27）。
//
// 判据全部在 reminder_core.h（零依赖内核，host 测试共用）；本文件只做 IDF 接线：
// MCP 工具注册（user_only 四工具，C-9 契约）/ littlefs + NVS 存储 / settimeofday 墙钟
// 校正 / esp_timer 间隔网格排程 / 到点播报（在线 SendUserText 走既有 TTS 管线；离线
// 本地铃声 + 表情 + 屏显提醒文字，DEC-12a）/ 断网照常触发（判据零网络依赖）。

#include "reminder_app.h"

#include <esp_check.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <sys/time.h>
#include <time.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include "alarm_core.h"       // app::alarm::WallSplitMs（同族公共判据，CHK-20 口径）
#include "alarm_ring.h"       // 内置铃声合成（meow/bird，CHK-19 离线可响，复用）
#include "application.h"      // app::App（会话上行 / 板级 / 表情转发）
#include "device/board.h"     // framework::Board（GetDisplay / GetCodec 现取）
#include "mcp_server.h"       // framework::mcp::McpServer（user_only 工具注册）
#include "reminder_store.h"   // ReminderStore（DM-7.1）
#include "shared_download.h"  // app::SharedDownloadService::SubmitUrgent（片内栈前插投递）

namespace app {
namespace reminder {

namespace {

constexpr const char* kTag = "reminder_app";

// 到点播报作业（2026-11-29 复盘）：不再自建 kInternalFirst 短命任务——该域片内连续块不足
// 时回退 PSRAM，作业内 SendUserText→StartChat→Binding::IsBound 读 NVS 关 cache 即触发
// esp_task_stack_is_sane_cache_disabled 断言复位。改经 SharedDownloadService::SubmitUrgent
// 投递到共享 worker 的 20KB 片内静态栈（锁片内、不回退 PSRAM），并前插缩短排队延迟。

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

// 可选整型字符串参数（C-9 update 的 interval_minutes?/days? 经 kPropertyTypeString 透传）。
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

// 到点分发任务参数（堆分配、任务入口消费后即删；代数随参数下发——入口读到的代数恒为
// 启动时刻那一代，起停竞态下任务误认自己为当前呈现时自动退出）。
struct DispatchTaskArg {
    ReminderApp* self;
    uint32_t gen;
    char content[kContentMax];
    App* app;
};

}  // namespace

// ── 装配 ─────────────────────────────────────────────────────────────────────

ReminderApp::~ReminderApp() {
    pres_gen_.fetch_add(1);  // 在跑播报任务代数不符即自行退出
    if (trigger_timer_ != nullptr) {
        esp_timer_stop(trigger_timer_);
        esp_timer_delete(trigger_timer_);
    }
}

esp_err_t ReminderApp::Init() {
    if (inited_) {
        return ESP_OK;
    }
    // 本地副本装载（littlefs 本体 + NVS 元数据；首次开机空副本起步）。
    store_.Load();

    // 四个 user_only MCP 工具（AC-41：不在 tools/list 上报，服务端 skip_has_tool=True 直调）。
    RegisterMcpTools();

    // 本地排程定时器（esp_timer 一次性到点；本地墙钟由工具参数校正，AC-42）。
    esp_timer_create_args_t trig_args{};
    trig_args.callback = &ReminderApp::TriggerTimerCb;
    trig_args.arg = this;
    trig_args.name = "reminder_trig";
    if (esp_timer_create(&trig_args, &trigger_timer_) != ESP_OK) {
        ESP_LOGE(kTag, "排程定时器创建失败");
        return ESP_FAIL;
    }

    RescheduleLocked();
    inited_ = true;
    ESP_LOGI(kTag, "ReminderApp 就绪：本地副本 %d 条（copy_ver=%d）", store_.count(),
             store_.copy_ver());
    return ESP_OK;
}

// ── MCP 工具（AC-41，C-9 契约）───────────────────────────────────────────────

void ReminderApp::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    using framework::mcp::kPropertyTypeBoolean;
    using framework::mcp::kPropertyTypeInteger;
    using framework::mcp::kPropertyTypeString;
    using framework::mcp::Property;
    using framework::mcp::PropertyList;
    using framework::mcp::ReturnValue;

    // user_only：设备默认不在 tools/list 上报（大模型看不到），但 tools/call 仍可执行，
    // 与服务端 skip_has_tool=True 口径一致（AC-41）。
    //
    // 参数类型说明：server_now_epoch_ms（≈1.76e12，超 int32）与 sync 的 reminders 数组经
    // kPropertyTypeString 透传（框架 MCP 层把非字符串 JSON 值无失真字串化），回调侧自行解析。
    mcp.AddUserOnlyTool(
        "self.reminder.add",
        "新增自定义提醒到设备本地离线副本并按间隔网格排程。参数：content（播报内容）、"
        "interval_minutes（1-1440 触发间隔）、start_time/end_time（HH:MM 生效时间段，start<end）、"
        "days（0-127 周位掩码，0=每天）、enabled（可选，缺省启用）、title（可选）、"
        "server_now_epoch_ms（服务端当前毫秒时间戳，供墙钟校正）。"
        "成功返回 JSON 文本携带本地槽位 slot（0-9）；参数非法或已满 10 条返回错误、"
        "不改本地副本。",
        PropertyList({
            Property("content", kPropertyTypeString),
            Property("interval_minutes", kPropertyTypeInteger),
            Property("start_time", kPropertyTypeString, std::string("")),
            Property("end_time", kPropertyTypeString, std::string("")),
            Property("days", kPropertyTypeInteger),
            Property("enabled", kPropertyTypeBoolean, true),
            Property("title", kPropertyTypeString, std::string("")),
            Property("server_now_epoch_ms", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const std::string content = p["content"].value<std::string>();
            const int interval = p["interval_minutes"].value<int>();
            const std::string start_s = p["start_time"].value<std::string>();
            const std::string end_s = p["end_time"].value<std::string>();
            const int days = p["days"].value<int>();
            const bool enabled = p["enabled"].value<bool>();
            const std::string title = p["title"].value<std::string>();
            int64_t server_now_ms = 0;
            const bool has_now =
                ParseOptionalMs(p["server_now_epoch_ms"].value<std::string>(), &server_now_ms);

            // ① 校验前置（AC-41：任一非法即回错误、不改副本）。时间段缺省沿用 DM-6 默认
            //   08:00-20:00（服务端 API-4 恒携带；缺省仅作离线直调容错）。
            int sh = 8, sm = 0, eh = 20, em = 0;
            if (!start_s.empty() && !ParseHHMM(start_s.c_str(), &sh, &sm)) {
                return std::string("提醒参数非法：start_time 须为 HH:MM");
            }
            if (!end_s.empty() && !ParseHHMM(end_s.c_str(), &eh, &em)) {
                return std::string("提醒参数非法：end_time 须为 HH:MM");
            }
            const int v = Validate(interval, sh, sm, eh, em, days, enabled ? 1 : 0);
            if (v != 0) {
                const char* why = (v == kErrInterval) ? "间隔越界（1-1440 分钟）"
                                  : (v == kErrWindow)  ? "生效时间段非法（start<end，HH:MM）"
                                  : (v == kErrDays)    ? "重复掩码越界（0-127）"
                                  : (v == kErrEnabled) ? "enabled 取值非法"
                                                       : "参数非法";
                return std::string("提醒参数非法：") + why;
            }
            if (!has_now) {
                return std::string("提醒参数非法：server_now_epoch_ms 缺失或非法");
            }
            if (store_.count() >= kMaxEntries) {
                return std::string("提醒已达上限（10 条），拒绝新增");
            }

            // ② 墙钟校正（AC-42 / CHK-20）——先校正再落盘，保证排程基准一致。
            if (!ApplyWallClock(server_now_ms)) {
                return std::string("提醒参数非法：server_now_epoch_ms 缺失或非法");
            }

            // ③ 内存副本写入（内核判据：分配最小空闲槽位）→ littlefs 持久化。
            std::lock_guard<std::mutex> guard(ops_mutex_);
            const int slot =
                Add(store_.entries(), store_.count_ref(), interval, sh, sm, eh, em,
                    days, enabled ? 1 : 0, title.c_str(), content.c_str());
            if (slot < 0) {
                return std::string("提醒新增失败（参数非法或已达上限）");
            }
            if (store_.Persist() != 0) {
                // 存储故障：回滚内存副本并回错误（不留下「内存有、盘上无」的分裂态）。
                Remove(store_.entries(), store_.count_ref(), slot);
                RescheduleLocked();
                return std::string("提醒落盘失败，请重试");
            }
            // ④ 重排程（墙钟已校正，按本地网格推算最近触发时刻）。
            RescheduleLocked();
            char reply[256];
            snprintf(reply, sizeof(reply),
                     "{\"slot\":%d,\"message\":\"提醒已添加\",\"interval_minutes\":%d,"
                     "\"days\":%d,\"enabled\":%s,\"title\":\"%s\",\"content\":\"%s\"}",
                     slot, interval, days, enabled ? "true" : "false", title.c_str(),
                     content.c_str());
            ESP_LOGI(kTag, "self.reminder.add → slot=%d（每 %d 分钟，%02d:%02d-%02d:%02d）", slot,
                     interval, sh, sm, eh, em);
            return std::string(reply);
        });

    mcp.AddUserOnlyTool(
        "self.reminder.update",
        "按本地槽位更新设备自定义提醒（未给出的字段保持不变）并重新排程。参数：slot（0-9）、"
        "content/interval_minutes/start_time/end_time/days/enabled/title（均可选）、"
        "server_now_epoch_ms。成功返回 JSON 文本携带 slot；槽位不存在或参数非法返回错误、"
        "不改本地副本。",
        PropertyList({
            Property("slot", kPropertyTypeInteger),
            Property("content", kPropertyTypeString, std::string("")),
            Property("interval_minutes", kPropertyTypeString, std::string("")),
            Property("start_time", kPropertyTypeString, std::string("")),
            Property("end_time", kPropertyTypeString, std::string("")),
            Property("days", kPropertyTypeString, std::string("")),
            Property("enabled", kPropertyTypeString, std::string("")),
            Property("title", kPropertyTypeString, std::string("")),
            Property("server_now_epoch_ms", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const int slot = p["slot"].value<int>();
            Patch patch;
            int iv = 0;
            if (ParseOptionalInt(p["interval_minutes"].value<std::string>(), &iv)) {
                patch.has_interval = true;
                patch.interval_minutes = iv;
            }
            const std::string start_s = p["start_time"].value<std::string>();
            if (!start_s.empty()) {
                if (!ParseHHMM(start_s.c_str(), &patch.start_hour, &patch.start_minute)) {
                    return std::string("提醒参数非法：start_time 须为 HH:MM");
                }
                patch.has_start = true;
            }
            const std::string end_s = p["end_time"].value<std::string>();
            if (!end_s.empty()) {
                if (!ParseHHMM(end_s.c_str(), &patch.end_hour, &patch.end_minute)) {
                    return std::string("提醒参数非法：end_time 须为 HH:MM");
                }
                patch.has_end = true;
            }
            if (ParseOptionalInt(p["days"].value<std::string>(), &iv)) {
                patch.has_days = true;
                patch.days = iv;
            }
            int ev = 0;
            if (ParseOptionalEnabled(p["enabled"].value<std::string>(), &ev)) {
                patch.has_enabled = true;
                patch.enabled = ev;
            }
            const std::string content = p["content"].value<std::string>();
            if (!content.empty()) {
                patch.content = content.c_str();  // 空串 = 未发送（保持现值）
            }
            const std::string title = p["title"].value<std::string>();
            if (!title.empty()) {
                patch.title = title.c_str();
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
                       sizeof(Entry) * static_cast<size_t>(n_before));  // 防御性回滚
                return std::string("提醒更新失败：") +
                       (r == kErrNoSlot ? "槽位不存在"
                                        : "参数非法（间隔/时间段/掩码越界）");
            }
            if (store_.Persist() != 0) {
                memcpy(store_.entries(), snapshot,
                       sizeof(Entry) * static_cast<size_t>(n_before));
                RescheduleLocked();
                return std::string("提醒落盘失败，请重试");
            }
            RescheduleLocked();
            char reply[128];
            snprintf(reply, sizeof(reply), "{\"slot\":%d,\"message\":\"提醒已更新\"}", slot);
            ESP_LOGI(kTag, "self.reminder.update → slot=%d", slot);
            return std::string(reply);
        });

    mcp.AddUserOnlyTool(
        "self.reminder.delete",
        "按本地槽位删除设备自定义提醒并重新排程。参数：slot（0-9）。成功返回 JSON 文本携带 "
        "slot；槽位不存在返回错误。",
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
                return std::string("提醒删除失败：槽位不存在");
            }
            if (store_.Persist() != 0) {
                memcpy(store_.entries(), snapshot,
                       sizeof(Entry) * static_cast<size_t>(n_before));
                store_.set_count(n_before);  // 回滚条数
                RescheduleLocked();
                return std::string("提醒落盘失败，请重试");
            }
            RescheduleLocked();
            char reply[96];
            snprintf(reply, sizeof(reply), "{\"slot\":%d,\"message\":\"提醒已删除\"}", slot);
            ESP_LOGI(kTag, "self.reminder.delete → slot=%d", slot);
            return std::string(reply);
        });

    mcp.AddUserOnlyTool(
        "self.reminder.sync",
        "全量同步自定义提醒到设备本地离线副本（服务端为配置真相，覆盖本地）并校正墙钟。"
        "参数：server_now_epoch_ms、reminders（条目数组，每条 {slot,enabled,interval_minutes,"
        "start_time,end_time,days,title,content}，≤10 条）。成功返回同步条数；任一条目非法"
        "返回错误、不改本地副本。",
        PropertyList({
            Property("server_now_epoch_ms", kPropertyTypeString),
            Property("reminders", kPropertyTypeString),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            int64_t server_now_ms = 0;
            if (!ParseOptionalMs(p["server_now_epoch_ms"].value<std::string>(), &server_now_ms)) {
                return std::string("提醒同步参数非法：server_now_epoch_ms 缺失或非法");
            }
            const std::string reminders_json = p["reminders"].value<std::string>();
            // 内核 DecodeJson 吃 {"reminders":[...]} 包裹形状；工具入参是裸数组 → 包一层。
            const std::string wrapped = "{\"reminders\":" + reminders_json + "}";
            // 条目数组走堆（10×Entry ≈ 1.6KB×2 不上任务栈）：本回调在 mcp_worker 上下文执行，
            // 叠加 Persist 编码副本曾逼近 worker 栈顶（IT-10 实测 mcp_worker 栈溢出，
            // 2026-11-14）；分配失败按参数错误返回，不改本地副本（AC-41 口径不变）。
            std::unique_ptr<Entry[]> incoming(new (std::nothrow) Entry[kMaxEntries]);
            if (incoming == nullptr) {
                return std::string("提醒同步失败：内存不足");
            }
            const int m = DecodeJson(wrapped.c_str(), incoming.get(), kMaxEntries);
            if (m < 0) {
                return std::string("提醒同步参数非法：reminders 形状或字段越界（≤10 条）");
            }
            std::lock_guard<std::mutex> guard(ops_mutex_);
            std::unique_ptr<Entry[]> snapshot(new (std::nothrow) Entry[kMaxEntries]);
            if (snapshot == nullptr) {
                return std::string("提醒同步失败：内存不足");
            }
            const int n_before = store_.count();
            memcpy(snapshot.get(), store_.entries(), sizeof(Entry) * static_cast<size_t>(n_before));
            // 全量覆盖（内核判据：槽位重复/越界/字段非法不改副本；slot 采用服务端下发值）。
            const int r = SyncReplace(store_.entries(), store_.count_ref(), incoming.get(), m);
            if (r < 0) {
                return std::string("提醒同步失败：下发列表非法（槽位重复或字段越界）");
            }
            if (store_.Persist() != 0) {
                memcpy(store_.entries(), snapshot.get(),
                       sizeof(Entry) * static_cast<size_t>(n_before));
                store_.set_count(n_before);  // 回滚条数
                RescheduleLocked();
                return std::string("提醒落盘失败，请重试");
            }
            // DM-7.1 元数据：记录最后一次全量同步的 server_now_epoch_ms（墙钟校正基准之一）。
            store_.MarkSync(server_now_ms, 0);
            ApplyWallClock(server_now_ms);
            RescheduleLocked();
            char reply[96];
            snprintf(reply, sizeof(reply), "{\"message\":\"已同步 %d 条\"}", r);
            ESP_LOGI(kTag, "self.reminder.sync → %d 条（server_now=%lld）", r,
                     (long long)server_now_ms);
            return std::string(reply);
        });
}

// ── 墙钟与排程（AC-42）───────────────────────────────────────────────────────

bool ReminderApp::ApplyWallClock(int64_t server_now_epoch_ms) {
    int64_t sec = 0, usec = 0;
    if (!alarm::WallSplitMs(server_now_epoch_ms, &sec, &usec)) {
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

ReminderApp::WallNow ReminderApp::WallNowNow() {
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

void ReminderApp::RescheduleLocked() {
    const WallNow now = WallNowNow();
    int64_t best = -1;
    for (int i = 0; i < store_.count(); ++i) {
        const Entry& e = store_.entries()[i];
        if (e.enabled == 0) {
            continue;  // 停用条目不排程（DM-7.1）
        }
        const int64_t t = NextTriggerMs(e, now.wday, now.epoch_ms, now.daystart_ms);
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

// ── 到点与播报（AC-42 / AC-27 / DEC-12a）─────────────────────────────────────

void ReminderApp::TriggerTimerCb(void* arg) {
    static_cast<ReminderApp*>(arg)->OnTrigger();
}

void ReminderApp::OnTrigger() {
    const WallNow now = WallNowNow();
    int hit = -1;
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        for (int i = 0; i < store_.count(); ++i) {
            const Entry& e = store_.entries()[i];
            // 命中判据（reminder_core.h）：启用 + 当日位匹配（days==0 每天）+ 网格容差带。
            if (MatchesNow(e, now.wday, now.epoch_ms, now.daystart_ms)) {
                hit = i;
                break;  // 多条同刻命中：取副本序（槽位升序）第一条
            }
        }
        if (hit < 0) {
            RescheduleLocked();  // 无命中（漂移 / 提前触发防御）：按当前墙钟重排
            return;
        }
        // 命中即重排程（interval 网格自然滚动到下一个点；播报在锁外执行）。
        RescheduleLocked();
    }
    // 到点分发任务化（20261114 缺陷修复，esp_timer 回调浅栈禁重载——沿 AlarmApp 先例）：
    // 本回调运行在 esp_timer 任务（~4KB 浅栈）上，在线路径 SendUserText→StartChat（会话
    // 协商重链）在回调里同步执行会栈溢出（真机到点即重启、用户侧表现为「无响应」）。
    // 回调内只做匹配 + 重排程 + Launch；在线判定与离线本地播报全部在分发任务内执行。
    StartDispatchTask(store_.entries()[hit]);
}

void ReminderApp::StartDispatchTask(const Entry& e) {
    // 呈现代数：起停自增，任务持有启动时代数、代数不符即自行退出（无 join 等待）。
    const uint32_t gen = pres_gen_.fetch_add(1) + 1;
    auto* arg = new (std::nothrow) DispatchTaskArg{this, gen, {0}, app_};
    if (arg == nullptr) {
        ESP_LOGW(kTag, "播报任务参数分配失败（本轮无播报，排程不受影响）");
        return;
    }
    strncpy(arg->content, e.content, kContentMax - 1);
    arg->content[kContentMax - 1] = '\0';
    // 屏显提醒文字记录（test-only 断言用；实际绘制在任务内做）。
    {
        std::lock_guard<std::mutex> guard(ops_mutex_);
        strncpy(screen_text_, e.content, kContentMax - 1);
        screen_text_[kContentMax - 1] = '\0';
    }
    // 前插投递共享 worker（20KB 片内静态栈，不回退 PSRAM）；投递成功由作业负责释放 arg。
    // 队列满 / 资源失败：仅记日志（本轮无播报）——本回调在 esp_timer 浅栈，不能同步跑
    // DispatchLoop 的在线重链 / littlefs 表情装载；提醒按 interval 网格重复，下轮自然兜底。
    if (SharedDownloadService::Instance().SubmitUrgent(&ReminderApp::DispatchJob, arg) != ESP_OK) {
        delete arg;
        ESP_LOGW(kTag, "播报作业投递失败（本轮无播报，下轮 interval 网格兜底）");
    }
}

void ReminderApp::DispatchJob(void* arg) {
    auto* a = static_cast<DispatchTaskArg*>(arg);
    if (a == nullptr) {
        return;
    }
    ReminderApp* self = a->self;
    const uint32_t gen = a->gen;
    const char* content = a->content;  // 指向 arg 内缓冲，DispatchLoop 内有效
    App* app = a->app;
    if (self != nullptr) {
        self->DispatchLoop(gen, content, app);
    }
    delete a;  // 共享 worker 常驻，作业结束只释放参数，不删任务
}

void ReminderApp::DispatchLoop(uint32_t gen, const char* content, App* app) {
    const bool active = pres_gen_.load() == gen;
    if (!active) {
        return;
    }
    // 播报形态（DEC-13 升级）：在线触发小智发起带感情的语音提醒——content 经既有会话
    // 管线上行（SendUserText→StartChat 重链在**本分发任务**（16KB 片内栈）执行，不在
    // esp_timer 回调）；成功即以语音为提醒（不再本地播报）。会话未就绪 / 离线 / 未绑定
    // → 本地「嘀嘀嘀」蜂鸣音（kToneBeep）+ 表情 + 屏显提醒文字（零网络依赖，断网照常触发）。
    if (app != nullptr && app->SendUserText(content)) {
        notify_sends_.fetch_add(1);
        ESP_LOGI(kTag, "到点提醒（在线会话上行）:「%s」", content);
        return;
    }
    // 表情 + 亮屏（离线路径；数字人接管释放幂等，前台应用不受影响——无状态机抢占）。
    // AC-110 直连直播：本地提醒直传主题表情名 HAPPY（原 laughing 经已退役的硬编码映射落 HAPPY，行为等价）。
    if (app != nullptr) {
        app->PushServerEmotion("HAPPY");
        if (app->GetBoard() != nullptr) {
            framework::DisplayDevice* disp = app->GetBoard()->GetDisplay();
            if (disp != nullptr) {
                disp->SetBacklight(true);
                disp->Clear();
                disp->DrawTextCentered(content);  // 屏显提醒文字（DEC-12a）
                disp->Refresh();
            }
        }
    }
    // 本地铃声一轮（meow，CHK-19 离线可响；缓冲 PSRAM 优先）。
    const size_t cap = alarm::ToneSampleCount(alarm::kToneBeep);
    auto* buf = static_cast<int16_t*>(
        heap_caps_malloc(cap * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) {
        buf = static_cast<int16_t*>(malloc(cap * sizeof(int16_t)));
    }
    framework::CodecDevice* codec =
        (app != nullptr && app->GetBoard() != nullptr) ? app->GetBoard()->GetCodec() : nullptr;
    if (buf != nullptr && pres_gen_.load() == gen) {
        const size_t n = alarm::ToneRender(alarm::kToneBeep, buf, cap);
        tone_renders_.fetch_add(1);
        if (n > 0) {
            if (codec == nullptr) {
                // 无音频设备（QEMU UT / 板级降级）：按铃声单轮时长折算延迟。
                vTaskDelay(pdMS_TO_TICKS(static_cast<int>(n * 1000 / alarm::kToneRate)));
            } else {
                codec->StartOutput(nullptr, nullptr);
                size_t off = 0;
                while (pres_gen_.load() == gen && off < n) {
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
    }
    if (buf != nullptr) {
        heap_caps_free(buf);
    }
    if (app != nullptr) {
        // 收尾：交还画面（数字人接管释放，幂等；无 kAlarmExit——提醒未做状态机抢占）。
        app->HandleHumanCommand("off");
    }
}

}  // namespace reminder
}  // namespace app
