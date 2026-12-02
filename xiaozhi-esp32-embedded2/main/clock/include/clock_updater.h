// 时钟主题更新：下载 → 校验 → 释放 → 覆盖 → 重装（20261027_rebuild-clock-theme，T-8）
//
// 纪律（plan/embedded2-api.md §1.11）：
//   · 判进去：同一时刻仅一个更新流程；
//   · 下载全程不持文件锁（避免饿死其他读者），只在触碰文件系统的瞬间加锁；
//   · 校验不过 / 超限 ⇒ 删临时文件、保持当前主题；
//   · 覆盖前先通知前台释放已装载资源，覆盖后通知重装（无需重启）。

#ifndef APP_CLOCK_CLOCK_UPDATER_H_
#define APP_CLOCK_CLOCK_UPDATER_H_

#include <atomic>
#include <functional>
#include <string>

class NetworkInterface;   // 全局命名空间（components/78__esp-ml307），前向声明即可

namespace app {
namespace clock {

// 出厂与更新的固定路径（plan/data-model.md §4）
constexpr const char* kClockThemePath = "/assets/clock/clock.bin";
constexpr const char* kClockThemeTmpPath = "/assets/clock/clock.bin.tmp";
constexpr size_t kClockThemeMaxBytes = 1024 * 1024;   // 1 MiB 上限

class ClockUpdater {
public:
    // before_replace：替换前释放已装载资源；after_replace：替换后重新装载
    using Hook = std::function<void()>;

    void SetHooks(Hook before_replace, Hook after_replace) {
        before_ = std::move(before_replace);
        after_ = std::move(after_replace);
    }

    // 下载阶段（对齐服务端 notifications/clock-download-progress 的 status 口径：
    // kDownloading=下载中，kSuccess=校验覆盖成功，kFailed=失败已保持当前主题）
    enum class DownloadPhase { kDownloading, kSuccess, kFailed };

    // 下载进度回调（可选）：phase 标明阶段；progress 为 -1 表示总量未知、
    // 0..100 为百分比；received/total 为已下载/总字节（total=0 表示未知）。
    // 由应用侧注入，用于上行 notifications/clock-download-progress——服务端据此
    // 落任务终态（MCP 受理成功 ≠ 下载成功，clock-theme）。
    using ProgressHook =
        std::function<void(DownloadPhase phase, int progress, size_t received, size_t total)>;
    void SetProgressHook(ProgressHook hook) { progress_ = std::move(hook); }

    // 网络接口由应用侧注入（板级现取，与数字人主题更新同款：不依赖全局单例）
    void SetNetworkInterface(::NetworkInterface* net_if) { net_if_ = net_if; }

    // 今日主题入口（服务侧 `/xiaozhi/clock/today`）。缺省时由项目级 OTA 基址推导
    void SetTodayEndpoint(const std::string& url) { today_endpoint_ = url; }
    const std::string& today_endpoint() const { return today_endpoint_; }

    // 设备标识（today 请求自报用；与 OTA / WS 同款 MAC）。空串则不携带该头。
    void SetDeviceId(const std::string& id) { device_id_ = id; }

    // 受理一次更新（后台执行）。已在更新中或地址为空 ⇒ 返回 false（AC-13）
    bool Update(const std::string& url);

    // 受理一次「今日主题」拉取（后台执行）：先取服务端解析出的当日主题地址，
    // 再复用 §1.11 的下载→校验→释放→覆盖→重装链路（AC-16 / AC-17）。
    // 与 Update 共用同一把判进去锁；入口未配置或已有获取在跑 ⇒ 返回 false。
    bool FetchDailyToday();

    bool busy() const { return busy_; }

private:
    static void TaskEntry(void* arg);
    void Run();
    // 日更专用：向服务端询问今日主题地址；失败保持现状（AC-17）
    bool ResolveTodayUrl();

    std::string url_;
    std::string today_endpoint_;
    std::string device_id_;   // today 请求自报的设备标识（空串则不携带）
    Hook before_;
    Hook after_;
    ProgressHook progress_;   // 下载进度回调（可选，缺省为空）
    ::NetworkInterface* net_if_ = nullptr;
    std::atomic<bool> busy_{false};
    bool daily_ = false;
};

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_UPDATER_H_
