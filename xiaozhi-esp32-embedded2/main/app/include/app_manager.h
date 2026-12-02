#ifndef APP_APP_APP_MANAGER_H_
#define APP_APP_APP_MANAGER_H_

#include <map>

#include "app_interface.h"    // app::Application
#include "main_state.h"       // framework::MainState

namespace app {

// 应用管理器（app-manager REQ-2/3/4/5/6/7）：维护 current_app_（前台）与
// previous_app_（上一个 / 后台）两个句柄，并据状态变化统一编排应用生命周期。
//
// 编排原则（REQ-4/5）：管理器**不感知**"切新应用"还是"前台应用退出"，仅据目标态 `to`
// 是否等于 previous 决定走 Resume 还是 Start；离开前台应用一律 Pause。Stop 由应用内部
// 触发（REQ-5），管理器永不调用 Stop。
class AppManager {
public:
    // 注册：运行子态 → 应用实例（REQ-3）。重复注册同一态 ⇒ 覆盖。
    void Register(framework::MainState state, Application* app);

    // 状态变化入口（REQ-4/5/6）：由 app::App 在收到 kMainStateChanged 时调用。
    void OnStateChange(framework::MainState from, framework::MainState to);

    // 初始化：按默认运行入口态启动首个应用（REQ-7）。
    esp_err_t StartDefault(framework::MainState entry);

    Application* current() const { return current_; }
    Application* previous() const { return previous_; }

private:
    Application* Lookup(framework::MainState state) const;

    std::map<framework::MainState, Application*> registry_;  // 运行子态 → 应用实例
    Application* current_ = nullptr;             // 当前前台应用（REQ-2）
    Application* previous_ = nullptr;            // 上一个（被暂停的后台）应用（REQ-2）
};

}  // namespace app

#endif  // APP_APP_APP_MANAGER_H_
