#include "app_manager.h"

#include <esp_err.h>
#include <esp_log.h>

#include "app_states.h"   // app::kClock 等运行二级态

namespace app {

void AppManager::Register(framework::MainState state, Application* app) {
    registry_[state] = app;
}

Application* AppManager::Lookup(framework::MainState state) const {
    auto it = registry_.find(state);
    return (it != registry_.end()) ? it->second : nullptr;
}

void AppManager::OnStateChange(framework::MainState from, framework::MainState to) {
    (void)from;
    ESP_LOGI("app_mgr", "OnStateChange: from=%s to=%s current=%s previous=%s",
             framework::ToString(from), framework::ToString(to),
             current_ != nullptr ? current_->State() == app::kClock ? "clock" : "other" : "(none)",
             previous_ != nullptr ? "yes" : "none");
    Application* next = Lookup(to);
    if (next == current_) {
        ESP_LOGI("app_mgr", "OnStateChange: next 已是前台，忽略");
        return;   // 已是前台，忽略（含 StartDefault 后的幂等状态变化，REQ-4 门禁）
    }
    if (next != nullptr && next == previous_) {
        // 回到上一个应用（后台）：前台应用**可能仍在前台运行**（如会话中唤醒切回原应用——
        // 前台并未自行退出），必须先 Pause 前台再恢复后台，否则双前台/音频管线叠加
        // （20261112 修复轮 D-CHA-02）。前台已自行退出的既有路径（REQ-5）Pause 为安全空操作。
        if (current_ != nullptr) {
            ESP_LOGI("app_mgr", "OnStateChange: 恢复上一个应用（先 Pause 前台）");
            current_->Pause();
        }
        ESP_LOGI("app_mgr", "OnStateChange: 恢复上一个应用（Resume）");
        next->Resume();
        current_ = next;
        previous_ = nullptr;                // 退出应用不进 previous（REQ-5）
    } else if (next != nullptr) {
        // 进入新应用（REQ-4）：暂停前台应用 + 启动新应用。
        ESP_LOGI("app_mgr", "OnStateChange: 进入新应用（Pause 旧前台 + Start 新前台）");
        Application* old = current_;
        if (old != nullptr) {
            old->Pause();
        }
        // 先切前台、再 Start（20261101 真机修复）：Start() 内部可能**同步**触发呈现层动作
        // （会话应用 StartChat → 离线/在线表情 → App::PushServerEmotion → EnterDigitalHuman），
        // 该路径用 app_manager_.current() 判定「前台是谁」以决定是否 Pause 前台应用。
        // 旧写法（Start 之后才赋 current_）会让此刻的 current() 仍是**旧前台**（时钟），
        // 于是数字人接管把时钟误判为「非会话前台」而二次 Pause 并释放其大块资源。
        previous_ = old;
        current_ = next;
        next->Start();
    } else {
        // 进入非应用态（REQ-6）：暂停当前，不启动新应用。
        ESP_LOGW("app_mgr", "OnStateChange: 目标态无注册应用，暂停当前（不启动新前台）");
        if (current_ != nullptr) {
            current_->Pause();
            current_ = nullptr;
        }
    }
}

esp_err_t AppManager::StartDefault(framework::MainState entry) {
    Application* next = Lookup(entry);
    if (next == nullptr) {
        return ESP_ERR_NOT_FOUND;
    }
    next->Start();
    current_ = next;
    previous_ = nullptr;
    return ESP_OK;
}

}  // namespace app
