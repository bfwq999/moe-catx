// 主机侧单测（无需 ESP 工具链）：验证 AppManager 的切换 / 退出恢复 / 非应用态分支
// 与句柄正确性（app-manager AC-2~AC-7）。以 g++ 编译运行（见同目录构建命令）。
#include <cassert>
#include <cstdio>
#include <string>

#include "app_interface.h"    // app::Application
#include "app_manager.h"      // app::AppManager
#include "main_state.h"       // framework::MainState

namespace {

constexpr framework::MainState kUserStateBase =
    static_cast<framework::MainState>(static_cast<int32_t>(framework::MainState::kRunning) + 1);
constexpr framework::MainState kClock =
    static_cast<framework::MainState>(static_cast<int32_t>(kUserStateBase) + 6);
constexpr framework::MainState kAiChatting =
    static_cast<framework::MainState>(static_cast<int32_t>(kUserStateBase) + 1);
// 未注册到管理器的"非应用态"（如 OTA / FactoryReset），用于 REQ-6 分支。
constexpr framework::MainState kNonApp =
    static_cast<framework::MainState>(static_cast<int32_t>(kUserStateBase) + 99);

// 记录各生命周期方法调用序列的桩应用。
class MockApp : public app::Application {
public:
    explicit MockApp(framework::MainState s) : state_(s) {}

    esp_err_t Init() override { return ESP_OK; }
    esp_err_t Start() override { Append("Start"); return ESP_OK; }
    esp_err_t Stop() override { Append("Stop"); return ESP_OK; }
    esp_err_t Pause() override { Append("Pause"); return ESP_OK; }
    esp_err_t Resume() override { Append("Resume"); return ESP_OK; }
    framework::MainState State() const override { return state_; }

    void Reset() { calls_.clear(); }
    const std::string& calls() const { return calls_; }

private:
    void Append(const char* m) {
        calls_ += m;
        calls_ += ";";
    }
    framework::MainState state_;
    std::string calls_;
};

}  // namespace

int main() {
    MockApp clock_app(kClock);
    MockApp xiaozhi_app(kAiChatting);
    app::AppManager mgr;
    mgr.Register(kClock, &clock_app);
    mgr.Register(kAiChatting, &xiaozhi_app);

    // [AC-7] 初始进入 kClock（无 current）：Start(clock)，previous 为空。
    mgr.OnStateChange(framework::MainState::kBooting, kClock);
    assert(mgr.current() == &clock_app);
    assert(mgr.previous() == nullptr);
    assert(clock_app.calls() == "Start;");

    // [AC-4] 切到 xiaozhi：Pause(clock) + Start(xiaozhi)；previous=clock，current=xiaozhi。
    mgr.OnStateChange(kClock, kAiChatting);
    assert(mgr.current() == &xiaozhi_app);
    assert(mgr.previous() == &clock_app);
    assert(clock_app.calls() == "Start;Pause;");
    assert(xiaozhi_app.calls() == "Start;");

    // [AC-5] xiaozhi 内部退出（Stop 由应用自身触发）后迁回 clock：Resume(clock)，
    // 退出应用（xiaozhi）不被管理器调用 Pause/Stop；previous 清空。
    xiaozhi_app.Reset();
    mgr.OnStateChange(kAiChatting, kClock);
    assert(mgr.current() == &clock_app);
    assert(mgr.previous() == nullptr);
    assert(clock_app.calls() == "Start;Pause;Resume;");
    assert(xiaozhi_app.calls() == "");  // 退出应用不进 previous，也不被 Pause/Stop

    // [AC-6] 进入非应用态：Pause 当前，不启动新应用；current 置空，previous 保持。
    clock_app.Reset();
    mgr.OnStateChange(kClock, kNonApp);
    assert(mgr.current() == nullptr);
    assert(mgr.previous() == nullptr);  // 非应用态不更新 previous（返回时按 Start 重新进入）
    assert(clock_app.calls() == "Pause;");

    // 返回 clock（非 previous 回归）：Start 新进入。
    clock_app.Reset();
    mgr.OnStateChange(kNonApp, kClock);
    assert(mgr.current() == &clock_app);
    assert(clock_app.calls() == "Start;");

    // 幂等：再次进入当前前台态，不应重复触发。
    clock_app.Reset();
    mgr.OnStateChange(kNonApp, kClock);  // 仍是 kClock，等于 current → 忽略
    assert(clock_app.calls() == "");

    printf("app_manager_test: ALL PASS\n");
    return 0;
}
