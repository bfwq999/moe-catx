// 设备时区设置 IDF 侧实现（clock-theme 20261114_device-timezone，T57 / embedded2-api.md §1.13）。
//
// 纯逻辑（动作判定 / TZ 串构造 / 帧字段提取）在 clock_timezone.h（header-only，host 可测）；
// 本文件承载 IDF 依赖部分：setenv/tzset 应用 + 统一存储门面 NVS 读写。
// 失败语义（AC-30/AC-33）：
//   · 越界/非法 offset ⇒ 忽略并维持既有 TZ、不写 NVS，返回 false；
//   · NVS 写失败 ⇒ 本次 TZ 仍内存生效并告警一次（下次重启回退默认），返回 true。
// 钟面重渲：RenderLoop 逐帧 localtime_r 分解（clock_app.cc DrawTextOverlay），
// TZ 变更自下一帧自然生效——无需显式重渲触发（kFrameIntervalMs 内即现）。

#include "clock_timezone.h"

#include <cstdlib>
#include <time.h>      // setenv/tzset（newlib，POSIX TZ 环境变量）

#include "esp_log.h"

#include "storage.h"   // framework::storage::Storage（NVS 门面）

namespace app {
namespace clock {

namespace {
constexpr const char* kTag = "clock_timezone";
}  // namespace

bool ClockTimezoneApply(int offset) {
    // ① 校验范围：越界/非法 ⇒ 忽略并维持既有 TZ（不崩溃、不写 NVS，AC-33）
    if (!ClockTimezoneOffsetIsValid(offset)) {
        ESP_LOGW(kTag, "timezone_offset 越界/非法: %d（忽略并维持既有 TZ）", offset);
        return false;
    }
    // ② 构造 newlib TZ 串（+480 ⇒ "UTC-8"、-300 ⇒ "UTC+5"，POSIX 取反语义）
    char tz[16] = {0};
    if (!ClockTimezoneBuildTzString(offset, tz, sizeof(tz))) {
        ESP_LOGW(kTag, "TZ 串构造失败: %d（忽略并维持既有 TZ）", offset);
        return false;
    }
    // ③ setenv + tzset 应用（进程级，SNTP 校时/闹钟校正后的 localtime_r 分解全部跟随）
    setenv("TZ", tz, 1);
    tzset();
    // ④ NVS 持久化（int32，与启动读取同键；失败不回滚本次内存生效）
    const esp_err_t e =
        framework::storage::Storage::nvs().SetInt<int32_t>(kNvsTimezoneKey, offset);
    if (e != ESP_OK) {
        ESP_LOGW(kTag, "timezone_offset 写入 NVS 失败: %s（本次 TZ 已内存生效，重启回退默认）",
                 esp_err_to_name(e));
    }
    ESP_LOGI(kTag, "时区已应用: offset=%d TZ=%s", offset, tz);
    return true;
}

int ClockTimezoneLoadFromNvs() {
    auto& nvs = framework::storage::Storage::nvs();
    int32_t stored = 0;
    int offset = kTimezoneOffsetDefault;
    if (nvs.GetInt<int32_t>(kNvsTimezoneKey, &stored) == ESP_OK &&
        ClockTimezoneOffsetIsValid(stored)) {
        offset = static_cast<int>(stored);
    } else {
        ESP_LOGI(kTag, "NVS 无有效 timezone_offset，应用出厂默认 %d", kTimezoneOffsetDefault);
    }
    char tz[16] = {0};
    if (ClockTimezoneBuildTzString(offset, tz, sizeof(tz))) {
        setenv("TZ", tz, 1);
        tzset();
        ESP_LOGI(kTag, "启动装载时区: offset=%d TZ=%s", offset, tz);
    } else {
        ESP_LOGW(kTag, "启动装载 TZ 构造失败: %d（维持 newlib 缺省 UTC）", offset);
    }
    return offset;
}

}  // namespace clock
}  // namespace app
