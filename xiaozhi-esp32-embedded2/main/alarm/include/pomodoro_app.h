// pomodoro_app.h — 设备端番茄钟执行能力（moecat-remind 第 5 轮 / F-7 / AC-44~46 / AC-21）。
//
// 职责（design §3.3 / DEC-12c/d）：
//   · 三个 user_only MCP 工具（self.pomodoro.config/start/stop，AC-44，不进 tools/list，
//     服务端 skip_has_tool=True 直调；设备本地不提供番茄钟启停 UI，DEC-12c）：
//     config 落盘本地配置副本（单条幂等覆盖）、start/stop 驱动运行态；
//   · 阶段状态机（AC-45，判据在 pomodoro_core.h）：专注/休息本地推算、轮次推进、
//     第 rounds 轮休息结束即停；作为独立全屏 app 状态（kPomodoro，类似 kClock）经
//     AppManager 编排生命周期，屏显倒计时（MM:SS）+ 阶段 + 第 N/rounds 轮（DEC-12d）；
//   · 阶段结束设备提醒（铃声/表情，DEC-12d）+ 阶段变化/结束经 app WS 上行
//     notifications/evt-pomodoro 帧（含 phase/round/remaining，AC-46；上行失败仅记日志
//     不影响本地运行，配置真相仍在服务端 t_reminders kind=pomodoro）；
//   · 断网照常运行（排程与状态机零网络依赖；墙钟经 config 的 server_now_epoch_ms 校正）。
//
// 判据全部收敛在 pomodoro_core.h（零依赖内核，host 测试共用同一份代码）；本类是 IDF 接线
//（MCP / 存储 / 定时器 / 状态机迁移 / 呈现 / 上行帧）。

#ifndef APP_ALARM_POMODORO_APP_H_
#define APP_ALARM_POMODORO_APP_H_

#include <atomic>
#include <functional>
#include <mutex>
#include <string>

#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <esp_event.h>

#include "app_interface.h"    // app::Application（AppManager 生命周期编排）
#include "event_bus.h"        // framework::Subscriber（主状态变化观察）
#include "main_state.h"       // framework::MainState（State() 返回值）
#include "pomodoro_store.h"   // app::pomodoro::PomodoroStore（littlefs + NVS，DM-7.2）

namespace app {

class App;  // 前向声明（完整类型在 application.h；呈现 / 上行经其转发）

namespace pomodoro {

class PomodoroApp : public Application, public framework::Subscriber {
public:
    PomodoroApp() = default;
    ~PomodoroApp() override;

    // Application（app-manager REQ-3）：State = kPomodoro；Start 建节拍 + 首帧渲染，
    // Pause 停节拍（保留运行态），Stop 终止运行并复位；Resume 恢复节拍 + 重绘。
    esp_err_t Init() override;
    esp_err_t Start() override;
    esp_err_t Stop() override;
    esp_err_t Pause() override;
    esp_err_t Resume() override;
    framework::MainState State() const override;

    // 注入 app 入口（呈现层经其取板级 / 表情转发；framework::App 由基类 app_ 承载）。
    void SetEntryApp(::app::App* app) { entry_ = app; }

    // 上行帧发送出口（notifications/evt-pomodoro；与 SleepApp::SetSender 同款——
    // application.cc 绑定 xiaozhi_app_.SendMcpMessage；会话未建时丢弃并记日志，AC-46）。
    void SetSender(std::function<void(const std::string&)> sender) { sender_ = std::move(sender); }

    // framework::Subscriber：主状态变化（外部迁出 kPomodoro → 停机复位）。
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

    // ── QEMU IT 注入点（test_pomodoro_firmware_it.c 专用；走真实生产路径）────────
    // 立即执行一次 1s 节拍推进（真实 OnTick：阶段切换 / 提醒 / 重绘 / 上行帧）。
    void ForceTickForTest() { OnTick(); }

    // ── test-only 只读 getter（不改运行行为；QEMU IT 断言用）─────────────────
    int phase_for_test() const { return static_cast<int>(run_.phase); }
    int round_for_test() const { return run_.round; }
    int remaining_sec_for_test() const { return RemainingSec(run_, NowMs()); }
    int64_t last_sync_ms_for_test() const { return store_.last_sync_ms(); }
    int frames_for_test() const { return frames_.load(); }
    int phase_alerts_for_test() const { return phase_alerts_.load(); }
    int notify_sends_for_test() const { return notify_sends_.load(); }
    int ticks_for_test() const { return ticks_.load(); }
    int transitions_for_test() const { return transitions_.load(); }
    int uplinks_for_test() const { return uplinks_.load(); }
    int uplink_drops_for_test() const { return uplink_drops_.load(); }
    const char* screen_text_for_test() const { return screen_text_; }
    const PomodoroStore& store_for_test() const { return store_; }

private:
    // 三个 user_only MCP 工具注册（AC-44；C-10 契约，见 pomodoro_app.cc 内逐工具注释）。
    void RegisterMcpTools();

    // 墙钟校正（AC-44 / CHK-20）：server_now_epoch_ms → settimeofday；非法返回 false。
    static bool ApplyWallClock(int64_t server_now_epoch_ms);
    static int64_t NowMs();

    // 1s 节拍（运行期）：内核 Tick 推进 → 阶段结束提醒（铃声/表情）→ 全屏重绘 → 上行帧。
    void OnTick();
    static void TickTimerCb(void* arg);

    // 全屏重绘（DEC-12d）：倒计时 MM:SS + 阶段 + 第 N/rounds 轮。经 EmoteView 显示门面
    // 事务绘制（REQ-22；表情持有/数字人接管态放弃本拍），仅显示绘制原语（无 flash 读/
    // 无阻塞 IO/无分配——esp_timer 回调内安全）。
    void RenderFrame();

    // 阶段结束提醒任务（20261114 缺陷修复）：esp_timer 回调内仅 Launch；表情装载
    //（读 littlefs）/ 铃声 codec 阻塞写 / 上行帧网络发送全部在 8KB 片内栈任务内执行。
    void StartAlertTask(const char* phase, int round, int remaining);
    static void AlertTaskEntry(void* arg);
    void AlertRun(const char* phase, int round, int remaining);

    // 阶段结束设备提醒（铃声一轮 + 表情；复用闹钟内置铃声，离线零依赖）。
    void PhaseAlert();

    // 上行 notifications/evt-pomodoro（AC-46）：phase/round/remaining；失败仅记日志。
    void SendUplink(const char* phase, int round, int remaining_sec);

    // 进入/退出运行态（start/stop 工具与终态收尾共用；投递 kPomodoroEnter/Exit）。
    void PostEnter();
    void PostExit();

    ::app::App* entry_ = nullptr;   // 应用入口（呈现转发；IT 场景可空）
    PomodoroStore store_;           // 本地配置副本 + NVS 元数据（DM-7.2）
    RunState run_;                  // 阶段状态机（pomodoro_core.h 判据）
    std::mutex ops_mutex_;          // 运行态 / 副本互斥（工具回调 / 节拍 / 事件三上下文）
    std::function<void(const std::string&)> sender_;  // 上行帧出口（未绑定 = 丢弃计数）
    esp_timer_handle_t tick_timer_ = nullptr;  // 1s 周期节拍（Start 建 / Pause 停）
    std::atomic<int> frames_{0};        // 重绘计数（观察用）
    std::atomic<int> phase_alerts_{0};  // 阶段结束提醒计数（观察用）
    std::atomic<int> notify_sends_{0};   // 在线语音提醒计数（DEC-13，观察用）
    std::atomic<int> ticks_{0};          // OnTick 进入计数（诊断用）
    std::atomic<int> transitions_{0};    // Tick 阶段切换计数（诊断用）
    std::atomic<int> uplinks_{0};       // 上行帧成功计数（观察用）
    std::atomic<int> uplink_drops_{0};  // 上行帧丢弃计数（会话未建 / 出口未绑定）
    char screen_text_[128] = {0};       // 最近一帧屏显内容（test-only）
    bool inited_ = false;
};

}  // namespace pomodoro
}  // namespace app

#endif  // APP_ALARM_POMODORO_APP_H_
