// reminder_store.h — 设备端自定义提醒副本存储（moecat-remind 第 5 轮 / DM-7.1 / DEC-12b）。
//
// 存储载体（CHK-21 / DEC-12b 裁定）：条目本体 = littlefs `/reminder/reminders.json`
//（统一存储门面 FileBackend，路径相对 /assets 根，掉电安全；/reminder/ 目录由出厂
// assets 镜像预置（main/assets/reminder/ 占位），运行期禁 mkdir——同 /alarm/ 纪律）；
// 同步元数据 = NVS 两键（`remind.copy_ver` 副本版本号 / `remind.sync_ms` 最后一次全量
// 同步的 server_now_epoch_ms；键长 ≤15 字符平台硬限下同 alarm 收窄口径）。
//
// 编解码判据在零依赖内核 reminder_core.h（EncodeJson/DecodeJson，host 可测）；本类只做
// IDF 存储门面接线（littlefs 读写 + NVS 元数据），是薄壳（与 AlarmStore 同构）。

#ifndef APP_ALARM_REMINDER_STORE_H_
#define APP_ALARM_REMINDER_STORE_H_

#include <cstdint>

#include "reminder_core.h"  // app::reminder::Entry / kMaxEntries

namespace app {
namespace reminder {

// NVS 同步元数据键（DM-7.1 两键；键长 ≤15 平台硬限，与 alarm.sync_ms 同款收窄口径）。
constexpr const char* kNvsKeyCopyVer = "remind.copy_ver";
constexpr const char* kNvsKeyLastSyncMs = "remind.sync_ms";

// 本体文件路径（FileBackend 直接走 VFS，须带挂载点 /assets；/reminder/ 目录由出厂
// assets 镜像预置，运行期禁 mkdir——同 /alarm/ 纪律）。
constexpr const char* kStorePath = "/assets/reminder/reminders.json";

// 本地副本存储：内存态条目数组 + littlefs 持久化 + NVS 元数据（与 AlarmStore 同构）。
class ReminderStore {
public:
    ReminderStore() = default;
    ~ReminderStore() = default;

    ReminderStore(const ReminderStore&) = delete;
    ReminderStore& operator=(const ReminderStore&) = delete;

    // 启动装载：读 littlefs 本体（缺文件视为空副本，首次开机常态）；
    // 文件损坏 / 形状非法时降级为空副本并告警（不阻断启动）。返回 0 成功（含空副本）。
    int Load();

    // 落盘：编码内存副本 → 写 littlefs 本体 → NVS copy_ver +1。任一步失败返回负值，
    // 内存副本不受影响（调用方回错误并回滚到落盘前，AC-41 口径）。
    int Persist();

    // 记录全量同步元数据（AC-42 / DM-7.1）：NVS copy_ver 置 ver、last_sync_ms 置 ms。
    int MarkSync(int64_t server_now_epoch_ms, int32_t ver);

    // 读 NVS 元数据（缺键返回默认值 0；DM-7.1 两键）。
    int32_t copy_ver() const { return copy_ver_; }
    int64_t last_sync_ms() const { return last_sync_ms_; }

    // 内存副本（工具编排直接操作，Persist 由编排层显式调用）。
    Entry* entries() { return entries_; }
    const Entry* entries() const { return entries_; }
    int count() const { return count_; }
    void set_count(int n) { count_ = n; }
    int* count_ref() { return &count_; }

private:
    Entry entries_[kMaxEntries];
    int count_ = 0;
    int32_t copy_ver_ = 0;
    int64_t last_sync_ms_ = 0;
};

}  // namespace reminder
}  // namespace app

#endif  // APP_ALARM_REMINDER_STORE_H_
