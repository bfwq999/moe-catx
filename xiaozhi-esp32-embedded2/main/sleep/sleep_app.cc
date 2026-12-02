// 睡眠模式前台应用实现（sleep 组件 T-9，spec F-4 / embedded2-api §1.1、§1.2、§1.10）。
//
// 生命周期由 AppManager 驱动（状态迁移 → Start/Pause/Resume），本应用不自行订阅状态事件；
// 呈现由 SleepDial 承担（T-7 资源加载与合成 / T-8 渲染任务与送显），本应用只做编排：
// 上屏时机、熄屏停动画、分钟节拍（时间文字 + 倒计时）、退出幂等与残留清理。

#include "sleep_app.h"

#include <cstdio>
#include <cstring>
#include <ctime>

#include "app.h"            // framework::App（app_ 基类成员：GetBoard 取板级）
#include "app_events.h"     // kAppEventBase / AppEventId（kSleepEnter / kSleepExit，T-10）
#include "app_states.h"     // app::kSleepMode（睡眠二级态）
#include "application.h"    // app::App（数字人画面交还：HandleHumanCommand，F-4 AC-2）
#include "device/board.h"   // framework::Board（取显示 / codec 设备）
#include "device/codec.h"   // framework::CodecDevice（volume 命令）
#include "device/display.h" // framework::DisplayDevice（screen 命令：背光）
#include "device/network.h"  // framework::NetworkDevice（主题资源下载的网络接口）
#include "event_bus.h"      // framework::EventBus（睡眠进入 / 退出事件投递）
#include "mcp_server.h"     // framework::mcp::McpServer（睡眠 MCP 工具注册，F-5 / T-11）
#include "message_channel.h"  // framework::message::MessageChannel（music 信令订阅）
#include "storage.h"        // framework::storage::Storage（配置持久化，data-model §4）
#include "sleep_command.h"  // ParseSleepCommand / MakeSleepResponse（F-3 命令解析）
#include "sleep_theme_download.h"  // SleepThemeDownloader（主题资源运行期下载，T-22）
#include "sleep_themes.h"   // SceneIdFromManifestUrl（场景标识推导，F-5 AC-2）

#include <esp_log.h>
#include <esp_timer.h>
#include <sdkconfig.h>

#include "cJSON.h"

namespace app {
namespace {

constexpr char kTag[] = "sleep";

// 节拍周期：1s（分钟级时间文字更新 + 秒级倒计时判定，F-1 AC-8 / F-4 定时到点退出）。
constexpr uint64_t kBeatPeriodUs = 1000000ULL;

// 时间可信阈值（与钟表应用同口径）：系统时间仍在上电初值附近视为未校时。
constexpr time_t kMinValidTime = 100000;

// 未校时占位（F-1 AC-8：既有未校时占位口径）。
constexpr char kClockPlaceholder[] = "--:--";

// NVS 配置键（data-model §4；缺键取默认值，无需迁移）。
// 2026-11-09 NVS 键长防回归（SLEEP-CHA-1）：ESP-IDF NVS 键名上限 15 字符
// （NVS_KEY_NAME_MAX_SIZE-1），旧键 "sleep_brightness" / "sleep_auto_enter"（各 16 字符）
// 在真实 NVS 上写入必败——SaveConfig 不查返回值，亮度 / 自动进入两项**静默不持久**；
// host 桩存储不校验键长故单测未拦截。改名并逐键 static_assert 防回归；
// 旧键从未成功写入，零数据迁移。
constexpr char kNvsTheme[] = "sleep_theme";
constexpr char kNvsDuration[] = "sleep_duration";
constexpr char kNvsBrightness[] = "sleep_backlight";
constexpr char kNvsAutoEnter[] = "sleep_autoenter";
constexpr char kNvsAutoHhmm[] = "sleep_auto_hhmm";
static_assert(sizeof(kNvsTheme) - 1 <= 15 && sizeof(kNvsDuration) - 1 <= 15 &&
                  sizeof(kNvsBrightness) - 1 <= 15 && sizeof(kNvsAutoEnter) - 1 <= 15 &&
                  sizeof(kNvsAutoHhmm) - 1 <= 15,
              "NVS keys must be <= 15 chars (NVS_KEY_NAME_MAX_SIZE - 1)");
// 活动槽键与主题模块共用同一真源（sleep_themes.h kSleepThemeSlotKey）

// 配置工具的「未传」哨兵：数值型取 -1（MCP 层以缺省值填充，故用非法值表达"不改"）。
constexpr int kConfigUnset = -1;

}  // namespace

SleepApp::~SleepApp() {
    // 退订须早于本对象析构（回调在锁外执行，与既有退订纪律一致）。
    if (music_sub_id_ != 0) {
        framework::message::MessageChannel::Instance().Unsubscribe(music_sub_id_);
        music_sub_id_ = 0;
    }
    if (beat_ != nullptr) {
        esp_timer_stop(beat_);
        esp_timer_delete(beat_);
        beat_ = nullptr;
    }
}

esp_err_t SleepApp::Init() {
    if (inited_) {
        return ESP_OK;
    }
    LoadConfig();          // 配置持久化（F-7 AC-1）：缺键取默认，主题/时长/亮度即刻生效
    RegisterMcpTools();    // MCP 睡眠工具（F-5 / T-11）：原协议两工具 + 云端可调用四工具
    // 主题资源下载基址（20261105 纠正）：不再由编译期 CONFIG_OTA_URL 推导固定 origin。
    // 下载地址一律由睡眠下发 URL 权威给出（self.sleep.start 随调 theme_pack_url / 服务端推送完整直链），
    // 设备零拼装；无下发地址时纯时钟兜底、不发起任何下载。故此处不再注入任何基址。
    // music 信令订阅（§1.10）：服务端下行音乐起播 / 停止；音频帧分流由 T-13 接续，
    // 此处只维护「音乐流是否激活」与场景标识。
    using framework::message::IncomingMessage;
    music_sub_id_ = framework::message::MessageChannel::Instance().Subscribe(
        "music", [this](const IncomingMessage& m) { OnMusicMessage(m.payload); });
    if (music_sub_id_ == 0) {
        ESP_LOGW(kTag, "music 订阅失败（不接收服务端音乐信令）");
    }
    // 独立睡眠音频管线（T-13/T-19）：创建对象（codec 延迟绑定，Init 时 board 可能未就绪；
    // 进入睡眠态 Start 时再取真实 codec 并订阅 route-2）。
    sink_ = std::make_unique<SleepAudioSink>(nullptr);
    EnsureTimer();
    inited_ = true;
    return ESP_OK;
}

esp_err_t SleepApp::Start() {
    if (active_) {
        return ESP_OK;   // 幂等：重复进入不叠加节拍
    }
    entered_ = true;
    active_ = true;
    // 主题资源下载所需网络接口（T-22）：现取板级接口（板级未就绪时为空，
    // 此时下载不可用，睡眠态以纯时钟兜底呈现）。
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    framework::NetworkDevice* net = (board != nullptr) ? board->GetNetwork() : nullptr;
    SleepThemeDownloader::GetInstance().SetNetworkInterface(
        app::WithDeviceAuth(net));  // F-11：凭证包装接口（net 为空透传空）
    // 表盘独占屏幕（F-4 AC-2）：数字人若正接管画面，先交还再上屏。
    ReleaseScreen();
    EnsureDial();
    // 独立睡眠音频管线（T-13）：进入睡眠态时绑定播放设备并订阅 route-2（与小智 route-0 互斥）。
    if (sink_ != nullptr) {
        framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
        framework::CodecDevice* codec = (board != nullptr) ? board->GetCodec() : nullptr;
        sink_->AttachCodec(codec);
        sink_->Subscribe();
    }
    remain_ms_ = static_cast<int64_t>(duration_min_) * 60 * 1000;
    UpdateClockText();
    ShowDial();
    StartBeat();
    SendState("playing", "start");
    return ESP_OK;
}

esp_err_t SleepApp::DoPause(const char* reason) {
    if (!active_) {
        return ESP_OK;
    }
    active_ = false;
    if (sink_ != nullptr) sink_->SetActive(false);  // duck：暂停期间静默 route-2 音乐（保留订阅）
    StopBeat();     // 停节拍并记账剩余（AC-8：打断后定时与时钟继续计时）
    HideDial();
    SendState("paused", reason);
    return ESP_OK;
}

esp_err_t SleepApp::Pause() {
    return DoPause("wake");   // 唤醒/呈现层避让：保持既有 reason 口径
}

esp_err_t SleepApp::UserPause() {
    user_paused_ = true;      // 会话级内存态：不持久化，重启后按启动流程播放
    return DoPause("pause");  // 主动暂停：如实上报 reason=pause
}

esp_err_t SleepApp::Resume() {
    // 20261127_sync-sleep-pause（AC-2）：数字人交还/表情呈现等自动恢复入口统一在此早退，
    // 用户暂停态只能由 UserResume() 或应用生命周期（Stop/ExitSleep）解除。
    if (user_paused_) {
        return ESP_OK;
    }
    if (!entered_ || active_) {
        return ESP_OK;
    }
    active_ = true;
    if (sink_ != nullptr) sink_->SetActive(true);   // unduck：恢复 route-2 音乐播放
    ShowDial();     // 剩余时长沿用 remain_ms_，不重置（F-4 AC-8）
    StartBeat();
    SendState("playing", "resume");
    return ESP_OK;
}

esp_err_t SleepApp::UserResume() {
    if (!user_paused_) {
        return ESP_OK;   // 幂等：未暂停时不重复起播、不重复上报
    }
    user_paused_ = false;
    return Resume();
}

esp_err_t SleepApp::Stop() {
    // Stop 由应用内部触发（app-manager REQ-5）：此处只做释放性收摊，不投迁移事件
    // （状态迁移已由触发本收摊的退出路径完成）。
    active_ = false;
    entered_ = false;
    user_paused_ = false;   // 生命周期结束：用户暂停态随会话结束复位
    StopBeat();
    HideDial();
    ClearAudioQueues();
    return ESP_OK;
}

framework::MainState SleepApp::State() const {
    return app::kSleepMode;
}

void SleepApp::EnterSleep(const std::string& scene, int duration_min) {
    if (!scene.empty() && ValidateTheme(scene) && scene != scene_) {
        scene_ = scene;
        if (active_) {
            ShowDial();   // 已在前台：整体换背景与动画资源（时间轴复位，F-1 AC-3）
        }
    }
    if (ValidateDuration(duration_min)) {
        ResetCountdown(duration_min);
    }
    if (entered_) {
        return;   // 已在睡眠态：不重复迁移、不重复上报（CHK-6）
    }
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kSleepEnter),
                                         nullptr, 0);
}

void SleepApp::ExitSleep(const char* reason) {
    if (!entered_) {
        return;   // 幂等：重复退出不重复上报、不二次迁移（F-4 AC-6）
    }
    entered_ = false;
    active_ = false;
    user_paused_ = false;   // 显式退出睡眠：不把用户暂停态带入下一次进入
    StopBeat();
    HideDial();
    ClearAudioQueues();   // 退出必清解码/播放队列（F-4 AC-7）
    SendState("stopped", (reason != nullptr && reason[0] != '\0') ? reason : "manual");
    framework::EventBus::Instance().Post(kAppEventBase,
                                         static_cast<int32_t>(AppEventId::kSleepExit),
                                         nullptr, 0);
}

int SleepApp::remaining_seconds() const {
    if (remain_ms_ <= 0) {
        return 0;   // 不限时
    }
    const int64_t elapsed = (esp_timer_get_time() - started_us_) / 1000;
    const int64_t left = remain_ms_ - elapsed;
    return static_cast<int>(left > 0 ? left / 1000 : 0);
}

void SleepApp::SetSender(std::function<void(const std::string&)> sender) {
    sender_ = std::move(sender);
}

// ── 命令执行入口（§1.2 / F-3）──

std::string SleepApp::Execute(const std::string& line) {
    SleepCommand cmd;
    std::string err;
    if (!ParseSleepCommand(line, &cmd, &err)) {
        return MakeSleepResponse(false, err.c_str(), nullptr);
    }

    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    switch (cmd.id) {
        case SleepCommandId::kVolume: {
            volume_ = cmd.value;
            framework::CodecDevice* codec = (board != nullptr) ? board->GetCodec() : nullptr;
            if (codec != nullptr) {
                codec->SetVolume(cmd.value);
            } else {
                ESP_LOGW(kTag, "volume %d：codec 不可用（仅记录）", cmd.value);
            }
            return MakeSleepResponse(true);
        }
        case SleepCommandId::kBrightness: {
            brightness_ = cmd.value;
            // 亮度百分比需板级 PWM 背光支撑（board-moe/T-2）；框架当前只有开关量背光，
            // 故此处仅记录配置，待板级能力落地后下发（不报错，F-3 AC-1）。
            ESP_LOGI(kTag, "brightness %d（记录；硬件下发待板级背光能力）", cmd.value);
            return MakeSleepResponse(true);
        }
        case SleepCommandId::kTimer: {
            if (!ValidateDuration(cmd.value)) {
                return MakeSleepResponse(false, "bad_value", "timer 越界（0..1440）");
            }
            ResetCountdown(cmd.value);
            ESP_LOGI(kTag, "timer = %d 分钟", duration_min_);
            return MakeSleepResponse(true);
        }
        case SleepCommandId::kScreen: {
            screen_on_ = cmd.on;
            framework::DisplayDevice* display = (board != nullptr) ? board->GetDisplay() : nullptr;
            if (display != nullptr) {
                display->SetBacklight(cmd.on);
            }
            if (dial_ready_) {
                dial_.SetAnimating(cmd.on);   // 熄屏停动画、亮屏恢复（F-1 AC-7）
            }
            return MakeSleepResponse(true);
        }
        case SleepCommandId::kUnknown:
        default:
            return MakeSleepResponse(false, "bad_cmd", nullptr);
    }
}

// ── 配置持久化（F-7 AC-1 / data-model §4）──

void SleepApp::LoadConfig() {
    auto& nvs = framework::storage::Storage::nvs();
    char buf[64] = {0};
    size_t len = sizeof(buf);
    if (nvs.GetStr(kNvsTheme, buf, &len) == ESP_OK && buf[0] != '\0' && ValidateTheme(buf)) {
        cfg_.theme = buf;
    }
    int32_t v = 0;
    if (nvs.GetInt<int32_t>(kNvsDuration, &v) == ESP_OK && ValidateDuration(v)) {
        cfg_.duration = v;
    }
    if (nvs.GetInt<int32_t>(kNvsBrightness, &v) == ESP_OK && ValidateBrightness(v)) {
        cfg_.brightness = v;
    }
    uint8_t flag = 0;
    if (nvs.GetInt<uint8_t>(kNvsAutoEnter, &flag) == ESP_OK) {
        cfg_.auto_enter = (flag != 0);
    }
    char hhmm[8] = {0};
    len = sizeof(hhmm);
    int h = 0;
    int m = 0;
    if (nvs.GetStr(kNvsAutoHhmm, hhmm, &len) == ESP_OK && ParseHhmm(hhmm, &h, &m)) {
        cfg_.auto_hhmm = hhmm;
    }
    int32_t slot = 0;
    if (nvs.GetInt<int32_t>(kSleepThemeSlotKey, &slot) == ESP_OK && (slot == 0 || slot == 1)) {
        slot_ = static_cast<int>(slot);
    }
    scene_ = cfg_.theme;
    duration_min_ = cfg_.duration;
    brightness_ = cfg_.brightness;
}

void SleepApp::SaveConfig() {
    auto& nvs = framework::storage::Storage::nvs();
    nvs.SetStr(kNvsTheme, cfg_.theme.c_str());
    nvs.SetInt<int32_t>(kNvsDuration, cfg_.duration);
    nvs.SetInt<int32_t>(kNvsBrightness, cfg_.brightness);
    nvs.SetInt<uint8_t>(kNvsAutoEnter, cfg_.auto_enter ? 1 : 0);
    nvs.SetStr(kNvsAutoHhmm, cfg_.auto_hhmm.c_str());
}

void SleepApp::ResetCountdown(int minutes) {
    if (!ValidateDuration(minutes)) {
        return;
    }
    duration_min_ = minutes;
    cfg_.duration = minutes;
    if (active_) {
        StopBeat();     // 停旧节拍并结账（剩余不再沿用新定时）
        remain_ms_ = static_cast<int64_t>(minutes) * 60 * 1000;
        StartBeat();
    } else {
        remain_ms_ = static_cast<int64_t>(minutes) * 60 * 1000;
    }
}

// ── MCP 睡眠工具（F-5 / T-11）──

void SleepApp::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    using framework::mcp::Property;
    using framework::mcp::PropertyList;
    using framework::mcp::ReturnValue;
    using framework::mcp::kPropertyTypeBoolean;
    using framework::mcp::kPropertyTypeInteger;
    using framework::mcp::kPropertyTypeString;

    // ① 原协议两工具（user_only，服务端直调；工具名/参数/取值范围/应答结构逐字不变，
    //    与旧工程 main/mcp_server.cc 一致）。固件禁用 C++ 异常 ⇒ 非法参数以**错误文本**
    //    返回（MCP 结果 content），不抛异常。
    mcp.AddUserOnlyTool(
        "self.sleep.start",
        "Enter sleep mode: download a sleep scene (clock-style background + "
        "soothing music) and start playing it. `url` is the HTTP(S) URL of the "
        "scene's manifest.json. `duration` is the auto-stop timeout in minutes "
        "(0 = play until stopped).",
        PropertyList({
            Property("url", kPropertyTypeString),
            Property("theme_pack_url", kPropertyTypeString, std::string("")),  // 可选：本次要下载的容器绝对直链
            Property("list_url", kPropertyTypeString, std::string("")),         // 可选：服务端主题清单绝对地址（枚举用）
            Property("duration", kPropertyTypeInteger, 0, 0, 1440),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const std::string url = p["url"].value<std::string>();
            const std::string theme_pack_url = p["theme_pack_url"].value<std::string>();
            const std::string list_url = p["list_url"].value<std::string>();
            const int duration = p["duration"].value<int>();
            if (url.empty() || url.rfind("http", 0) != 0) {
                return std::string("invalid sleep manifest url");
            }
            // 场景标识自 url 推导（/download/<id>/…），取不到回落默认场景（F-5 AC-2）
            std::string scene = SceneIdFromManifestUrl(url);
            if (scene.empty()) {
                scene = kDefaultSceneId;  // 不可推导时回落默认场景，不阻断进入
            }
            scene_ = scene;
            cfg_.theme = scene_;
            // 缓存下发直链（会话级，仅内存）：供进入睡眠态后后台下载使用
            pending_pack_url_ = theme_pack_url;
            // 可选清单地址：拉取刷新动态枚举（不用于拼装下载地址）
            if (!list_url.empty()) {
                std::string list_err;
                if (!SleepThemeDownloader::GetInstance().FetchThemeList(list_url, &list_err)) {
                    ESP_LOGW(kTag, "睡眠清单刷新失败（%s）：动态枚举不可用", list_err.c_str());
                }
            }
            // 切换/起播场景落 NVS（20261112 修复：此前只改内存不落盘，重启丢配置）
            SaveConfig();
            ResetCountdown(duration);
            EnterSleep(scene_, duration);   // 受理即应答：只投进入事件，资源准备在后台
            // 20261112 修复「睡眠切换主题/白噪不生效、随后跳回纯时钟」：
            // 立即尝试呈现——资源已在当前活动槽则整体换背景热替换（F-1 AC-3）；
            // 资源缺失则 ShowDial 内部转纯时钟兜底并经 EnsureThemeDownloaded 后台下载，
            // 其回调会刷新 slot_ 并在下载完成后热替换。原先经 EnsureSceneFromUrl 挂
            // 空回调：下载成功既不刷新 slot_ 也不重绘，槽位与 NVS 失同步后任何一次
            // ShowDial 都找不到新场景资源而退纯时钟（用户所见"切完又跳回默认"）。
            if (active_) {
                ShowDial();
            }
            cJSON* json = cJSON_CreateObject();
            cJSON_AddBoolToObject(json, "accepted", true);
            cJSON_AddStringToObject(json, "message", "睡眠模式受理，资源准备中");
            return json;
        });

    mcp.AddUserOnlyTool(
        "self.sleep.stop",
        "Exit sleep mode: stop the sleep music and restore the clock theme "
        "background, then go idle.",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            ExitSleep("manual");
            cJSON* json = cJSON_CreateObject();
            cJSON_AddBoolToObject(json, "accepted", true);
            return json;
        });

    // 20261127_sync-sleep-pause（§1.20）：服务端主动暂停/恢复下发入口，user_only 且幂等。
    mcp.AddUserOnlyTool(
        "self.sleep.pause",
        "Pause sleep playback on user request: duck audio, freeze the dial, "
        "and report paused/pause. Automatic resumes may not override it.",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            UserPause();
            cJSON* json = cJSON_CreateObject();
            cJSON_AddBoolToObject(json, "accepted", true);
            cJSON_AddStringToObject(json, "state", "paused");
            cJSON_AddStringToObject(json, "reason", "pause");
            return json;
        });

    mcp.AddUserOnlyTool(
        "self.sleep.resume",
        "Resume sleep playback previously paused by the user: unduck audio, "
        "restore the dial and report playing/resume.",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            UserResume();
            cJSON* json = cJSON_CreateObject();
            cJSON_AddBoolToObject(json, "accepted", true);
            cJSON_AddStringToObject(json, "state", "playing");
            cJSON_AddStringToObject(json, "reason", "resume");
            return json;
        });

    // ② 云端可调用入口（普通工具，进工具集合供大模型/语音调用，F-5 AC-10）。
    mcp.AddTool(
        "self.sleep.enter",
        "Enter sleep mode with the currently configured scene and duration.",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            EnterSleep(cfg_.theme, cfg_.duration);
            return std::string("ok");
        });

    mcp.AddTool(
        "self.sleep.exit",
        "Exit sleep mode and restore the previous screen.",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            ExitSleep("manual");
            return std::string("ok");
        });

    // ③ 配置工具（全可选：数值型缺省 -1 表示「不改」；字符串缺省空串表示「不改」）。
    mcp.AddTool(
        "self.sleep.config",
        "Read or update sleep mode configuration. Omitted fields keep their "
        "current value. `theme` is a scene id, `duration` is the auto-stop "
        "timeout in minutes (0 = no timeout), `brightness` is 0..100, "
        "`auto_enter` enables daily auto-enter, `auto_enter_hhmm` is the "
        "auto-enter time of day (HH:MM).",
        PropertyList({
            Property("theme", kPropertyTypeString, std::string()),
            Property("duration", kPropertyTypeInteger, kConfigUnset),
            Property("brightness", kPropertyTypeInteger, kConfigUnset),
            Property("auto_enter", kPropertyTypeBoolean, false),
            Property("auto_enter_hhmm", kPropertyTypeString, std::string()),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const std::string theme = p["theme"].value<std::string>();
            const int duration = p["duration"].value<int>();
            const int brightness = p["brightness"].value<int>();
            const bool auto_enter = p["auto_enter"].value<bool>();
            const std::string hhmm = p["auto_enter_hhmm"].value<std::string>();

            if (!theme.empty()) {
                if (!ValidateTheme(theme)) {
                    return std::string("invalid theme");
                }
                cfg_.theme = theme;
                scene_ = theme;
                if (active_) {
                    ShowDial();   // 睡眠中改配置：主题即时生效（F-7「当前睡眠会话生效」）
                }
            }
            if (duration != kConfigUnset) {
                if (!ValidateDuration(duration)) {
                    return std::string("invalid duration (0..1440)");
                }
                ResetCountdown(duration);
            }
            if (brightness != kConfigUnset) {
                if (!ValidateBrightness(brightness)) {
                    return std::string("invalid brightness (0..100)");
                }
                cfg_.brightness = brightness;
                brightness_ = brightness;
            }
            // auto_enter 为布尔：MCP 层无「未传」哨兵，缺省值 false 即「关闭自动进入」
            // （偏差记录见 tasks.md T-11）。
            cfg_.auto_enter = auto_enter;
            if (!hhmm.empty()) {
                int h = 0;
                int m = 0;
                if (!ParseHhmm(hhmm, &h, &m)) {
                    return std::string("invalid auto_enter_hhmm (HH:MM)");
                }
                cfg_.auto_hhmm = hhmm;
            }
            SaveConfig();
            return std::string("ok");
        });

    // ④ 云端切音乐 / 切主题（CHK-11：切主题并上报场景变化；换曲由服务端音乐泵决定）。
    mcp.AddTool(
        "self.sleep.scene",
        "Switch the sleep scene (and its music) while in sleep mode. Provide "
        "`scene_id` to pick a scene, or `step` (+1 = next, -1 = previous) to "
        "cycle through downloaded scenes.",
        PropertyList({
            Property("scene_id", kPropertyTypeString, std::string()),
            Property("step", kPropertyTypeInteger, 0),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const std::string id = p["scene_id"].value<std::string>();
            const int step = p["step"].value<int>();
            if (!id.empty()) {
                if (!ValidateTheme(id)) {
                    return std::string("invalid scene_id");
                }
                scene_ = id;
                cfg_.theme = id;
                SaveConfig();
                if (active_) {
                    ShowDial();   // 整体换背景与动画、时间轴复位（F-1 AC-3）
                }
                SendState("playing", "start");   // 场景标识更新上报（F-5 AC-12）
                return std::string("ok");
            }
            if (step != 0) {
                // 相对步进依赖「已下载主题」枚举：集合由服务端下发后动态构成（F-1 AC-9），
                // 当前尚无枚举集合（T-20 主题推送落地后接续），故如实返回不可用。
                (void)step;
                return std::string("scene cycling unavailable: no downloaded scene list yet");
            }
            return std::string("ok");
        });
}

// ── 内部：表盘装配与呈现 ──

void SleepApp::EnsureDial() {
    if (dial_ready_) {
        return;
    }
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    framework::DisplayDevice* display = (board != nullptr) ? board->GetDisplay() : nullptr;
    if (display == nullptr) {
        ESP_LOGW(kTag, "显示设备不可用：睡眠表盘不呈现（纯时钟降级待 T-20）");
        return;
    }
    dial_ready_ = dial_.Init(display);
    if (!dial_ready_) {
        ESP_LOGW(kTag, "表盘装配失败（双缓冲/渲染任务）");
    }
}

void SleepApp::ShowDial() {
  if (!dial_ready_) {
    return;
  }
  dial_.SetShowClock(true);
  dial_.SetAnimating(screen_on_);
  if (!dial_.Show(slot_, scene_)) {
    // 该场景呈现失败（资源缺失/损坏，F-1 AC-5：不崩溃、已呈现内容不受影响）；但睡眠
    // 态本身不得因此停在进入前的界面——转纯时钟兜底呈现并继续计时（F-1 AC-11：无主题
    // 包可用时以纯时钟进入，不因缺主题而拒绝进入）。
    ESP_LOGW(kTag, "场景 '%s' 呈现失败（资源缺失/损坏）：退化为纯时钟呈现", scene_.c_str());
    if (!dial_.ShowClockOnly()) {
        ESP_LOGW(kTag, "纯时钟兜底不可用（表盘未装配）：本次不呈现");
    }
    // 资源缺失 → 触发运行期下载（T-22 / F-1 AC-9）：后台进行，不阻塞睡眠态进入；
    // 到货后热替换重绘（下载期间保持纯时钟兜底）。
    EnsureThemeDownloaded();
  }
}

void SleepApp::EnsureThemeDownloaded() {
  auto& downloader = SleepThemeDownloader::GetInstance();
  if (downloader.HasSceneAsset(slot_, scene_)) {
    // 资源已在活动槽但呈现仍失败（尺寸/内容异常）：重新下载也无益，记警告等待下次进入。
    ESP_LOGW(kTag, "场景 '%s' 资源已存在但呈现失败：疑似资源损坏，本次不重下", scene_.c_str());
    return;
  }
  // 20261105 纠正：仅当本次会话有下发直链（self.sleep.start 随调 theme_pack_url）才后台下载；
  // 否则纯时钟兜底、不发起任何下载。
  if (pending_pack_url_.empty()) {
    ESP_LOGW(kTag, "场景 '%s' 无下发下载地址：纯时钟兜底呈现", scene_.c_str());
    return;
  }
  const std::string scene = scene_;
  downloader.EnsureSceneFromUrl(pending_pack_url_, scene, [this, scene](bool ok) {
    // 回调运行在下载任务上下文：仅做「槽位刷新 + 重绘」，不触碰状态迁移。
    if (!ok) {
      ESP_LOGW(kTag, "场景 '%s' 主题资源下载未完成：保持纯时钟呈现", scene.c_str());
      return;
    }
    slot_ = SleepThemeDownloader::GetInstance().ActiveSlot();
    if (!active_) {
      return;  // 已退出睡眠态：资源落盘即可，下次进入直接呈现
    }
    ESP_LOGI(kTag, "场景 '%s' 主题资源已就位：热替换呈现", scene.c_str());
    ShowDial();
  });
}

bool SleepApp::UpdateThemeFromUrl(const std::string& url) {
  // 服务端推送入口（xiaozhi action=update_sleep_theme）：地址必须是容器地址，
  // 主题 id 自地址推导（/download/<id>/…），推导不出则拒绝受理（避免写错文件）。
  if (url.rfind("http", 0) != 0) {
    ESP_LOGW(kTag, "推送主题包地址非法：%s", url.c_str());
    return false;
  }
  if (url.find("/download/") == std::string::npos) {
    ESP_LOGW(kTag, "推送主题包地址非容器地址（缺 /download/<id>/）：%s", url.c_str());
    return false;
  }
  const std::string scene = SceneIdFromManifestUrl(url);
  if (scene.empty()) {
    ESP_LOGW(kTag, "推送主题包主题标识推导失败：%s", url.c_str());
    return false;
  }
  auto& downloader = SleepThemeDownloader::GetInstance();
  downloader.EnsureSceneFromUrl(url, scene, [this, scene](bool ok) {
    if (!ok) {
      ESP_LOGW(kTag, "推送主题包下载未完成（场景=%s）：保持当前主题", scene.c_str());
      return;
    }
    slot_ = SleepThemeDownloader::GetInstance().ActiveSlot();
    ESP_LOGI(kTag, "推送主题包已生效（场景=%s 槽=%d）", scene.c_str(), slot_);
    if (!entered_) {
      return;  // 未进入睡眠态：资源落盘，下次进入直接呈现
    }
    scene_ = scene;
    cfg_.theme = scene;
    SaveConfig();
    if (active_) {
      ShowDial();  // 睡眠态中：立即热替换呈现
    }
  });
  return true;
}

void SleepApp::HideDial() {
    if (!dial_ready_) {
        return;
    }
    dial_.SetAnimating(false);
    dial_.Hide();
}

void SleepApp::ReleaseScreen() {
    if (app_ == nullptr) {
        return;
    }
    // 交还画面（F-4 AC-2）：数字人接管期间进入睡眠态须先交还，否则表盘与其争写帧缓冲。
    // HandleHumanCommand("off") 内部幂等（未接管时早退）。
    static_cast<App*>(app_)->HandleHumanCommand("off");
}

// ── 内部：节拍（时间文字 + 倒计时）──

void SleepApp::EnsureTimer() {
    if (beat_ != nullptr) {
        return;
    }
    const esp_timer_create_args_t args = {
        .callback = &SleepApp::BeatCb,
        .arg = this,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "sleep_beat",
        .skip_unhandled_events = false,
    };
    if (esp_timer_create(&args, &beat_) != ESP_OK) {
        ESP_LOGW(kTag, "节拍定时器创建失败（时间文字不刷新、定时退出不可用）");
        beat_ = nullptr;
    }
}

void SleepApp::StartBeat() {
    started_us_ = esp_timer_get_time();
    if (beat_ == nullptr) {
        return;
    }
    esp_timer_start_periodic(beat_, kBeatPeriodUs);
}

void SleepApp::StopBeat() {
    if (remain_ms_ > 0) {
        const int64_t elapsed = (esp_timer_get_time() - started_us_) / 1000;
        remain_ms_ -= elapsed;
        if (remain_ms_ < 0) {
            remain_ms_ = 0;
        }
    }
    if (beat_ != nullptr) {
        esp_timer_stop(beat_);
    }
}

void SleepApp::BeatCb(void* arg) {
    static_cast<SleepApp*>(arg)->OnBeat();
}

void SleepApp::OnBeat() {
    if (!active_) {
        return;   // 已让出前台（唤醒打断）：节拍空转不写屏
    }
    if (remain_ms_ > 0) {
        const int64_t elapsed = (esp_timer_get_time() - started_us_) / 1000;
        if (elapsed >= remain_ms_) {
            ExitSleep("timeout");   // 定时到点退出（F-4 退出意图之一）
            return;
        }
    }
    UpdateClockText();
}

void SleepApp::UpdateClockText() {
    const std::string text = FormatClock();
    if (text == clock_text_) {
        return;   // 分钟粒度：内容未变不触发重绘
    }
    clock_text_ = text;
    if (dial_ready_) {
        dial_.SetClockText(text.c_str());
    }
}

std::string SleepApp::FormatClock() {
    const time_t now = time(nullptr);
    if (now < kMinValidTime) {
        return std::string(kClockPlaceholder);
    }
    struct tm local = {};
    localtime_r(&now, &local);
    char buf[8] = {0};
    std::snprintf(buf, sizeof(buf), "%02d:%02d", local.tm_hour, local.tm_min);
    return std::string(buf);
}

// ── 内部：音频残留与上报 ──

void SleepApp::ClearAudioQueues() {
    // 音频残留清理（F-4 AC-7 / F-2 AC-2）：独立睡眠管线（SleepAudioSink，T-13/T-19）—— 清解码/
    // 播放队列残留 + 退订 route-2 监听者（会话结束）；退订幂等（Stop/ExitSleep 均达此）。
    if (sink_ != nullptr) {
        sink_->Reset();
        sink_->Unsubscribe();
    }
    music_active_ = false;
}

void SleepApp::SendState(const char* state, const char* reason) {
    // 报文格式与旧工程逐字一致（§1.5）；发送出口未就绪时丢弃并记日志，不阻塞状态迁移。
    char buf[192] = {0};
    std::snprintf(buf, sizeof(buf),
                  "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/sleep-state-changed\","
                  "\"params\":{\"state\":\"%s\",\"scene_id\":\"%s\",\"reason\":\"%s\"}}",
                  state, scene_.c_str(), reason);
    if (sender_) {
        sender_(std::string(buf));
        return;
    }
    ESP_LOGI(kTag, "sleep-state-changed（未绑定发送出口，丢弃）: %s", buf);
}

void SleepApp::OnMusicMessage(const std::string& payload) {
    // {"state":"start|stop","scene_id":"..."}（新信封取 payload 子对象，旧格式平铺等价）。
    // 字段缺失按忽略处理并记日志（§1.10）。
    cJSON* root = cJSON_Parse(payload.c_str());
    if (root == nullptr) {
        ESP_LOGW(kTag, "music 报文解析失败，忽略");
        return;
    }
    const cJSON* state_item = cJSON_GetObjectItemCaseSensitive(root, "state");
    if (!cJSON_IsString(state_item)) {
        cJSON_Delete(root);
        ESP_LOGW(kTag, "music 报文缺 state 字段，忽略");
        return;
    }
    const char* state = state_item->valuestring;
    if (std::strcmp(state, "start") == 0) {
        const cJSON* scene_item = cJSON_GetObjectItemCaseSensitive(root, "scene_id");
        if (cJSON_IsString(scene_item) && ValidateTheme(scene_item->valuestring)) {
            scene_ = scene_item->valuestring;
        }
        music_active_ = true;
        if (sink_ != nullptr) sink_->SetActive(true);  // 起播（unduck，route-2 音乐流）
        ESP_LOGI(kTag, "music start（scene=%s；音频入独立睡眠管线）", scene_.c_str());
    } else if (std::strcmp(state, "stop") == 0) {
        music_active_ = false;
        if (sink_ != nullptr) sink_->SetActive(false);  // 静默（duck）
        ESP_LOGI(kTag, "music stop（睡眠管线 duck 静默）");
    } else {
        ESP_LOGW(kTag, "music 未知 state '%s'，忽略", state);
    }
    cJSON_Delete(root);
}

}  // namespace app
