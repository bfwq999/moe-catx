// alarm_store.cc — 设备本地闹钟副本存储实现（moecat-remind T19 / DM-7 / CHK-21）。
//
// littlefs 条目本体经统一存储门面 FileBackend（/assets 根下 /alarm/alarms.json），
// NVS 元数据经 NvsBackend（固定 namespace "nvs"）。编解码判据全部在零依赖内核
// alarm_core.h（与本仓 host 测试共用同一份代码）；本文件只做 IDF 接线。

#include "alarm_store.h"

#include <esp_log.h>

#include <unistd.h>  // unlink（原子替换的旧文件清理）

#include "storage.h"  // framework::storage::Storage（nvs / file 门面）

namespace app {
namespace alarm {

namespace {

constexpr const char* kTag = "alarm_store";

// 临时文件路径：写临时 → rename 原子替换，掉电时不留半截本体（littlefs rename 原子）。
constexpr const char* kStoreTmpPath = "/assets/alarm/alarms.json.tmp";

}  // namespace

int AlarmStore::Load() {
    count_ = 0;
    auto& file = framework::storage::Storage::file();
    bool exists = false;
    if (file.Exists(kStorePath, &exists) != ESP_OK) {
        exists = false;
    }
    if (!exists) {
        ESP_LOGI(kTag, "本地闹钟副本不存在（首次开机），空副本起步");
        return 0;
    }
    auto handle = file.Open(kStorePath, "r");
    if (!handle.valid()) {
        ESP_LOGW(kTag, "打开本地闹钟副本失败，按空副本处理");
        return -1;
    }
    char buf[2048];
    size_t read = 0;
    if (handle.Read(buf, sizeof(buf) - 1, &read) != ESP_OK) {
        ESP_LOGW(kTag, "读本地闹钟副本失败，按空副本处理");
        return -1;
    }
    buf[read] = '\0';
    const int n = DecodeJson(buf, entries_, kMaxEntries);
    if (n < 0) {
        ESP_LOGW(kTag, "本地闹钟副本形状非法（%d），按空副本处理（越契约写入或损坏）", n);
        count_ = 0;
        return -2;
    }
    count_ = n;
    // NVS 元数据读回缓存（缺键保持默认 0，DM-7 两键）。
    auto& nvs = framework::storage::Storage::nvs();
    int32_t ver = 0;
    int64_t sync_ms = 0;
    if (nvs.GetInt<int32_t>(kNvsKeyCopyVer, &ver) == ESP_OK) {
        copy_ver_ = ver;
    }
    if (nvs.GetInt<int64_t>(kNvsKeyLastSyncMs, &sync_ms) == ESP_OK) {
        last_sync_ms_ = sync_ms;
    }
    ESP_LOGI(kTag, "本地闹钟副本装载 %d 条（copy_ver=%d last_sync_ms=%lld）", count_, copy_ver_,
             (long long)last_sync_ms_);
    return 0;
}

int AlarmStore::Persist() {
    char buf[2048];
    const int written = EncodeJson(entries_, count_, buf, sizeof(buf));
    if (written < 0) {
        ESP_LOGE(kTag, "编码本地闹钟副本失败（缓冲不足）");
        return -1;
    }
    auto& file = framework::storage::Storage::file();
    {
        auto handle = file.Open(kStoreTmpPath, "w");
        if (!handle.valid()) {
            ESP_LOGE(kTag, "打开临时文件失败");
            return -2;
        }
        if (handle.Write(buf, static_cast<size_t>(written)) != ESP_OK) {
            ESP_LOGE(kTag, "写临时文件失败");
            return -3;
        }
    }
    // 原子替换（littlefs rename 保证掉电安全：要么旧本体、要么新本体）。
    if (rename(kStoreTmpPath, kStorePath) != 0) {
        ESP_LOGE(kTag, "原子替换本体失败");
        framework::storage::Storage::file().Remove(kStoreTmpPath);
        return -4;
    }
    // NVS 元数据：副本版本号 +1（DM-7；sync 全量覆盖走 MarkSync 以服务端版本为准）。
    ++copy_ver_;
    if (framework::storage::Storage::nvs().SetInt<int32_t>(kNvsKeyCopyVer, copy_ver_) != ESP_OK) {
        ESP_LOGW(kTag, "NVS copy_ver 写入失败（本体已落盘，元数据滞后可容忍）");
    }
    return 0;
}

int AlarmStore::MarkSync(int64_t server_now_epoch_ms, int32_t ver) {
    auto& nvs = framework::storage::Storage::nvs();
    if (server_now_epoch_ms > 0) {
        last_sync_ms_ = server_now_epoch_ms;
        if (nvs.SetInt<int64_t>(kNvsKeyLastSyncMs, last_sync_ms_) != ESP_OK) {
            ESP_LOGW(kTag, "NVS last_sync_ms 写入失败");
        }
    }
    if (ver > 0) {
        copy_ver_ = ver;  // sync 全量覆盖后以服务端版本为准（DM-7）
        if (nvs.SetInt<int32_t>(kNvsKeyCopyVer, copy_ver_) != ESP_OK) {
            ESP_LOGW(kTag, "NVS copy_ver 写入失败");
        }
    }
    return 0;
}

}  // namespace alarm
}  // namespace app
