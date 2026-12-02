// reminder_app.h — 设备端自定义提醒执行能力（moecat-remind 第 5 轮 / F-7 / AC-41~43 / AC-27）。
//
// 职责（design §3.2 / DEC-12a）：
//   · 四个 user_only MCP 工具（self.reminder.add/update/delete/sync，AC-41，不进 tools/list，
//     服务端 skip_has_tool=True 直调）：落盘本地副本（与闹钟独立的条目集）并回包携带槽位；
//   · 墙钟校正（server_now_epoch_ms → settimeofday，AC-42 / CHK-20）+ interval+生效时间段+
//     重复日本地推算下一次触发 + 本地排程（esp_timer 一次性到点，判据在 reminder_core.h）；
//   · 到点播报（AC-27 / DEC-12a）：在线经 SendUserText 走小智会话（大模型返回提示 =
//     既有 TTS 管线）；离线本地预置铃声 + 表情 + 屏显提醒文字（零网络依赖，AC-42/CHK-22
//     断网照常触发）。
//
// 判据全部收敛在 reminder_core.h（零依赖内核，host 测试共用同一份代码）；本类是 IDF 接线。
// 呈现为一次性任务（无状态机抢占、无贪手机制——与 kAlarmRinging 响铃轮次不同：提醒按
// interval 网格自然重复，播报一轮即收尾），生命周期用**代数**（pres_gen_）表达。

#ifndef APP_ALARM_REMINDER_APP_H_
#define APP_ALARM_REMINDER_APP_H_

#include <atomic>
#include <mutex>

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "reminder_store.h"  // app::reminder::ReminderStore（littlefs + NVS，DM-7.1）

namespace app {

class App;  // 前向声明（完整类型在 application.h；呈现转发经其取板级 / 表情 / 会话）

namespace reminder {

class ReminderApp {
public:
    ReminderApp() = default;
    ~ReminderApp();

    // 装配：装载本地副本 + 注册四工具 + 启动本地排程。
    // 须在 Storage::Init() 之后调用（framework::App::Init 步 0 已保证）。
    esp_err_t Init();

    // 注入应用入口（呈现 / 会话上行经其转发；可空 = 仅逻辑层，QEMU IT 用）。
    void SetApp(App* app) { app_ = app; }

    // ── QEMU IT 注入点（test_reminder_firmware_it.c 专用；走真实生产路径，仅跳过物理等待）──
    // 立即执行一次到点判定（真实 OnTrigger：网格匹配 → 播报/上行）。
    void ForceTriggerForTest() { OnTrigger(); }

    // ── test-only 只读 getter（不改运行行为；QEMU IT 断言用）─────────────────
    int notify_sends_for_test() const { return notify_sends_.load(); }
    int tone_renders_for_test() const { return tone_renders_.load(); }
    const char* screen_text_for_test() const { return screen_text_; }
    int64_t last_sync_ms_for_test() const { return store_.last_sync_ms(); }
    int32_t copy_ver_for_test() const { return store_.copy_ver(); }
    const ReminderStore& store_for_test() const { return store_; }

private:
    // 四个 user_only MCP 工具注册（AC-41；C-9 契约，见 reminder_app.cc 内逐工具注释）。
    void RegisterMcpTools();

    // 墙钟校正（AC-42 / CHK-20）：server_now_epoch_ms → settimeofday；非法返回 false。
    static bool ApplyWallClock(int64_t server_now_epoch_ms);

    // 当前墙钟快照：epoch ms / 当日零点 ms / tm_wday（供 NextTriggerMs 判据）。
    struct WallNow {
        int64_t epoch_ms = 0;
        int64_t daystart_ms = 0;
        int wday = 0;
    };
    static WallNow WallNowNow();

    // 重算最近触发时刻并重设一次性定时器（全部启用条目取最小；须持 ops_mutex_）。
    void RescheduleLocked();

    // 到点（AC-42 / AC-27）：网格匹配 → 在线上行（SendUserText）或离线本地播报。
    void OnTrigger();

    // 到点分发（DEC-13）：esp_timer 回调内仅前插投递共享 worker；在线判定
    //（SendUserText→StartChat 重链）与离线本地播报在共享 worker 的 20KB 片内静态栈上
    // 执行（不回退 PSRAM，2026-11-29 关 cache 断言复盘）。
    void StartDispatchTask(const Entry& e);
    static void DispatchJob(void* arg);
    void DispatchLoop(uint32_t gen, const char* content, App* app);

    static void TriggerTimerCb(void* arg);

    App* app_ = nullptr;                 // 应用入口（呈现 / 会话上行；IT 场景可空）
    ReminderStore store_;                // 本地副本 + NVS 元数据（DM-7.1）
    std::mutex ops_mutex_;               // 副本 / 排程互斥（工具回调 / 定时器两上下文）
    std::atomic<uint32_t> pres_gen_{0};  // 呈现代数（起停自增；播报任务代数不符即退出）
    std::atomic<int> notify_sends_{0};   // 在线上行计数（SendUserText 成功次数，观察用）
    std::atomic<int> tone_renders_{0};   // 离线铃声渲染计数（观察用）
    char screen_text_[kContentMax] = {0};  // 最近一次屏显提醒文字（test-only）
    esp_timer_handle_t trigger_timer_ = nullptr;  // 本地排程一次性定时器
    bool inited_ = false;
};

}  // namespace reminder
}  // namespace app

#endif  // APP_ALARM_REMINDER_APP_H_
