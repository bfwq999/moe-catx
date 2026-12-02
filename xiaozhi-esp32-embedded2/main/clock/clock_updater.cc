// 时钟主题更新实现（20261027_rebuild-clock-theme，T-8）
//
// 下载沿用数字人主题更新的既有纪律：HTTP 全程不持文件锁、4KB 分块写盘、
// 不用状态码判成功（大响应体下会超时返回 -1），改为「读满 body + 结构校验」。

#include "clock_updater.h"

#include <stdio.h>
#include <string.h>
#include <memory>
#include <vector>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：clock_upd/clock_daily 经 Launch，kInternalFirst 原值平移）
#include "http.h"
#include "network_interface.h"
#include "storage.h"

#include "clock_container.h"
#include "clock_lifecycle.h"

namespace app {
namespace clock {

namespace {
constexpr const char* kTag = "clock_updater";
constexpr size_t kChunk = 4096;
constexpr int kTimeoutMs = 60000;
constexpr size_t kTodayRespMax = 2048;   // 今日主题响应（JSON）上限，防坏响应吃内存

// 整包校验：实际长度须等于声明长度，且从头之后所有字节的 CRC32 与声明一致。
// 逐块读取，避免把整包读进内存。
// 包上限 1MiB，一次性读入即可（避免分块 CRC 的口径分叉）
bool VerifyDownloadedFile(const char* path) {
    FILE* f = nullptr;
    {
        framework::storage::ScopedFileLock lk;
        f = fopen(path, "rb");
    }
    if (f == nullptr) {
        return false;
    }
    uint8_t head[app::clock::kHeaderSize];
    size_t got = 0;
    {
        framework::storage::ScopedFileLock lk;
        got = fread(head, 1, sizeof(head), f);
    }
    if (got != sizeof(head)) {
        framework::storage::ScopedFileLock lk;
        fclose(f);
        return false;
    }
    app::clock::Header h;
    if (!app::clock::ParseHeader(head, sizeof(head), &h)) {
        framework::storage::ScopedFileLock lk;
        fclose(f);
        return false;
    }
    long file_size = 0;
    {
        framework::storage::ScopedFileLock lk;
        fseek(f, 0, SEEK_END);
        file_size = ftell(f);
        fseek(f, static_cast<long>(app::clock::kHeaderSize), SEEK_SET);
    }
    if (file_size != static_cast<long>(h.total_size) ||
        h.total_size <= app::clock::kHeaderSize) {
        framework::storage::ScopedFileLock lk;
        fclose(f);
        return false;
    }
    const size_t body_len = h.total_size - app::clock::kHeaderSize;
    std::vector<uint8_t> body(body_len);
    size_t n = 0;
    {
        framework::storage::ScopedFileLock lk;
        n = fread(body.data(), 1, body_len, f);
    }
    {
        framework::storage::ScopedFileLock lk;
        fclose(f);
    }
    if (n != body_len) {
        return false;
    }
    return app::clock::Crc32(body.data(), body.size()) == h.total_crc32;
}
}  // namespace

bool ClockUpdater::Update(const std::string& url) {
    // 原子「判忙 + 置忙」：高频 MCP 下发可并发落到本函数，volatile bool 的
    // check-then-set 会漏放第二个流程，重复建连并切碎片内堆（2026-11-07 复盘）。
    if (url.empty() || busy_.exchange(true, std::memory_order_acq_rel)) {
        ESP_LOGW(kTag, "更新未受理：%s", url.empty() ? "地址为空" : "已有更新在跑");
        return false;   // AC-13：不叠加第二个下载流程
    }
    url_ = url;
    daily_ = false;
    // 后台任务：不阻塞刷新与动画
    static constexpr int kStack = 4096;
    // clock_upd 经统一门面 Launch（kInternalFirst），原值平移（kStack/优先级2/绑核1，F-9）
    framework::task::TaskSpec clock_upd_spec{"clock_upd", kStack, 2, 1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(clock_upd_spec, &ClockUpdater::TaskEntry, this, nullptr)) {
        // 忙标记已置位但没有任务去复位：必须在此回滚，否则后续所有更新被永久忙拒。
        busy_.store(false, std::memory_order_release);
        return false;
    }
    return true;
}

bool ClockUpdater::FetchDailyToday() {
    // 与 Update 共用同一把原子「判进去」闸门（DEC-17）：同一时刻只允许一个获取流程
    if (today_endpoint_.empty() || busy_.exchange(true, std::memory_order_acq_rel)) {
        ESP_LOGW(kTag, "日更未受理：%s",
                 today_endpoint_.empty() ? "今日主题入口未配置" : "已有获取在跑");
        return false;
    }
    daily_ = true;
    static constexpr int kStack = 4096;
    // clock_daily 经统一门面 Launch（kInternalFirst），原值平移（kStack/优先级2/绑核1，F-9）
    framework::task::TaskSpec clock_daily_spec{"clock_daily", kStack, 2, 1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(clock_daily_spec, &ClockUpdater::TaskEntry, this, nullptr)) {
        busy_.store(false, std::memory_order_release);
        return false;
    }
    return true;
}

bool ClockUpdater::ResolveTodayUrl() {
    if (net_if_ == nullptr) {
        ESP_LOGW(kTag, "网络接口不可用，今日主题拉取失败（保持当前主题）");
        return false;
    }
    auto http = net_if_->CreateHttp();
    if (http == nullptr) {
        ESP_LOGW(kTag, "HTTP 客户端创建失败，今日主题拉取失败（保持当前主题）");
        return false;
    }
    http->SetTimeout(kTimeoutMs);
    // 与 OTA 取址 / 主题下载同口径：启用 keep-alive，避免服务端 Connection:close
    // 收尾竞态导致响应在 FIN 时段丢失（表现为读超时）。
    http->SetKeepAlive(true);
    // 白名单端点：设备侧自报 Device-Id 供服务端解析绑定用户；token 为空时
    // AuthHttp 不注入任何头，故此处显式设置（只作用于 today，不放大其它端点权限）。
    if (!device_id_.empty()) {
        http->SetHeader("Device-Id", device_id_);
    }
    if (!http->Open("GET", today_endpoint_)) {
        ESP_LOGW(kTag, "今日主题地址不可达：%s（保持当前主题）", today_endpoint_.c_str());
        return false;
    }
    std::string body;
    body.reserve(256);
    while (body.size() < kTodayRespMax) {
        char buf[256];
        auto rd = http->Read(buf, sizeof(buf));
        if (!rd.has_value()) {
            ESP_LOGW(kTag, "今日主题响应读取中断（保持当前主题）");
            return false;
        }
        const int n = static_cast<int>(*rd);
        if (n <= 0) {
            break;   // 0 = 正常 EOF
        }
        body.append(buf, static_cast<size_t>(n));
    }
    char url[512] = {0};
    if (!ParseTodayUrl(body.c_str(), url, sizeof(url))) {
        // 服务端返回错误码（未绑定包 / 包内无可用主题）或无 url 字段
        ESP_LOGW(kTag, "服务端未给出今日主题（保持当前主题，仅记一次失败）");
        // 诊断埋点：打印截断响应体，定位服务端实际返回了什么；只取前 256 字节，
        // 防止长响应刷屏冲掉关键日志，也不把 body 额外落盘。
        const int show_len = body.size() > 256 ? 256 : static_cast<int>(body.size());
        ESP_LOGW(kTag, "今日主题响应 len=%u body=%.*s",
                 static_cast<unsigned>(body.size()), show_len, body.c_str());
        return false;
    }
    url_.assign(url);
    return true;
}

void ClockUpdater::TaskEntry(void* arg) {
    ClockUpdater* self = static_cast<ClockUpdater*>(arg);
    if (self != nullptr) {
        self->Run();
    }
    // clock_upd / clock_daily 经 Launch(xTaskCreatePinnedToCoreWithCaps) 创建，
    // 必须走 caps 版删除门面：先注销总账再 vTaskDeleteWithCaps 回收栈/TCB。
    // 裸自删会让每次主题更新泄漏 4KB 片内栈 + TCB，高频下发下
    // 直接把片内 DRAM 吃光（2026-11-07 moe 180 次并发压测 free=6891B 根因）。
    framework::task::DeleteWithCaps(xTaskGetCurrentTaskHandle());
}

void ClockUpdater::Run() {
    bool ok = false;
    size_t total = 0;   // 下载累计字节数（需在 do 块外声明，供 do 块外的进度上报使用）
    do {
        std::unique_ptr<Http> http;
        if (net_if_ == nullptr) {
            ESP_LOGW(kTag, "网络接口不可用");
            break;
        }
        // 日更：先向服务端问今日该用哪个主题（判定权在服务端），失败即保持现状
        if (daily_ && !ResolveTodayUrl()) {
            break;
        }
        http = net_if_->CreateHttp();
        if (http == nullptr) {
            ESP_LOGW(kTag, "HTTP 客户端创建失败");
            break;
        }
        http->SetTimeout(kTimeoutMs);
        // 同上：启用 keep-alive，避免大响应体在 Connection:close 收尾竞态中丢失。
        http->SetKeepAlive(true);
        if (!http->Open("GET", url_)) {
            ESP_LOGW(kTag, "下载失败（地址不可达）");
            break;
        }
        if (progress_) {
            progress_(DownloadPhase::kDownloading, 0, 0, 0);   // 开始下载：0%
        }

        FILE* f = nullptr;
        {
            framework::storage::ScopedFileLock lk;
            f = fopen(kClockThemeTmpPath, "wb");
        }
        if (f == nullptr) {
            ESP_LOGW(kTag, "临时文件无法创建");
            break;
        }
        std::vector<uint8_t> chunk(kChunk);
        total = 0;   // 已在 Run() 作用域声明
        bool overflow = false;
        while (true) {
            auto rd = http->Read(reinterpret_cast<char*>(chunk.data()), chunk.size());
            if (!rd.has_value()) {
                ESP_LOGW(kTag, "读取中断：%s", rd.error().ToString().c_str());
                break;
            }
            const int n = static_cast<int>(*rd);
            if (n <= 0) {
                break;   // 0 = 正常 EOF
            }
            if (total + static_cast<size_t>(n) > kClockThemeMaxBytes) {
                ESP_LOGW(kTag, "超出尺寸上限，拒收");
                overflow = true;
                break;
            }
            {
                framework::storage::ScopedFileLock lk;
                if (fwrite(chunk.data(), 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
                    overflow = true;
                    break;
                }
            }
            total += static_cast<size_t>(n);
            if (progress_) {
                progress_(DownloadPhase::kDownloading, -1, total, 0);   // 下载中：总量未知
            }
        }
        {
            framework::storage::ScopedFileLock lk;
            fclose(f);
        }
        if (overflow) {
            framework::storage::ScopedFileLock lk;
            remove(kClockThemeTmpPath);
            break;
        }
        if (total < 64) {
            ESP_LOGW(kTag, "包体过小，拒收");
            framework::storage::ScopedFileLock lk;
            remove(kClockThemeTmpPath);
            break;
        }

        // 整包校验：头 + 声明长度 + 整包 CRC（AC-12）
        if (!VerifyDownloadedFile(kClockThemeTmpPath)) {
            ESP_LOGW(kTag, "整包校验失败，保持当前主题");
            framework::storage::ScopedFileLock lk;
            remove(kClockThemeTmpPath);
            break;
        }

        if (before_) {
            before_();   // 释放已装载资源（含画布与解码底图）
        }
        {
            framework::storage::ScopedFileLock lk;
            remove(kClockThemePath);
            if (rename(kClockThemeTmpPath, kClockThemePath) != 0) {
                ESP_LOGW(kTag, "覆盖失败，保持当前主题");
            } else {
                ok = true;
            }
        }
        if (after_) {
            after_();   // 重新装载并呈现（不重启）
        }
    } while (false);

    if (!ok) {
        ESP_LOGW(kTag, "主题更新未完成，当前主题保持不变");
        if (progress_) {
            progress_(DownloadPhase::kFailed, -1, total, 0);   // 终态：失败（服务端落 failed）
        }
    } else {
        ESP_LOGI(kTag, "主题更新完成并已生效");
        if (progress_) {
            progress_(DownloadPhase::kSuccess, 100, total, total);   // 终态：成功
        }
    }
    busy_.store(false, std::memory_order_release);
}

}  // namespace clock
}  // namespace app
