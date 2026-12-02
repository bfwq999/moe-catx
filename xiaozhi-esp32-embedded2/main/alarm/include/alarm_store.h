// alarm_store.h — 设备本地闹钟副本存储（moecat-remind T19 / DM-7 / CHK-21）。
//
// 存储载体（CHK-21 裁定）：条目本体 = littlefs `/alarm/alarms.json`（统一存储门面
// FileBackend，路径相对 /assets 根，掉电安全）；同步元数据 = NVS 两键
//（`alarm.copy_ver` 副本版本号 / `alarm.last_sync_ms` 最后一次全量同步的 server_now_epoch_ms）。
//
// 编解码判据在零依赖内核 alarm_core.h（EncodeJson/DecodeJson，host 可测）；本类只做
// IDF 存储门面接线（littlefs 读写 + NVS 元数据），是薄壳。

#ifndef APP_ALARM_ALARM_STORE_H_
#define APP_ALARM_ALARM_STORE_H_

#include <cstdint>

#include "alarm_core.h"  // app::alarm::Entry / kMaxEntries

namespace app {
namespace alarm {

// NVS 同步元数据键（DM-7 固定两键；语义按 DM-7 原文，键名 `alarm.last_sync_ms` 因 NVS
// 平台硬限 **键长 ≤15 字符**（nvs_set 对超长键回 ESP_ERR_NVS_INVALID_ARG，QEMU 实测）
// 收窄为 `alarm.sync_ms`——前缀归属与「最后全量同步时间」语义不变，属平台约束下的
// 最小实现偏差，已记录于任务回报）。
constexpr const char* kNvsKeyCopyVer = "alarm.copy_ver";
constexpr const char* kNvsKeyLastSyncMs = "alarm.sync_ms";

// 本体文件路径（FileBackend 直接走 VFS，须带挂载点 /assets；design §3.1 口径
// /alarm/alarms.json——/alarm/ 目录由出厂 assets 镜像预置（main/assets/alarm/，
// 含占位文件），运行期禁 mkdir（littlefs VFS mkdir 触发 esp_partition_read assert，
// 见 theme_updater.cc 同款纪律））。
constexpr const char* kStorePath = "/assets/alarm/alarms.json";

// 本地副本存储：内存态条目数组 + littlefs 持久化 + NVS 元数据。
class AlarmStore {
public:
    AlarmStore() = default;
    ~AlarmStore() = default;

    AlarmStore(const AlarmStore&) = delete;
    AlarmStore& operator=(const AlarmStore&) = delete;

    // 启动装载：读 littlefs 本体（缺文件视为空副本，首次开机常态）；
    // 文件损坏 / 形状非法时降级为空副本并告警（不阻断启动，DM-7 掉电安全由
    // littlefs 日志结构保证，形状非法只可能来自越契约写入）。
    // 返回 0 成功（含空副本）；负值为读文件 / 解码失败（副本已按空处理）。
    int Load();

    // 落盘：编码内存副本 → 写 littlefs 本体 → NVS copy_ver +1。任一步失败返回负值，
    // 内存副本不受影响（调用方据此决定是否回错误，AC-35「非法参数不改副本」之外的
    // 存储故障按「工具失败」口径回错误、副本回滚到落盘前）。
    int Persist();

    // 记录全量同步元数据（AC-36 / DM-7）：NVS copy_ver 置 ver、last_sync_ms 置 ms。
    // sync 全量覆盖后以服务端版本为准（ver 为 0 时仅记 last_sync_ms）。
    int MarkSync(int64_t server_now_epoch_ms, int32_t ver);

    // 读 NVS 元数据（缺键返回默认值 0；DM-7 两键）。
    int32_t copy_ver() const { return copy_ver_; }
    int64_t last_sync_ms() const { return last_sync_ms_; }

    // 内存副本（工具编排直接操作，Persist 由编排层显式调用）。
    Entry* entries() { return entries_; }
    const Entry* entries() const { return entries_; }  // 只读访问（test-only getter 链路）
    int count() const { return count_; }
    void set_count(int n) { count_ = n; }
    int* count_ref() { return &count_; }  // 内核增删改判据的就地条数入口

private:
    Entry entries_[kMaxEntries];
    int count_ = 0;
    int32_t copy_ver_ = 0;      // NVS `alarm.copy_ver` 缓存（每次工具落盘 +1）
    int64_t last_sync_ms_ = 0;  // NVS `alarm.last_sync_ms` 缓存
};

}  // namespace alarm
}  // namespace app

#endif  // APP_ALARM_ALARM_STORE_H_
