/* interaction_memory.cc — 交互记忆存储读写（F-12 / embedded2-api §1.23）。
 *
 * 纯逻辑（片段构造 / 写入口径 / 键长断言）在 interaction_memory.h（inline、host 可测）；
 * 本文件只承载走统一存储门面的读写实现（设备端，ESP 依赖不进 host 测试）。
 */

#include "interaction_memory.h"

#include <cstring>

#include "esp_log.h"
#include "esp_err.h"
#include "storage.h"  // framework::storage::Storage（REQ-38 统一门面）

namespace app::xiaozhi::interaction_memory {
namespace {

const char* const kTag = "interact_mem";

}  // namespace

Snapshot Load() {
    Snapshot snap;
    auto& nvs = framework::storage::Storage::nvs();
    int64_t act = 0;
    if (nvs.GetInt<int64_t>(kKeyLastAct, &act) == ESP_OK) {
        // 键存在：仅当值本身过了可校准门槛才视为有效旧值（防历史坏时间戳被上报，AC-61）。
        snap.has_act = IsReportableValue(act);
        snap.last_act = act;
    }
    char mood_buf[64] = {0};
    size_t mood_len = sizeof(mood_buf);
    if (nvs.GetStr(kKeyLastMood, mood_buf, &mood_len) == ESP_OK && mood_len > 0) {
        snap.last_mood.assign(mood_buf, mood_len);
    }
    return snap;
}

void RecordSuccess(int64_t now_sec) {
    const esp_err_t e = framework::storage::Storage::nvs().SetInt<int64_t>(kKeyLastAct, now_sec);
    if (e != ESP_OK) {
        // 存储读写失败仅跳过本次记忆更新，不得中断唤醒与既有报文发送（§1.23 失败语义）。
        ESP_LOGW(kTag, "last_act 写入失败: %s（跳过本次记忆更新）", esp_err_to_name(e));
    }
}

void RecordMood(const std::string& mood) {
    const esp_err_t e = framework::storage::Storage::nvs().SetStr(kKeyLastMood, mood.c_str());
    if (e != ESP_OK) {
        ESP_LOGW(kTag, "last_mood 写入失败: %s（跳过本次心情留档）", esp_err_to_name(e));
    }
}

}  // namespace app::xiaozhi::interaction_memory
