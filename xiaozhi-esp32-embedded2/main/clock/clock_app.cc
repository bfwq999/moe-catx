// 钟表应用实现（20261027_rebuild-clock-theme，T-9）
//
// 送显沿用睡眠表盘已验证的三要素：先 PushInFlight 避让 → 逐行 BlitStrip 喂条带 →
// FlushFrameRect 送子矩形（plan/embedded2-api.md §2.3）。自持 RGB565 画布，与面板像素
// 格式解耦（虚拟板 32bpp、真机板 16bpp 均走同一条路）。

#include "clock_app.h"

#include <string.h>
#include <time.h>
#include <cstdio>

#include "device/board.h"
#include "device/display.h"
#include "device/network.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：clock_face 经 Launch，kInternalFirst 原值平移）
#include "message_channel.h"  // framework::message::MessageChannel（进度通知上行封装）
#include "mcp_server.h"       // framework::mcp::McpServer（时钟 MCP 工具注册，clock-theme）
#include "sdkconfig.h"
#include "storage.h"

#include "app_states.h"
#include "clock_layout.h"
#include "clock_timezone.h"   // 设备时区（20261114_device-timezone：启动装载 AC-31）
#include "clock_config.h"     // 表盘配置真源（20261126_clock-device-config：NVS 键面 + 校验）
#include "clock_lifecycle.h"
#include "clock_text.h"
#include "clock_theme_field.h"
#include "clock_viewport.h"
#include "application.h"  // app::WithDeviceAuth（设备凭证网络接口包装，F-11）

namespace app {
namespace clock {

namespace {
constexpr const char* kTag = "clock_app";
constexpr int kFrameIntervalMs = 50;   // 20fps 上限（plan §2 性能目标）
constexpr int kTaskStack = 4096;
// 等渲染任务退出的上限：交还资源前必须等它退出（不可带着在写的画布释放）。
// 注：渲染循环已切片化（≤20ms 感知退出），故最坏退出延迟 = 单帧渲染耗时。真机单帧 ~50ms，
// 但 QEMU 纯软件渲染 + 真实音频负载下整屏 466² 逐像素转换单帧可达数秒，200ms 远不够 →
// WaitTaskExit 超时、皮肤（~1.3MB）滞留、数字人紧接着接管即 NO_MEM 降级。放宽到 3 秒，
// 足以覆盖 QEMU 慢帧，也覆盖 175C 真机整屏送显 50~150ms + 队列积压的退出诉求；
// 真机仍是单帧量级，无感。
// 以 tick 计（非毫秒）：CONFIG_FREERTOS_HZ=100 ⇒ 1 tick=10ms，300 tick=3s。
// 此前按毫秒循环 3000 次 pdMS_TO_TICKS(1)，在 HZ=100 下整除为 0，vTaskDelay(0) 不阻塞⇒
// 3000 次空转 yield 几十毫秒即耗尽预算，3 秒形同虚设。
constexpr int kTaskJoinWaitTicks = 300;
}  // namespace

struct ClockApp::TextCtx {
    ClockApp* self = nullptr;
};

ClockApp::~ClockApp() {
    Stop();
    FreeCanvas();
    delete text_ctx_;
    text_ctx_ = nullptr;
}

esp_err_t ClockApp::Init() {
    // 启动装载时区（20261114_device-timezone AC-31）：先读 NVS timezone_offset 应用 TZ
    // （无键/损坏 ⇒ 出厂默认 UTC-8），再进入渲染——保证首帧 localtime_r 即按已配置时区分解。
    (void)app::clock::ClockTimezoneLoadFromNvs();
    // 启动装载表盘配置（20261126_clock-device-config）：时间制式与最近成功应用的
    // 主题包 id 都以设备端 NVS 为唯一真源——保证首帧即按配置呈现、get_config 即答。
    use_24h_ = ClockConfigLoadUse24hFromNvs();
    package_id_ = ClockConfigLoadPackageIdFromNvs();
    ESP_LOGI(kTag, "表盘配置装载: use_24h=%d package_id=%s", (int)use_24h_,
             package_id_.empty() ? "(未绑定)" : package_id_.c_str());
    // 一次性校时：网络就绪后起独立任务（事件回调内不得阻塞）
    const esp_err_t e1 = framework::EventBus::Instance().Subscribe(framework::kNetworkEventBase,
                                                                   framework::kAnyEventId, this);
    if (e1 != ESP_OK) {
        ESP_LOGW(kTag, "网络事件订阅失败：%d", e1);
        return e1;
    }
    // 网络接口注入不在本函数做：Init 由 framework::App::Init 步 ③ SetupEventListeners
    // 驱动，早于步 ④ 板级装配（GetBoard 此时恒为 nullptr，注入会被静默跳过）。
    // 改为运行期受理入口现取（见 InjectNetworkIfNeeded），与数字人主题更新同款。
    updater_.SetHooks([this]() { ReleaseHeavyResources(); }, [this]() {
        tried_ = false;   // 覆盖后允许重新装载（不永久降级，AC-15）
        if (foreground_) {
            EnsureLoaded();
            EnsureDay();
        }
    });
    // 下载进度上行：供服务端落任务终态与 /progress 轮询驱动移动端进度条（clock-theme）。
    updater_.SetProgressHook(
        [this](ClockUpdater::DownloadPhase phase, int progress, size_t received,
               size_t total) { SendClockProgress(phase, progress, received, total); });
    // 注册时钟主题下发的 MCP 工具（对齐 clock_handler.py 的 MCP_CLOCK_TOOL）。
    RegisterMcpTools();
    // 日更入口与项目级 OTA 基址同源同前缀，缺省时由其推导（避免再引入一份地址配置）
    if (updater_.today_endpoint().empty()) {
        char endpoint[256] = {0};
        if (DeriveTodayEndpoint(CONFIG_OTA_URL, endpoint, sizeof(endpoint))) {
            updater_.SetTodayEndpoint(endpoint);
            ESP_LOGI(kTag, "今日主题入口：%s", endpoint);
        } else {
            ESP_LOGW(kTag, "未能由 OTA 基址推导今日主题入口，日更不触发");
        }
    }
    return ESP_OK;
}

esp_err_t ClockApp::Start() {
    ESP_LOGI(kTag, "Start() 被调用: foreground_=%d running_=%d task_=%p", (int)foreground_,
             (int)running_, (void*)task_);
    // 幂等门禁（2026-11-27 修复：30s 空闲退出会话后屏幕卡在数字人最后一帧）。
    // 只有「已在前台 **且渲染任务确在跑**」才允许幂等早退。此前仅凭 foreground_ 早退：
    // 上一次 Start 在数字人尚未交还（PSRAM 仍被占）时装载主题 / 画布失败，函数会保留
    // foreground_=true 而 running_ 仍为 false（「保持静止画面」降级）；随后数字人交还完成
    // 触发的 Resume 会在这里被误判成幂等直接返回，钟表再没有任何机会重试 ⇒ 屏幕永久冻结。
    if (foreground_ && running_ && task_ != nullptr) {
        ESP_LOGI(kTag, "Start() 已在前台且渲染在跑，幂等返回");
        return ESP_OK;   // 幂等（AC-14/UT-32）
    }
    if (foreground_) {
        // 前次装载失败会在 EnsureLoaded 留下 tried_=true（kSkipTried 直接拒绝重试）。既然
        // 本次是一次明确的重试入口（资源水位已变化：数字人交还 / 时钟皮肤已让出），必须
        // 清掉该标记，否则重试仍是空转、钟表永远装不回来。
        tried_ = false;
        ESP_LOGW(kTag, "Start() 前次未成功启动（running_=%d task_=%p），本次重试装载",
                 (int)running_, (void*)task_);
    }
    foreground_ = true;
    WaitTaskExit();   // 上一轮任务可能仍在退出途中：先等，杜绝两个任务同时写同一画布
    // 画布重试预算：主题已装载但画布没拿到时，多半是数字人资源尚未归位（交还是非阻塞的），
    // 等资源归位后重试，避免一次瞬时 NO_MEM 变成**永久**静止画面（2026-11-07 真机复盘）。
    static constexpr int kCanvasRetryCount = 10;
    static constexpr uint32_t kCanvasRetryDelayMs = 200;
    bool loaded = EnsureLoaded();
    for (int attempt = 0; !loaded && attempt < kCanvasRetryCount && theme_.valid(); ++attempt) {
        vTaskDelay(pdMS_TO_TICKS(kCanvasRetryDelayMs));
        loaded = EnsureLoaded();
        if (loaded) {
            ESP_LOGI(kTag, "Start() 画布在等待资源归位后分配成功（重试 %d 次）", attempt + 1);
        }
    }
    if (!loaded) {
        // 两条路都不通：保持静止画面，不崩溃（不算启动失败）
        ESP_LOGE(kTag, "Start() 装载主题失败（外部主题与内置默认主题均不可用）：保持静止画面");
        return ESP_OK;
    }
    if (!EnsureDay()) {
        ESP_LOGE(kTag, "Start() 解码当日底图失败：保持静止画面");
        return ESP_OK;
    }
    running_ = true;
    if (task_ == nullptr) {
        ESP_LOGI(kTag, "Start() 创建渲染任务 clock_face");
        // clock_face 经统一门面 Launch（kInternalFirst），原值平移（kTaskStack/优先级2/绑核1，F-9）
        framework::task::TaskSpec clock_face_spec{"clock_face", kTaskStack, 2, 1,
            framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
        // task_ 声明为 volatile TaskHandle_t（Pause/Start 轮询须见最新值），其地址是
        // volatile 指针，不能直接传给 Launch 的 TaskHandle_t* 形参；用局部句柄承接再
        // 写回 volatile 成员，语义不变且规避 invalid conversion 编译错误。
        TaskHandle_t launched = nullptr;
        if (framework::task::Launch(clock_face_spec, &ClockApp::RenderTask, this, &launched)) {
            task_ = launched;
        }
    } else {
        ESP_LOGW(kTag, "Start() 渲染任务已存在（未重新创建）");
    }
    ESP_LOGI(kTag, "Start() 完成：钟面渲染已启动 (design_=%d W_=%d H_=%d offset_=%d)",
             design_, W_, H_, offset_);
    return ESP_OK;
}

esp_err_t ClockApp::Stop() {
    Pause();
    return ESP_OK;
}

esp_err_t ClockApp::Pause() {
    running_ = false;
    foreground_ = false;
    WaitTaskExit();   // 等渲染任务真正退出后交还，避免释放仍在写的画布
    if (ShouldReleaseAfterPause(task_ == nullptr)) {
        // 离开前台即交还大块资源（AC-14/UT-45）：非前台不得继续占用 PSRAM
        ReleaseHeavyResources();
    } else {
        // 宁可本轮不交还，也不带着在写的画布释放
        ESP_LOGW(kTag, "渲染任务未及时退出，本轮保留大块资源");
    }
    return ESP_OK;
}

void ClockApp::WaitTaskExit() {
    for (int i = 0; i < kTaskJoinWaitTicks && task_ != nullptr; ++i) {
        vTaskDelay(1);   // 1 tick=10ms（HZ=100）；pdMS_TO_TICKS(1) 取整为 0，不能用于等待
    }
    // 诊断（2026-11-04）：若 3s 内任务仍未退，打印其句柄与运行标志，确认是「慢帧」还是「卡死」。
    if (task_ != nullptr) {
        ESP_LOGW(kTag, "WaitTaskExit 超时：渲染任务未退 task_=%p running_=%d foreground_=%d",
                 (void*)task_, (int)running_, (int)foreground_);
    }
}

esp_err_t ClockApp::Resume() {
    return Start();
}

framework::MainState ClockApp::State() const {
    return kClock;
}

bool ClockApp::ReleaseHeavyResources() {
    // 释放屏障（2026-10-29 崩溃复盘）：**（vv keep）画布绝不能在渲染任务还在逐行送显时被释放。**
    // 本函数有三条外部调用路径 —— Pause()、主程序的呈现接管（application.cc 对前台主动让出
    // PSRAM）、以及主题更新器的 pre-hook。此前只有 Pause() 内部有 WaitTaskExit 保护，而主程序
    // 接管路径是在 `fg->Pause()` 之后**无条件**再调一次本函数，等于绕过了那道保护：渲染任务
    // 仍卡在 PresentDirty 的逐行 BlitStrip 里，画布却被 free 且指针置空，下一行算源地址变成
    // `nullptr + 720` ⇒ LoadProhibited panic 重启（接管日志可见「渲染任务未及时退出」warn）。
    // 故把屏障下沉到本函数：任何调用路径都先确认渲染循环已退出，退出不了就本轮不释放。
    // 2026-11-03：返回 bool 供接管路径感知「未释放」并确定性重试（此前仅告警，调用方无从
    // 区分，数字人在皮肤滞留下装载即 NO_MEM 降级）。
    WaitTaskExit();
    if (task_ != nullptr) {
        ESP_LOGW(kTag, "渲染任务未退出：本轮保留大块资源，稍后重试释放");
        return false;
    }
    FreeCanvas();
    theme_.FreeDayAnim(&anim_);
    theme_.Unload();
    tried_ = false;   // 复位「已尝试装载」，下次进入会重来（AC-15）
    day_ = -1;        // 复位「当日已解码」：底图已随画布释放，重装后必须重新解码，不得复用空底图
    return true;
}

void ClockApp::MaybeFetchDaily() {
    const time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    const bool synced = TimeSynced(static_cast<int64_t>(now));
    const int today = tm_now.tm_yday;   // 年积日：跨零点即变化，同一天幂等
    if (!ShouldFetchDaily(synced, online_, updater_.busy(), last_daily_day_, today)) {
        return;
    }
    last_daily_day_ = today;
    InjectNetworkIfNeeded();   // 日更与 MCP 下发共用同一更新器：受理前同样现取网络接口
    if (!updater_.FetchDailyToday()) {
        // AC-17：拉取未受理 ⇒ 保持当前主题不变，仅记一次失败；下一天再试
        ESP_LOGW(kTag, "今日主题拉取未受理（离线或已有获取在跑），保持当前主题");
    }
}

void ClockApp::InjectNetworkIfNeeded() {
    // 板级网络接口运行期现取（与数字人主题更新同款，不用全局单例）。Init 阶段板级
    // 尚未装配（framework::App::Init 步 ③ 早于步 ④），故注入推迟到两个受理入口；
    // 此处重复取同板级接口，幂等无害。
    if (app_ == nullptr || app_->GetBoard() == nullptr) {
        ESP_LOGW(kTag, "板级未就绪，网络接口未注入（本次更新将失败）");
        return;
    }
    framework::NetworkDevice* net = app_->GetBoard()->GetNetwork();
    if (net != nullptr) {
        updater_.SetNetworkInterface(app::WithDeviceAuth(net));  // F-11：凭证包装接口
        updater_.SetDeviceId(app::DeviceIdString());  // today 自报设备标识，与 OTA/WS 同源
    }
}

bool ClockApp::UpdateTheme(const std::string& url) {
    InjectNetworkIfNeeded();   // 受理前现取板级网络接口（Init 阶段板级未装配，见 InjectNetworkIfNeeded 注释）
    return updater_.Update(url);
}

void ClockApp::RegisterMcpTools() {
    auto& mcp = framework::mcp::McpServer::GetInstance();
    using framework::mcp::Property;
    using framework::mcp::PropertyList;
    using framework::mcp::ReturnValue;
    using framework::mcp::kPropertyTypeString;
    using framework::mcp::kPropertyTypeInteger;   // set_config 的 use_24h（0/1）

    // user_only：设备默认不在 tools/list 上报（大模型看不到），但 tools/call 仍可执行，
    // 与 clock_handler.py 的 skip_has_tool=True 口径一致。
    mcp.AddUserOnlyTool(
        "self.clock.update_and_reload",
        "下载并热重载时钟主题：从给定 URL 拉取时钟主题容器，整包校验后覆盖 "
        "/assets/clock/clock.bin 并重载呈现，无需重启。下载过程经 "
        "notifications/clock-download-progress 上行进度。成功受理返回 ok；"
        "地址为空或已有更新在跑（忙拒）返回错误文本。",
        PropertyList({
            Property("url", kPropertyTypeString),
            Property("task_id", kPropertyTypeString, std::string("")),
            // 20261126_clock-device-config：下发的主题包 id（可选）。下载成功终态
            // 时落设备 NVS，作为移动端恢复选中态的设备侧真源；旧服务端不带该参数。
            Property("package_id", kPropertyTypeString, std::string("")),
        }),
        [this](const PropertyList& p) -> ReturnValue {
            std::string url = p["url"].value<std::string>();
            clock_task_id_ = p["task_id"].value<std::string>();
            // 包 id 门禁：合法才挂到 pending（下载成功终态落 NVS）；空/非法 ⇒ 空
            //（旧清单形态或非法值都不记录，设备侧真源保持既有值）。
            const std::string pkg = p["package_id"].value<std::string>();
            pending_package_id_ =
                ClockPackageIdValid(pkg.c_str()) ? pkg : std::string();
            if (url.empty()) {
                return std::string("地址为空，拒绝更新");
            }
            if (!UpdateTheme(url)) {
                return std::string("时钟更新未受理（已在更新中或地址不可达）");
            }
            return std::string("ok");
        });

    // 表盘配置读取（20261126_clock-device-config）：移动端进配置页时经服务端
    // 直调拉取设备端真源——当前主题包 id 与时间制式。返回 JSON 文本。
    mcp.AddUserOnlyTool(
        "self.clock.get_config",
        "读取时钟表盘配置：返回 JSON 文本 {\"package_id\":\"<当前主题包id或空>\","
        "\"use_24h\":true|false}。无入参。",
        PropertyList(),
        [this](const PropertyList& p) -> ReturnValue {
            (void)p;
            // package_id 经写入门禁校验（非法历史值不拼入 JSON，防注入）
            const bool pkg_ok = ClockPackageIdValid(package_id_.c_str());
            char buf[128] = {0};
            const int n = snprintf(
                buf, sizeof(buf), "{\"package_id\":\"%s\",\"use_24h\":%s}",
                pkg_ok ? package_id_.c_str() : "", use_24h_ ? "true" : "false");
            if (n <= 0 || static_cast<size_t>(n) >= sizeof(buf)) {
                return std::string("{\"package_id\":\"\",\"use_24h\":true}");
            }
            return std::string(buf, static_cast<size_t>(n));
        });

    // 表盘配置写入（20261126_clock-device-config）：移动端切换 24 小时制时经
    // 服务端直调写入设备——内存即时生效（渲染逐帧自然跟随）+ NVS 持久化。
    // 入参 use_24h：0=12 小时制 / 1=24 小时制；非法值忙拒不落盘。
    mcp.AddUserOnlyTool(
        "self.clock.set_config",
        "写入时钟表盘配置（当前仅支持时间制式）：use_24h=1 即 24 小时制，"
        "0 即 12 小时制（上午/下午前缀）。返回确认 JSON "
        "{\"use_24h\":true|false}；非法值返回错误文本。",
        PropertyList({
            Property("use_24h", kPropertyTypeInteger, 0, 1),   // 0=12h / 1=24h（协议层即限幅）
        }),
        [this](const PropertyList& p) -> ReturnValue {
            const int value = p["use_24h"].value<int>();
            if (!ClockUse24hValueValid(value)) {
                return std::string("use_24h 仅接受 0（12h）/ 1（24h）");
            }
            use_24h_ = (value == 1);
            ClockConfigSaveUse24hToNvs(use_24h_);
            ESP_LOGI(kTag, "表盘制式已切换: use_24h=%d", (int)use_24h_);
            char buf[32] = {0};
            snprintf(buf, sizeof(buf), "{\"use_24h\":%s}", use_24h_ ? "true" : "false");
            return std::string(buf);
        });
}

void ClockApp::SendClockProgress(ClockUpdater::DownloadPhase phase, int progress,
                                 size_t received, size_t total) {
    if (clock_task_id_.empty()) {
        return;   // 非 MCP 下发触发的更新（如日更）不上行 task 进度
    }
    // status 口径与服务端 _handle_clock_progress_notification 对齐：
    // downloading=下载中（仅刷进度），success/failed=设备终态（服务端落 completed/failed）。
    const char* status = "downloading";
    if (phase == ClockUpdater::DownloadPhase::kSuccess) {
        status = "success";
        // 成功终态（20261126_clock-device-config）：整包校验通过即把本次下发对应的
        // 主题包 id 落设备真源（NVS + 内存缓存），供移动端进配置页拉取恢复选中态。
        // 非下发触发的更新（如日更）pending 为空，保持既有值不动。
        if (!pending_package_id_.empty()) {
            package_id_ = pending_package_id_;
            ClockConfigSavePackageIdToNvs(package_id_);
        }
    } else if (phase == ClockUpdater::DownloadPhase::kFailed) {
        status = "failed";
    }
    // task_id 由服务端生成（UUID 形态，仅含字母数字与连字符，可直接拼 JSON 字符串）。
    char buf[256] = {0};
    int n = snprintf(
        buf, sizeof(buf),
        "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/clock-download-progress\","
        "\"params\":{\"task_id\":\"%s\",\"status\":\"%s\",\"progress\":%d,"
        "\"received\":%zu,\"total\":%zu}}",
        clock_task_id_.c_str(), status, progress, received, total);
    if (n > 0 && static_cast<size_t>(n) < sizeof(buf)) {
        framework::message::MessageChannel::Instance().Send(
            "mcp", std::string(buf, static_cast<size_t>(n)));
    }
}

void ClockApp::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    (void)payload;
    if (base != framework::kNetworkEventBase ||
        id != static_cast<int32_t>(framework::NetworkDevice::kNetworkUp)) {
        return;
    }
    online_ = true;   // 日更触发的必要条件之一（AC-16：已校时且在线）
    // 一次性：退订后再干活（与 ota_service 同纪律）
    framework::EventBus::Instance().Unsubscribe(framework::kNetworkEventBase, framework::kAnyEventId,
                                                this);
    esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "pool.ntp.org");
    esp_sntp_init();
    ESP_LOGI(kTag, "网络就绪，已启动校时");
}

// ── 内部 ─────────────────────────────────────────────────────────────────

void ClockApp::AllocCanvas() {
    if (design_ <= 0) {
        return;
    }
    const size_t bytes = static_cast<size_t>(design_) * design_ * sizeof(uint16_t);
    // 首选：boot 期预留池（2026-11-27）——整轮借出两块，运行期零分配，绕开数字人长驻
    // 造成的 PSRAM 碎片化（未预留 / 预留尺寸不足 / 已有半套画布时才回退堆分配）。
    if (fb_ == nullptr && base_ == nullptr && !canvas_from_pool_) {
        unsigned char* first = nullptr;
        unsigned char* second = nullptr;
        if (canvas_pool_.TakePair(bytes, &first, &second)) {
            fb_ = reinterpret_cast<uint16_t*>(first);
            base_ = reinterpret_cast<uint16_t*>(second);
            canvas_from_pool_ = true;
            return;
        }
    }
    // 背景解码缓冲（JPEG 输出）**必须 16 字节对齐**：ESP JPEG 解码器硬性要求
    // （Output buffer address is not 16-byte aligned），否则底图解码失败、钟面空白。
    // heap_caps_malloc 仅保证 8 字节对齐，故这里用 aligned_alloc。
    // 两块缓冲**分别**判空：PSRAM 紧张时可能只拿到其中一块，早实现「fb_ 非空即返回」
    // 的幂等判断会让另一块永远补不上（2026-11-07 真机复盘：fb_=0 base_=0）。
    if (fb_ == nullptr) {
        fb_ = static_cast<uint16_t*>(
            heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    if (base_ == nullptr) {
        base_ = static_cast<uint16_t*>(
            heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    }
    canvas_from_pool_ = false;
}

void ClockApp::FreeCanvas() {
    if (canvas_from_pool_) {
        // 池内画布：只归还借出标记，底层块是 boot 预留的常驻内存，绝不 free ——
        // 否则下次回钟表又要重新分配，重新掉进碎片化陷阱。
        canvas_pool_.ReleasePair();
        fb_ = nullptr;
        base_ = nullptr;
        canvas_from_pool_ = false;
        return;
    }
    if (fb_ != nullptr) {
        heap_caps_free(fb_);
        fb_ = nullptr;
    }
    if (base_ != nullptr) {
        heap_caps_free(base_);
        base_ = nullptr;
    }
}

// boot 期画布预留（2026-11-27）：必须在数字人长驻预装载之前调用（见 app::App::OnBoardReady）。
// 预留尺寸按面板最大边长（boot 期主题未装载、design 未知）；主题实际 design 更小时池会有
// 少量富余（TakePair 只按需切分，不影响正确性），更大时 TakePair 失败并回退堆分配。
bool ClockApp::PreallocateCanvas(int panel_w, int panel_h) {
    if (panel_w <= 0 || panel_h <= 0) {
        ESP_LOGW(kTag, "PreallocateCanvas: 非法面板尺寸 %dx%d", panel_w, panel_h);
        return false;
    }
    const int side = (panel_w > panel_h) ? panel_w : panel_h;
    const size_t block = static_cast<size_t>(side) * static_cast<size_t>(side) * sizeof(uint16_t);
    const size_t total = ClockCanvasPoolBytes(side);
    if (canvas_pool_.capacity() >= total) {
        ESP_LOGI(kTag, "PreallocateCanvas: 已预留 %uB，跳过（面板 %dx%d）",
                 static_cast<unsigned>(canvas_pool_.capacity()), panel_w, panel_h);
        return true;
    }
    if (canvas_pool_.base() != nullptr) {
        // 面板尺寸变更导致预留偏小：先释放旧块再重留（仅可能发生在分辨率切换的板型上）。
        if (canvas_pool_.in_use()) {
            ESP_LOGW(kTag, "PreallocateCanvas: 池仍在借用中（画布在用），本轮不重留");
            return false;
        }
        heap_caps_free(canvas_pool_.base());
        canvas_pool_.Adopt(nullptr, 0);
    }
    auto* base = static_cast<unsigned char*>(
        heap_caps_aligned_alloc(kClockCanvasAlign, total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (base == nullptr) {
        // 水位诊断：与 EnsureLoaded 失败日志同口径，便于区分「总量不足 / 碎片化」。
        ESP_LOGW(kTag, "PreallocateCanvas: 预留 %uB 失败（PSRAM 空闲=%u 最大连续块=%u），"
                       "回退运行期按需分配",
                 static_cast<unsigned>(total),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                 static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
        return false;
    }
    canvas_pool_.Adopt(base, total);
    ESP_LOGI(kTag, "PreallocateCanvas: 已为钟面预留 2×%uB（面板 %dx%d，池共 %uB）",
             static_cast<unsigned>(block), panel_w, panel_h, static_cast<unsigned>(total));
    return true;
}

bool ClockApp::EnsureLoaded() {
    const LoadAction action = DecideLoad(theme_.valid(), tried_);
    ESP_LOGI(kTag, "EnsureLoaded: valid=%d tried=%d action=%d", (int)theme_.valid(), (int)tried_,
             (int)action);
    if (action == LoadAction::kSkipValid) {
        // 主题已装载：画布也在就绪 ⇒ 直接复用。**画布缺失时不能直接返回成功**——
        // 上一轮画布分配失败（PSRAM 被数字人占用）后主题仍 valid，本分支会永远跳过
        // 画布分配 ⇒ 钟表永久静止画面（2026-11-07 真机复盘）。
        if (fb_ != nullptr && base_ != nullptr) {
            ESP_LOGI(kTag, "EnsureLoaded: 主题已有效，跳过装载");
            return true;
        }
        ESP_LOGW(kTag, "EnsureLoaded: 主题已有效但画布缺失，重试画布分配");
        return AllocCanvasIfNeeded();
    }
    if (action == LoadAction::kSkipTried) {
        ESP_LOGW(kTag, "EnsureLoaded: 已尝试装载且失败，不再重试");
        return false;   // 已试过且失败：不再反复尝试（告警不刷屏）
    }
    tried_ = true;
    if (!theme_.Load(kClockThemePath) && ShouldFallBackToDefault(theme_.valid())) {
        // AC-4 / DEC-14：外部主题不可用 ⇒ 改用内置默认主题呈现完整钟面，不退纯文本
        if (!warned_) {
            ESP_LOGW(kTag, "外部主题不可用（%s），改用内置默认主题呈现", kClockThemePath);
            warned_ = true;
        }
        if (!theme_.LoadDefault()) {
            degraded_ = true;
            ESP_LOGE(kTag, "EnsureLoaded: 内置默认主题也装载失败，进入降级");
            return false;
        }
        ESP_LOGI(kTag, "EnsureLoaded: 已回落内置默认主题");
    } else if (!theme_.Load(kClockThemePath)) {
        ESP_LOGE(kTag, "EnsureLoaded: 外部主题装载失败且无需回落（valid=%d）", (int)theme_.valid());
        return false;
    } else {
        ESP_LOGI(kTag, "EnsureLoaded: 外部主题装载成功");
    }
    degraded_ = false;
    return AllocCanvasIfNeeded();
}

// 视口计算 + 画布分配（EnsureLoaded 装载路径与「画布缺失重试」共用）。
// 画布分配失败多为**瞬时**不足：数字人交还是非阻塞的（渲染任务空闲后才释放），其
// ~5.5MB PSRAM 主题 + 画布尚未归位时，时钟画布拿不到连续块（2026-11-07 真机复盘）。
bool ClockApp::AllocCanvasIfNeeded() {
    // 视口：面板与基准不一致时居中留边（不缩放）
    framework::DisplayDevice* disp =
        (app_ != nullptr && app_->GetBoard() != nullptr) ? app_->GetBoard()->GetDisplay() : nullptr;
    W_ = (disp != nullptr) ? disp->Width() : 0;
    H_ = (disp != nullptr) ? disp->Height() : 0;
    design_ = theme_.design();
    // 圆形有效区（AC-19 / D-CHA-01）：基准内接圆 = CircleEffectiveOf(design_)，圆心对齐面板
    // 中心；内容应填满该内接圆（由主题设计保证），圆外由物理圆屏裁切（360 圆屏已 1:1 居中，
    // offset_==0）。居中偏移与方形口径一致（圆与方形同中心、同基准），复用 ViewportOffset。
    offset_ = ViewportOffset(W_, design_);
    AllocCanvas();
    if (fb_ == nullptr || base_ == nullptr) {
        // 水位诊断（对齐数字人 EnsureLoaded 的日志口径）：空闲总量 < 两块画布之和 ⇒ 总量不足；
        // 空闲充足但最大连续块 < 单块 ⇒ 堆碎片化。据此区分「数字人长驻占总量」与「堆布局」两类根因。
        ESP_LOGE(kTag, "EnsureLoaded: 画布分配失败 (fb_=%p base_=%p design_=%d) 需 2×%uB，"
                       "PSRAM 空闲=%u 最大连续块=%u",
                 (void*)fb_, (void*)base_, design_,
                 static_cast<unsigned>(static_cast<size_t>(design_) * design_ * sizeof(uint16_t)),
                 static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
                 static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
        return false;
    }
    ESP_LOGI(kTag, "EnsureLoaded: 画布分配成功 (design_=%d W_=%d H_=%d offset_=%d)", design_, W_,
             H_, offset_);
    return true;
}

bool ClockApp::EnsureDay() {
    if (!theme_.valid() || fb_ == nullptr || base_ == nullptr) {
        return false;
    }
    if (day_ >= 0) {
        ESP_LOGI(kTag, "EnsureDay: 底图已解码，跳过");
        return true;   // 底图已解码：单张固定底板，不重复解码
    }
    if (!theme_.DecodeBackground(base_, design_ * design_)) {
        ESP_LOGE(kTag, "EnsureDay: 当日底图解码失败（JPEG 解码失败？design_=%d）", design_);
        return false;
    }
    ESP_LOGI(kTag, "EnsureDay: 当日底图解码成功");
    theme_.FreeDayAnim(&anim_);
    theme_.LoadDayAnim(&anim_);
    layout_ = theme_.layout();
    day_ = 0;
    return true;
}

void ClockApp::DrawTextCb(void* ctx, uint16_t* fb, int w, int h) {
    TextCtx* c = static_cast<TextCtx*>(ctx);
    (void)w;
    (void)h;
    if (c == nullptr || c->self == nullptr) {
        return;
    }
    c->self->DrawTextOverlay();
}

void ClockApp::DrawTextOverlay() {
    if (fb_ == nullptr) {
        return;
    }
    const time_t now = time(nullptr);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    const bool synced = TimeSynced(static_cast<int64_t>(now));
    char tstr[16] = {0};
    char dstr[16] = {0};
    char wstr[16] = {0};
    if (!FormatClock(tm_now.tm_hour, tm_now.tm_min, tm_now.tm_mon + 1, tm_now.tm_mday, synced,
                     tstr, sizeof(tstr), dstr, sizeof(dstr), use_24h_) ||
        !FormatWeekday(tm_now.tm_wday, synced, wstr, sizeof(wstr))) {
        return;
    }
    // 设计坐标（画布按 design_ 分配，stride 也是 design_ —— **不是面板宽 W_**）；
    // 由画布到面板的居中平移只在 PresentDirty 送显这一步做（见该函数注释）。
    // 时间行盒内实测居中：布局时间盒是「整条时间带」声明（盒中心 ≈ 画布中心），但矢量
    // 字体实排宽 ≠ 旧位图口径（adv/adv_colon 已不参与渲染），按盒左缘落笔会整体左偏
    // （用户实测「13:28」左偏 ~30px）——先量宽再落笔，与睡眠表盘（sleep_dial.cc）同款。
    // 日期/星期行仍按盒左缘落笔：x 是相对底图烤入「周六 |」分隔线的相对定位，不可居中。
    const int time_w = MeasureTextAdvance(tstr, layout_.time.size);
    DrawTextTinted(tstr, layout_.time, CenteredOriginX(layout_.time.x, layout_.time.w, time_w),
                   layout_.time.y, fb_, design_, design_);
    DrawTextTinted(dstr, layout_.date, layout_.date.x, layout_.date.y, fb_, design_, design_);
    DrawTextTinted(wstr, layout_.weekday, layout_.weekday.x, layout_.weekday.y, fb_, design_,
                   design_);
}

void ClockApp::PresentDirty(const Rect& r) {
    if (r.empty()) {
        return;
    }
    framework::DisplayDevice* disp =
        (app_ != nullptr && app_->GetBoard() != nullptr) ? app_->GetBoard()->GetDisplay() : nullptr;
    if (disp == nullptr) {
        return;
    }
    // 坐标口径：**入参 r 为面板坐标**，画布 fb_ 则是按设计基准 design_ 分配的（stride=design_）。
    // 面板上只有 [offset_, offset_+design_) 这块居中区域有画布内容，四周留边。此前本函数按
    // 面板宽 W_ 计算源偏移（y*W_ + r.x），而 fb_ 只有 design_*design_ 个元素 —— 面板 466 大于
    // 设计基准 360 时索引冲出画布末尾，越界写破坏相邻 PSRAM heap header（实测 CORRUPT HEAP：
    // Bad head … Expected 0xabba1234，assert multi_heap_poisoning → panic 重启）。
    // 修法：先把面板矩形减 offset_ 换算到画布坐标并裁进画布边界，再逐行取源、目标加回 offset_。
    const int canv_w = design_;
    const int canv_h = design_;
    int sx = r.x - offset_;
    int sy = r.y - offset_;
    int ex = r.x + r.w - offset_;
    int ey = r.y + r.h - offset_;
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    if (ex > canv_w) ex = canv_w;
    if (ey > canv_h) ey = canv_h;
    if (ex <= sx || ey <= sy) {
        return;   // 完全落在四周留边区：画布无对应内容，不参与送显
    }
    // ① 在途避让（与睡眠表盘同款）
    int guard = 0;
    while (disp->PushInFlight() && guard++ < 20) {   // 20 次 × 1 tick(10ms) = 200ms
        // 已请求停止（Pause/接管）：立即放弃避让，让渲染任务尽快退出、交还皮肤（约 1.3MB PSRAM），
        // 否则会卡在避让循环里最多 200ms，拖慢退出与资源交还
        // （「渲染任务未及时退出」→ 皮肤滞留 → 数字人紧接着接管即 NO_MEM 降级）。
        if (!running_ || !foreground_) break;
        vTaskDelay(1);   // pdMS_TO_TICKS(1) 在 HZ=100 下为 0，必须显式 1 tick
    }
    // ② 逐行喂条带（RGB565，板级自行转换）——源按 design_ stride 取，目标回到面板坐标。
    //    每行前二次判空（防御深度）：多逐行 Depends on PSRAM 画布，取源前确保画布还在。
    //    ★ 防御性早退（与 T-V22g / IT-7 捕获的接管 panic 相关，但**非崩溃主因**）：Pause()/Stop()
    //      已置位后让时钟送显尽早停手，落实「屏幕单一属主」不变式。真实根因是**任务栈溢出**
    //      （QEMU 日志 `stack overflow in task qemu` + addr2line `vApplicationStackOverflowHook`），
    //      已由接管→送显路径三任务栈扩容（qemu_repl 8K→16K / qemu_disp 4K→16K / dhuman 渲染 16K→32K）
    //      + `Unload()` 的 `render_idle_` 握手消除 use-after-free 解决；本早退为无害冗余防御。
    const int dx = sx + offset_;
    for (int y = sy; y < ey; ++y) {
        if (!running_ || !foreground_) {
            return;   // 已请求停止：立即终止送显，把屏幕交还给后续接管者
        }
        if (fb_ == nullptr) {
            return;   // 中途画布已释放：立即停手，不再按已失效指针取源
        }
        disp->BlitStrip(dx, y + offset_, ex + offset_, y + 1 + offset_,
                        fb_ + static_cast<size_t>(y) * canv_w + sx);
    }
    // ③ 子矩形送显
    disp->FlushFrameRect(dx, sy + offset_, ex + offset_, ey + offset_);
}

void ClockApp::RenderTask(void* arg) {
    ClockApp* self = static_cast<ClockApp*>(arg);
    if (self != nullptr) {
        self->RenderLoop();
        self->task_ = nullptr;   // 退出前自清句柄：Pause/Start 据此判断任务确已退出
    }
    // clock_face 每轮 Pause/Resume 都会重建，不注销旧条目会累积悬垂句柄，
    // TaskMon 采样已释放 TCB 时 LoadProhibited（2026-11-05 真机复盘）。
    // clock_face 每轮 Pause/Resume 重建，经 Launch(WithCaps) 创建：走 caps 版删除
    // 门面回收栈/TCB，避免反复接管/交还累积片内泄漏（2026-11-07 复盘）。
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void ClockApp::RenderLoop() {
    if (text_ctx_ == nullptr) {
        text_ctx_ = new TextCtx{this};
    }
    const TickType_t period = pdMS_TO_TICKS(kFrameIntervalMs);
    TickType_t last = xTaskGetTickCount();
    while (running_ && foreground_) {
        if (fb_ == nullptr || base_ == nullptr) {
            vTaskDelay(period);
            continue;
        }
        MaybeFetchDaily();   // 跨零点且已校时 ⇒ 主动拉取今日主题（AC-16）
        const float t = static_cast<float>(xTaskGetTickCount() * portTICK_PERIOD_MS) / 1000.0f;

        Rect text_rect;   // 设计坐标（与画布同基准，不再是面板坐标）
        text_rect.x = layout_.time.x;
        text_rect.y = layout_.time.y;
        text_rect.w = layout_.time.w;
        // 文本区含时间 / 日期 / 星期三行
        text_rect.h = (layout_.weekday.y + layout_.weekday.h) - layout_.time.y;
        // 时钟每帧都从底层整张重画（ComposeFrame 内 CopyBackground 拷贝整屏底图），
        // 因此必须整屏送显。ComposeFrame 返回的 dirty 仅含文字与动态层矩形，若按它送显
        // 会漏掉占屏绝大部分的底图背景，使屏幕露出 Clear 的深色底色（观感近纯黑）。
        // 画布与内核都走**设计基准**（design_ × design_）：CopyBackground 会按 W*H 整块
        // memcpy，若这里传面板尺寸（466 > 360）会把 0x36000 个元素写进只有 design_² 元素的
        // 画布 —— 越界写踩坏相邻 PSRAM heap（见 PresentDirty 注释：同一个越界的另一处入口）。
        const TickType_t f0 = xTaskGetTickCount();
        ComposeFrame(fb_, base_, design_, design_, anim_, t, text_rect, text_ctx_,
                     &ClockApp::DrawTextCb);
        // 整效果图送显（入参为面板坐标，画布内容居中于 offset_ 处）
        const Rect full{offset_, offset_, design_, design_};
        PresentDirty(full);
        // 诊断（2026-11-04 排查数字人接管 NO_MEM）：QEMU 纯软件渲染下单帧耗时可能达数秒，
        // 若 >1.5s 打印，用于区分「慢帧导致 Pause 退出等待拉长」与「卡死在某帧不退出」。
        const int64_t fdt_ms = (int64_t)(xTaskGetTickCount() - f0) * 1000 / configTICK_RATE_HZ;
        if (fdt_ms > 1500) {
            ESP_LOGW(kTag, "clock 单帧耗时 %lld ms（QEMU 慢帧：Pause 退出等待可能被拉长）",
                     (long long)fdt_ms);
        }
        // 首帧提交行为锚点（与数字人对称）：用于端到端判定「钟面是否真的接管了 Booting 屏」。
        static bool clock_first_frame_reported = false;
        if (!clock_first_frame_reported) {
            clock_first_frame_reported = true;
            printf("[clock] render loop: 首帧已提交（钟面接管画面）\n");
        }
        // 分片等待到下一帧节拍（2026-11-03 随机切换复盘）：整段 vTaskDelayUntil 睡满 period
        // 才回到循环头检查退出标志，任务最坏退出延迟 = period + 一帧送显收尾，远超 Pause 的
        // 200ms join 等待 ⇒「渲染任务未及时退出，本轮保留大块资源」——时钟皮肤（约 1.3MB）
        // 滞留，数字人紧接着再接管即 NO_MEM 降级。切片 ≤20ms 让退出请求被及时感知，
        // 帧节拍（last/period 语义）保持不变。
        {
            TickType_t next = last + period;
            for (;;) {
                TickType_t now = xTaskGetTickCount();
                if (!running_ || !foreground_ || (int32_t)(now - next) >= 0) break;
                TickType_t remain = next - now;
                vTaskDelay(remain > pdMS_TO_TICKS(20) ? pdMS_TO_TICKS(20) : remain);
            }
            last = next;   // 节拍不漂移（等价 vTaskDelayUntil 的 last 推进）
        }
    }
}

}  // namespace clock
}  // namespace app
