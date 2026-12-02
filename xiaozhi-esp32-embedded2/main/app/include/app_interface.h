#ifndef APP_APP_APP_INTERFACE_H_
#define APP_APP_APP_INTERFACE_H_

#include <esp_err.h>

#include "main_state.h"   // framework::MainState（裸名引用，framework 组件暴露 state/include）

namespace framework {
class App;  // 前向声明：应用经其公开接口取板级 / 显示等能力
}

namespace app {

// 应用公共接口（app-manager REQ-1）：所有应用（clock / xiaozhi / …）统一实现本接口，
// 由 AppManager 经 Pause/Start/Stop/Resume 编排生命周期。
//
// 命名说明：本接口头置于 main/app/include/，若取名为 application.h 会与 main/include/
// 下的应用入口类头（app::App，REQ-33③）裸名冲突，故取 app_interface.h。
class Application {
public:
    virtual ~Application() = default;

    // 一次性初始化（注册期调用一次，框架就绪后）。
    virtual esp_err_t Init() = 0;

    // 进入 / 激活：从非激活或后台切到前台。
    virtual esp_err_t Start() = 0;

    // 退出：应用生命周期结束（区别于 Pause）。由应用**自身**在决定退出时主动调用（REQ-5），
    // 管理器**不**主动调用 Stop。
    virtual esp_err_t Stop() = 0;

    // 挂起：让出前台、转后台，保留上下文以便后续 Resume。
    virtual esp_err_t Pause() = 0;

    // 恢复：从后台回到前台（Resume 的前置必为 Pause）。
    virtual esp_err_t Resume() = 0;

    // 该应用对应的运行子态（注册表映射键，REQ-3）。
    virtual framework::MainState State() const = 0;

    // 释放「非必需常驻」的大块资源（内存预算钩子，20261025）：
    // 由接管画面的消费者（数字人）在自己需要大块 PSRAM 之前，对**被暂停的前台应用**调用，
    // 腾出空间；之后该应用 Resume 时自行按需重建。默认为空操作（无大块资源的应用零改动）。
    // 交还大块常驻资源（时钟皮肤等）。返回 true=已释放（或本就无重资源）；
    // false=渲染任务尚未退出、本轮保守保留（调用方可稍后重试）。默认无重资源 ⇒ true。
    virtual bool ReleaseHeavyResources() { return true; }

    // 注入应用入口（framework::App），供应用取板级 / 显示等能力（REQ-3/8）。
    void SetApp(framework::App* app) { app_ = app; }

protected:
    framework::App* app_ = nullptr;   // 借用，不持有（由各应用转发给底层服务）
};

}  // namespace app

#endif  // APP_APP_APP_INTERFACE_H_
