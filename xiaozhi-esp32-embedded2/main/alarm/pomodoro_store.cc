// pomodoro_store.cc — 设备端番茄钟配置存储实现（moecat-remind 第 5 轮 / DM-7.2 / DEC-12c）。
//
// littlefs 配置本体经统一存储门面 FileBackend（/assets 根下 /pomodoro/config.json），
// NVS 元数据经 NvsBackend。编解码判据在零依赖内核 pomodoro_core.h（与 host 测试共用
// 同一份代码）；本文件只做 IDF 接线（同构薄壳）。

#include "pomodoro_store.h"

#include <esp_log.h>

#include <unistd.h>

#include "storage.h"  // framework::storage::Storage（nvs / file 门面）

namespace app {
namespace pomodoro {

namespace {

constexpr const char* kTag = "pomodoro_store";

// 临时文件路径：写临时 → rename 原子替换（littlefs rename 原子，掉电安全）。
constexpr const char* kStoreTmpPath = "/assets/pomodoro/config.json.tmp";

}  // namespace

int PomodoroStore::Load() {
    config_ = Config{};  // 缺省 25/5/4（DM-6；缺文件/损坏均按缺省起步）
    auto& file = framework::storage::Storage::file();
    bool exists = false;
    if (file.Exists(kStorePath, &exists) != ESP_OK) {
        exists = false;
    }
    if (!exists) {
        ESP_LOGI(kTag, "本地番茄钟配置不存在（首次开机），缺省 25/5/4 起步");
        return 0;
    }
    auto handle = file.Open(kStorePath, "r");
    if (!handle.valid()) {
        ESP_LOGW(kTag, "打开本地番茄钟配置失败，按缺省配置处理");
        return -1;
    }
    char buf[256];
    size_t read = 0;
    if (handle.Read(buf, sizeof(buf) - 1, &read) != ESP_OK) {
        ESP_LOGW(kTag, "读本地番茄钟配置失败，按缺省配置处理");
        return -1;
    }
    buf[read] = '\0';
    Config c{};
    const int r = DecodeJson(buf, &c);
    if (r != 0) {
        ESP_LOGW(kTag, "本地番茄钟配置形状非法（%d），按缺省配置处理（越契约写入或损坏）", r);
        return -2;
    }
    config_ = c;
    // NVS 元数据读回缓存（缺键保持默认 0，DM-7.2 一键）。
    int64_t sync_ms = 0;
    if (framework::storage::Storage::nvs().GetInt<int64_t>(kNvsKeyLastSyncMs, &sync_ms) == ESP_OK) {
        last_sync_ms_ = sync_ms;
    }
    ESP_LOGI(kTag, "本地番茄钟配置装载 %d/%d/%d（last_sync_ms=%lld）", config_.focus_minutes,
             config_.rest_minutes, config_.rounds, (long long)last_sync_ms_);
    return 0;
}

int PomodoroStore::Persist() {
    char buf[256];
    const int written = EncodeJson(config_, buf, sizeof(buf));
    if (written < 0) {
        ESP_LOGE(kTag, "编码本地番茄钟配置失败（缓冲不足）");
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
    // 原子替换（littlefs rename 保证掉电安全）。
    if (rename(kStoreTmpPath, kStorePath) != 0) {
        ESP_LOGE(kTag, "原子替换本体失败");
        framework::storage::Storage::file().Remove(kStoreTmpPath);
        return -4;
    }
    return 0;
}

int PomodoroStore::MarkSync(int64_t server_now_epoch_ms) {
    if (server_now_epoch_ms <= 0) {
        return 0;
    }
    last_sync_ms_ = server_now_epoch_ms;
    if (framework::storage::Storage::nvs().SetInt<int64_t>(kNvsKeyLastSyncMs, last_sync_ms_) !=
        ESP_OK) {
        ESP_LOGW(kTag, "NVS last_sync_ms 写入失败");
    }
    return 0;
}

}  // namespace pomodoro
}  // namespace app
