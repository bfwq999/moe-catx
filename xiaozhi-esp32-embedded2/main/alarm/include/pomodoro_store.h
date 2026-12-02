// pomodoro_store.h — 设备端番茄钟配置存储（moecat-remind 第 5 轮 / DM-7.2 / DEC-12c）。
//
// 存储载体（CHK-21 / DEC-12c 裁定）：配置本体 = littlefs `/pomodoro/config.json`（单条，
// 统一存储门面 FileBackend，掉电安全；/pomodoro/ 目录由出厂 assets 镜像预置，运行期禁
// mkdir——同 /alarm/ 纪律）；同步元数据 = NVS 一键（`pomo.sync_ms` 最后一次 config 下发
// 的 server_now_epoch_ms；键长 ≤15 字符平台硬限，同 alarm/reminder 收窄口径）。
//
// 编解码判据在零依赖内核 pomodoro_core.h（EncodeJson/DecodeJson，host 可测）；本类只做
// IDF 存储门面接线，是薄壳（与 AlarmStore/ReminderStore 同构）。

#ifndef APP_ALARM_POMODORO_STORE_H_
#define APP_ALARM_POMODORO_STORE_H_

#include <cstdint>

#include "pomodoro_core.h"  // app::pomodoro::Config

namespace app {
namespace pomodoro {

// NVS 同步元数据键（DM-7.2 一键；键长 ≤15 平台硬限）。
constexpr const char* kNvsKeyLastSyncMs = "pomo.sync_ms";

// 本体文件路径（FileBackend 直接走 VFS，须带挂载点 /assets）。
constexpr const char* kStorePath = "/assets/pomodoro/config.json";

// 本地配置存储：内存态单条配置 + littlefs 持久化 + NVS 元数据（同构薄壳）。
class PomodoroStore {
public:
    PomodoroStore() = default;
    ~PomodoroStore() = default;

    PomodoroStore(const PomodoroStore&) = delete;
    PomodoroStore& operator=(const PomodoroStore&) = delete;

    // 启动装载：读 littlefs 本体（缺文件视为 DM-6 缺省 25/5/4，首次开机常态）；
    // 文件损坏 / 形状非法时降级为缺省配置并告警（不阻断启动）。返回 0 成功。
    int Load();

    // 落盘：编码内存配置 → 写 littlefs 本体（单条幂等覆盖，DEC-12c）。
    // 任一步失败返回负值，内存配置不受影响（调用方回错误并回滚）。
    int Persist();

    // 记录全量同步元数据（AC-44 / DM-7.2）：NVS last_sync_ms 置 ms。
    int MarkSync(int64_t server_now_epoch_ms);

    // 读 NVS 元数据（缺键返回默认值 0）。
    int64_t last_sync_ms() const { return last_sync_ms_; }

    // 内存配置（config 工具编排直接操作，Persist 由编排层显式调用）。
    Config& config() { return config_; }
    const Config& config() const { return config_; }

private:
    Config config_{};           // 缺省 25/5/4（DM-6）
    int64_t last_sync_ms_ = 0;  // NVS `pomo.sync_ms` 缓存
};

}  // namespace pomodoro
}  // namespace app

#endif  // APP_ALARM_POMODORO_STORE_H_
