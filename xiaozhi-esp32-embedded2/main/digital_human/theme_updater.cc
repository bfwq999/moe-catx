// theme_updater.cc — 数字人主题包动态更新器（V15，specs/digital-human REQ-15，design §15.4）。
//
// 管线（状态机 idle→downloading→verifying→committing→done，任一步 fail→failed）：
//   1) EnsureDir(standby)：逐级 mkdir（忽略 EEXIST），保证备份槽目录存在；
//   2) 下载：板级 NetworkInterface → CreateHttp → Open("GET") → status==200 →
//      分块 Read(4KB) 流式写 <standby>/emote.bin.tmp，累计字节 vs GetBodyLength 比对；
//   3) 校验：tmp 读入 PSRAM 缓冲 → theme_verify()（只校验不加载）→ 释放；
//   4) 提交：remove 旧 standby 包 → rename(tmp→正式名，原子替换) → NVS 翻槽持久化。
// 失败任一步：fclose/http Close/remove tmp，活动槽文件与 NVS 槽值均不动（REQ-15.2）。
// 生效方式：下次启动由 digital_human.cc 的槽位加载读取新活动槽（REQ-15.3，不热切换）。

#include "theme_updater.h"
#include "shared_download.h"  // app::SharedDownloadService（合并后的共享下载 worker）

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <sys/stat.h>

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <network_interface.h>   // ::NetworkInterface（板级网络接口）
#include <http.h>                // esp-ml307 Http（分块 Read；与 OTA 取址同款客户端）

extern "C" {
#include "theme_loader.h"        // theme_verify（只校验不加载）
#include "theme_slot.h"          // 双槽纯逻辑：standby/路径/NVS key/状态机
}

#include "device_report_policy.h"  // ThemeIdFromUrl / ThemeProgressThrottle（AC-93 纯逻辑单点）
#include "storage.h"             // framework::storage::Storage（NVS 活动槽）
#include "file_backend.h"        // ScopedFileLock：littlefs 全局文件互斥（2026-10-25）
#include "device/network.h"      // framework::NetworkDevice::GetNetworkInterface

namespace app {
namespace {

constexpr const char* kTag = "theme";

// 下载在共享 worker（app::SharedDownloadService，统一 20KB 片内栈，prio 5）执行，
// 优先级高于数字人渲染任务（prio 3），避免渲染自旋时下载被饿死（QEMU 实测复盘）。
constexpr size_t kChunk = 4096;              // 下载分块（分块写盘，避免整包驻留）
constexpr size_t kMaxBody = 8u << 20;        // 主题包体积硬上限（防异常 Content-Length 撑爆磁盘）

// 板级网络接口（调用方注入的实现在 board_<x>；更新器经此创建 HTTP）。
::NetworkInterface* g_net_if = nullptr;

// 运行期**不做 mkdir**：双槽目录由出厂 assets 镜像预置（main/assets/xiaozhi/0|1/，
// 备份槽带 KEEP.md 占位以保证目录被打包进 littlefs）。
// 原因（design §15.7 风险项，2026-10-15 QEMU 实测）：本工程 littlefs VFS 挂载下，
// 任何 mkdir（含挂载点之下的目录）都会走 vfs_littlefs_mkdir → lfs_mkdir →
// littlefs_esp_part_read → esp_partition_read(efs->partition==NULL) 触发 assert 崩溃。
// 而 fopen/fread/fwrite/rename 等读写路径正常——故更新器只用读写/重命名，不建目录。

}  // namespace

ThemeUpdater::~ThemeUpdater() {
    // 析构即认为无在途任务（设备生命周期内单例常驻；防御性置位）。
    running_.store(false, std::memory_order_release);
}

void ThemeUpdater::SetNetworkInterface(::NetworkInterface* net_if) {
    g_net_if = net_if;  // 板级网络接口（CreateHttp 用；与 OTA 取址同款客户端）
}

bool ThemeUpdater::Update(const char* url, bool reload) {
    if (url == nullptr || url[0] == '\0') {
        ESP_LOGE(kTag, "update failed: empty url");
        return false;
    }
    // 原子「判忙 + 置忙」：MCP 下发可能从多个任务上下文并发进入，普通 bool 的
    // check-then-set 会漏放第二个请求、覆盖 url_ 并重复建连（白吃一块 16KB 片内
    // 接收栈，2026-11-07 moe 高频压测复盘）。
    if (running_.exchange(true, std::memory_order_acq_rel)) {
        ESP_LOGW(kTag, "update failed: already in progress");
        return false;
    }
    (void)snprintf(url_, sizeof(url_), "%s", url);
    reload_ = reload;
    // 投递到共享下载 worker（合并后的单一 20KB 片内栈，不再自建开机预创建任务）。
    if (SharedDownloadService::Instance().Submit(&JobThunk, this) != ESP_OK) {
        ESP_LOGE(kTag, "update failed: 共享下载 worker 投递失败");
        running_.store(false, std::memory_order_release);
        return false;
    }
    return true;
}

void ThemeUpdater::JobThunk(void* arg) {
    static_cast<ThemeUpdater*>(arg)->RunOnce();
}

void ThemeUpdater::RunOnce() {
    // 状态机纯逻辑迁移由 host 单测覆盖（AC-26），此处仅按序推进留痕。
    [[maybe_unused]] DhUpdateState st = DH_UPD_IDLE;
    // HTTP 客户端句柄须**先于** fail lambda 声明：fail 内先释放连接（本任务常驻，
    // 不删任务，故析构本可自然执行；显式 reset 只为提前断连、快速回收）。
    // V16（design §16.10 偏差 1 修订）：下载走 esp-ml307 HttpClient（与 OTA 取址同款、
    // 实测 ReadAll 路径可靠）；**不调用 GetStatusCode 判定 200**——该函数等响应头事件
    // 在大响应体下超时返回 -1（实测 100% 复现）——改为"读完整 body + theme_verify 内容
    // 校验"：HTTP 错误页（404 HTML 等）过不了 DHPK 结构校验，语义比状态码更强。
    std::unique_ptr<Http> http;
    // AC-93：本轮更新的 theme_id（URL basename 剥 .bin；无 .bin 结尾 → 空串，零上报）与
    // 节流器（每轮重置）。上报仅观测出口：sink 未注入/发送失败均不影响更新闭环。
    char theme_id[96] = {0};
    (void)ThemeIdFromUrl(url_, theme_id, sizeof(theme_id));
    ThemeProgressThrottle throttle;
    const auto report = [&](int percent, bool failed) {
        if (progress_sink_ == nullptr || theme_id[0] == '\0') return;
        progress_sink_(theme_id, percent, failed);
    };
    const auto fail = [&](const char* why) {
        http.reset();  // 先关连接再返回（常驻任务，让栈正常展开跑析构）
        ESP_LOGE(kTag, "update failed: %s", why);
        report(0, true);  // 失败终态载荷（server 侧清空进度；未登记/未应用主题被忽略）
        running_.store(false, std::memory_order_release);
    };

    // ── 槽位决策：读 NVS 活动槽 → 备份槽为写入目标（REQ-15.1 只写备份槽）──
    int32_t slot = DH_SLOT_A;
    auto& nvs = framework::storage::Storage::nvs();
    if (nvs.GetInt<int32_t>(DH_SLOT_NVS_KEY, &slot) != ESP_OK) slot = DH_SLOT_A;
    slot = dh_slot_normalize(slot);
    const int standby = dh_slot_standby(slot);
    char dir[128] = {0}, dst[160] = {0}, tmp[200] = {0};  // tmp = dst + ".tmp"（容量 ≥ dst+4）
    (void)snprintf(dir, sizeof(dir), "%s/%d", XIAOZHI_DIR, standby);
    (void)snprintf(dst, sizeof(dst), "%s/%d/%s", XIAOZHI_DIR, standby, XIAOZHI_FILE);
    (void)snprintf(tmp, sizeof(tmp), "%s.tmp", dst);
    ESP_LOGI(kTag, "update start url=%s standby=%d", url_, standby);
    st = dh_update_next_state(st, DH_UPD_EV_START);

    // ── 1) downloading：流式读 body → 写备份槽临时文件 ──
    // 网络接口现取（板级 GetNetwork()->GetNetworkInterface()；OTA 同源路径）。
    if (g_net_if != nullptr) http = g_net_if->CreateHttp();
    if (http == nullptr) { fail("create http"); return; }
    http->SetTimeout(60000);
    // 与 OTA 取址（main/ota/ota_service.cc）同口径：启用 keep-alive，避免服务端在
    // Connection:close 收尾时与响应体下发竞态导致响应丢失（表现为读超时）。
    http->SetKeepAlive(true);
    // Open 返回 bool：false 表示建连/请求失败（与 ota_service.cc 同源接口）。
    if (!http->Open("GET", url_)) { fail("http open"); return; }

    ESP_LOGI(kTag, "update downloading to %s", tmp);
    // littlefs 单实例无内置锁（storage_file_lock.h）：下载**长流程不持锁**（避免饿死
    // 其他读者），仅把每个触碰 lfs 的 stdio 调用（fopen / fwrite / fclose /
    // remove / rename）各自包进临界区。2026-10-25「睡眠播放 → LoadProhibited 重启」
    // 复盘：写者（本任务）与 SleepDial::ReadAsset 并发撕裂 lfs mlist 即现场形态。
    const auto rm_tmp = [&tmp] {
        framework::storage::ScopedFileLock lk;
        remove(tmp);
    };
    FILE* f = nullptr;
    {
        framework::storage::ScopedFileLock lk;
        f = fopen(tmp, "wb");
    }
    if (f == nullptr) { fail("open tmp file"); return; }
    size_t total = 0;
    std::string chunk(kChunk, '\0');
    for (;;) {
        // Read 返回 NetworkResult<int>（std::expected<int, NetworkError>）：
        // 无值=错误（超时/断连），有值时 int 为本次读取字节数，
        // 0=正常 EOF、>0=本次读取字节数。
        auto rd = http->Read(chunk.data(), chunk.size());
        if (!rd.has_value()) {
            ESP_LOGE(kTag, "http read error: %s", rd.error().ToString().c_str());
            fail("http read");
            framework::storage::ScopedFileLock lk;
            fclose(f);
            remove(tmp);
            return;
        }
        const int n = rd.value();
        if (n <= 0) break;  // 0 = 正常 EOF
        size_t wrote = 0;
        {
            framework::storage::ScopedFileLock lk;
            wrote = fwrite(chunk.data(), 1, (size_t)n, f);
        }
        if (wrote != (size_t)n) {
            fail("write tmp file");
            framework::storage::ScopedFileLock lk;
            fclose(f);
            remove(tmp);
            return;
        }
        total += (size_t)n;
        if (total > kMaxBody) {
            fail("body too large");
            framework::storage::ScopedFileLock lk;
            fclose(f);
            remove(tmp);
            return;
        }
        // AC-93 进度上报：body 长度已知时按百分比节流（10% 步进或 ≥1s 先到者为准）；
        // 长度未知（chunked）时退化为只在终态上报，不臆造百分比。
        const size_t body_len = http->GetBodyLength();
        if (body_len > 0) {
            int percent = (int)((total * 100) / body_len);
            if (percent > 100) percent = 100;
            if (throttle.Allow(percent, (uint64_t)(esp_timer_get_time() / 1000))) {
                report(percent, false);
            }
        }
    }
    int closed = -1;
    {
        framework::storage::ScopedFileLock lk;
        closed = fclose(f);
    }
    if (closed != 0) { rm_tmp(); fail("close tmp file"); return; }
    if (total < 32) { rm_tmp(); fail("body too small (not a dhpack)"); return; }
    ESP_LOGI(kTag, "update downloaded %u bytes", (unsigned)total);
    report(100, false);  // 下载成功终态（AC-93：progress=100，server 侧清空进度）
    st = dh_update_next_state(st, DH_UPD_EV_DOWNLOADED);

    // ── 2) verifying：整包读入 PSRAM 校验（只校验不加载，失败不碰当前主题）──
    uint8_t* buf = static_cast<uint8_t*>(
        heap_caps_malloc(total, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf == nullptr) buf = static_cast<uint8_t*>(heap_caps_malloc(total, MALLOC_CAP_8BIT));
    if (buf == nullptr) { rm_tmp(); fail("no mem for verify"); return; }
    FILE* rf = nullptr;
    size_t got = 0;
    {
        framework::storage::ScopedFileLock lk;
        rf = fopen(tmp, "rb");
        if (rf != nullptr) {
            got = fread(buf, 1, total, rf);
            fclose(rf);
        }
    }
    if (rf == nullptr) { free(buf); rm_tmp(); fail("reopen tmp"); return; }
    const bool ok = (got == total) && theme_verify(buf, total);
    free(buf);
    if (!ok) { rm_tmp(); fail("verify failed"); return; }
    ESP_LOGI(kTag, "update verify ok");
    st = dh_update_next_state(st, DH_UPD_EV_VERIFIED);

    // ── 3) committing：删旧 standby 包 → 原子替换 → 翻 NVS 槽 ──
    bool renamed = false;
    {
        framework::storage::ScopedFileLock lk;
        remove(dst);  // 备份槽本就是待覆写对象（旧包先删，保证容量）
        renamed = (rename(tmp, dst) == 0);
    }
    if (!renamed) { rm_tmp(); fail("rename tmp->dst"); return; }
    if (nvs.SetInt<int32_t>(DH_SLOT_NVS_KEY, standby) != ESP_OK) {
        // NVS 翻槽失败：文件已在 standby，但活动槽指针未翻——下启动仍读旧活动槽（安全，
        // 新包只是闲置）。按失败口径处理（活动槽未被破坏）。
        fail("persist slot flip (file staged, slot unchanged)");
        return;
    }
    st = dh_update_next_state(st, DH_UPD_EV_COMMITTED);
    ESP_LOGI(kTag, "update committed slot=%d", standby);
    // V16（REQ-15.3/REQ-17）：翻槽成功后按需触发热替换（由装配侧绑定 ReloadTheme）。
    // 顺序：先清 running_（放行后续 update），再同步执行回调——ReloadTheme 自保序
    // （停渲染→换主题→恢复），与本任务无共享可变状态。
    const bool do_reload = reload_ && (on_committed_ != nullptr);
    running_.store(false, std::memory_order_release);
    if (do_reload) {
        ESP_LOGI(kTag, "update committed, trigger hot reload");
        on_committed_();
    }
}

}  // namespace app
