// alarm_app.h — 设备端闹钟执行能力（moecat-remind F-7 / T19+T20 / AC-35~AC-39）。
//
// 职责（design §3.1）：
//   · 四个 user_only MCP 工具（self.alarm.add/update/delete/sync，AC-35，不进 tools/list，
//     服务端 skip_has_tool=True 直调）：落盘本地副本并回包携带本地槽位 id；
//   · 墙钟校正（server_now_epoch_ms → settimeofday，AC-36 / CHK-20）+ repeat 掩码本地
//     推算下一次触发 + 本地排程（esp_timer 一次性到点，判据在 alarm_core.h）；
//   · 到点抢占进入 kAlarmRinging（AC-37）：亮屏亮灯 + 内置铃声（meow/bird，离线可响）+
//     「开心笑」表情；触摸关闭恢复抢占前状态；未关闭 5 分钟重响一次（贪睡恰 1 次，AC-38）；
//   · 断网离线一致：排程与响铃判据零网络依赖（AC-39 / CHK-22）。
//
// 判据全部收敛在 alarm_core.h / alarm_ring.h（零依赖内核，host 测试共用同一份代码）；
// 本类是 IDF 接线（MCP / 存储 / 定时器 / 事件 / 呈现）。
//
// 并发模型：副本与会话状态由 ops_mutex_ 保护；呈现生命周期用**代数**（pres_gen_）表达——
// 每次起停自增，铃声任务持有启动时代数，代数不符即自行退出（无 join 等待、无悬挂任务）。

#ifndef APP_ALARM_ALARM_APP_H_
#define APP_ALARM_ALARM_APP_H_

#include <atomic>
#include <mutex>

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "alarm_ring.h"    // app::alarm 响铃判据内核（T20；传递包含 alarm_core.h）
#include "alarm_store.h"   // app::alarm::AlarmStore（littlefs + NVS，DM-7）
#include "device_context.h"  // framework::DeviceCtx（IT / 装配注入，只引用）
#include "event_bus.h"     // framework::Subscriber

namespace app {

class App;  // 前向声明（完整类型在 application.h；呈现转发经其取板级 / 表情）

namespace alarm {

class AlarmApp : public framework::Subscriber {
public:
    AlarmApp() = default;
    ~AlarmApp() override;

    // 装配：装载本地副本 + 注册四工具 + 订阅事件（触摸关闭 / 唤醒关闭 / 状态变化）
    // + 启动本地排程。须在 Storage::Init() 之后调用（framework::App::Init 步 0 已保证）。
    esp_err_t Init();

    // 注入应用入口（呈现层经其取板级 / 表情转发；可空 = 仅逻辑层，QEMU IT 用）。
    void SetApp(App* app) { app_ = app; }

    // 注入设备上下文（响铃受理判定读 ctx_->main；Init 时若 app_ 非空自动取 app_->Ctx()，
    // QEMU IT 无完整装配链时经本注入真实上下文）。
    void SetCtx(framework::DeviceCtx* ctx) { ctx_ = ctx; }

    // framework::Subscriber：板级输入（触摸关闭）/ 唤醒（关闭）/ 状态变化（外部迁出停响）。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

    // ── QEMU IT 注入点（test_alarm_firmware_it.c 专用；走真实生产路径，仅跳过物理等待）──
    // 立即执行一次到点判定（真实 OnTrigger：本地副本匹配 → 受理 → kAlarmEnter → 呈现）。
    // 时间注入按装配同构只作用于 RTC 虚拟时钟（settimeofday / server_now_epoch_ms），
    // 本方法不修改任何墙钟逻辑，只省去等 esp_timer 物理到点的真实延时。
    void ForceTriggerForTest() { OnTrigger(); }
    // 立即执行一次 episode 到点判定（真实 OnEpisodeTimeout：贪睡恰 1 次 / 本轮结束）。
    void ForceEpisodeTimeoutForTest() { OnEpisodeTimeout(); }

    // ── test-only 只读 getter（不改运行行为；QEMU IT 断言用）─────────────────
    bool ringing_for_test() const { return session_.phase != RingPhase::kIdle; }
    int ringing_slot_for_test() const { return ringing_slot_; }
    int tone_kind_for_test() const { return tone_kind_; }
    int tone_renders_for_test() const { return tone_renders_.load(); }
    int notify_sends_for_test() const { return notify_sends_.load(); }
    int64_t last_sync_ms_for_test() const { return store_.last_sync_ms(); }
    int32_t copy_ver_for_test() const { return store_.copy_ver(); }
    const AlarmStore& store_for_test() const { return store_; }

private:
    // 四个 user_only MCP 工具注册（AC-35；C-8 契约，见 alarm_app.cc 内逐工具注释）。
    void RegisterMcpTools();

    // 墙钟校正（AC-36）：server_now_epoch_ms → settimeofday；非法（≤0）返回 false。
    static bool ApplyWallClock(int64_t server_now_epoch_ms);

    // 当前墙钟快照：epoch ms / 当日零点 ms / tm_wday（供 NextTriggerMs 判据）。
    struct WallNow {
        int64_t epoch_ms = 0;
        int64_t daystart_ms = 0;
        int wday = 0;
    };
    static WallNow WallNowNow();

    // 重算最近触发时刻并重设一次性定时器（全部可排程条目取最小；须持 ops_mutex_）。
    void RescheduleLocked();

    // 到点（AC-37）：匹配本地副本 → 抢占进入 kAlarmRinging → 起呈现。
    void OnTrigger();
    // episode 5 分钟到点（AC-38）：贪睡恰 1 次重响，再未关本轮结束。
    void OnEpisodeTimeout();
    // 结束本轮（须持 ops_mutex_）：停呈现 +（restore）投递 kAlarmExit 恢复抢占前状态 + 重排程。
    void EndRoundLocked(bool restore);
    // 起铃任务（须持 ops_mutex_；代数自增并随任务参数下发）。
    void StartRingTaskLocked();

    // 到点分发（DEC-13）：esp_timer 回调内仅匹配/重排 + 前插投递共享 worker；
    // 在线叫床语音判定（SendUserText→StartChat 重链）与离线响铃在共享 worker 的
    // 20KB 片内静态栈上执行（不回退 PSRAM，2026-11-29 关 cache 断言复盘）。
    void StartDispatchTask(const Entry& e);
    static void DispatchJob(void* arg);
    void DispatchLoop(int slot, int repeat, const char* label, App* app);
    void FireRinging(int slot, int repeat, App* app);
    // 停呈现（须持 ops_mutex_）：代数自增使在跑铃声任务自行退出（无 join）。
    void StopPresentationLocked();

    static void TriggerTimerCb(void* arg);
    static void EpisodeTimerCb(void* arg);
    static void RingTaskEntry(void* arg);
    void RingLoop(uint32_t gen, int tone_kind, App* app);

    App* app_ = nullptr;                        // 应用入口（呈现转发；IT 场景可空）
    framework::DeviceCtx* ctx_ = nullptr;       // 响铃受理判定的主状态来源（只引用）
    AlarmStore store_;                          // 本地副本 + NVS 元数据（DM-7）
    RingSession session_;                       // 响铃会话（alarm_ring.h 判据）
    int ringing_slot_ = -1;                     // 当前响铃条目槽位
    int tone_kind_ = -1;                        // 当前铃声 kind（DEC-13 起到点统一 kToneBeep）
    bool fired_once_[kMaxEntries] = {};         // 单次条目本会话已响排除集（不持久化，见 OnTrigger 注）
    std::mutex ops_mutex_;                      // 副本 / 会话 / 排程互斥（工具回调 / 定时器 / 事件三上下文）
    std::atomic<uint32_t> pres_gen_{0};         // 呈现代数（起停自增；铃声任务代数不符即退出）
    std::atomic<bool> ringing_{false};          // 铃声循环开关（与代数双保险）
    std::atomic<int> tone_renders_{0};          // 铃声渲染计数（观察用）
    std::atomic<int> notify_sends_{0};          // 在线叫床语音计数（DEC-13，观察用）
    esp_timer_handle_t trigger_timer_ = nullptr;  // 本地排程一次性定时器
    esp_timer_handle_t episode_timer_ = nullptr;  // 5 分钟 episode 定时器
    bool inited_ = false;
};

}  // namespace alarm
}  // namespace app

#endif  // APP_ALARM_ALARM_APP_H_
