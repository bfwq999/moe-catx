#pragma once
#include <atomic>
#include <cstdint>
#include <functional>

// FreeRTOS 任务句柄类型（本头只作成员声明用，实现侧才真正建任务）。
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// 全局命名空间前置声明（esp-ml307 定义 NetworkInterface）：本头不引入其依赖，
// 由 .cc 侧 include <network_interface.h>。
class NetworkInterface;

/* 数字人主题包动态更新器（V15，specs/digital-human REQ-15，design §15.4/§16.5）。
 *
 * 闭环：下载到**备份槽**临时文件 → 整包 theme_verify 校验 → 原子替换 + 翻转 NVS 活动槽
 * → committed 回调（reload=true 时触发热替换，V16 REQ-15.3/REQ-17）。
 * 任一步失败即清理（删临时文件），**活动槽与 NVS 均不动**，当前主题继续可用（REQ-15.1/15.2）。
 *
 * 任务模型：Update() 只受理并投递；实际下载/校验/提交在独立 FreeRTOS 任务执行
 * （HTTP 阻塞可能达数十秒，不得占 REPL/渲染上下文）；单例串行，进行中再次 Update 被忙拒。
 * 网络接口由调用方注入（SetNetworkInterface，实参取 framework::NetworkDevice::
 * GetNetworkInterface()），更新器不自行依赖板级。 */

namespace app {

class ThemeUpdater {
public:
    ThemeUpdater() = default;
    ~ThemeUpdater();

    ThemeUpdater(const ThemeUpdater&) = delete;
    ThemeUpdater& operator=(const ThemeUpdater&) = delete;

    // 注入板级网络接口（创建 HTTP 客户端用）。未注入时 Update 受理但下载步失败。
    static void SetNetworkInterface(::NetworkInterface* net_if);

    // committed 回调（V16）：翻槽持久化成功后触发。装配侧（XiaozhiApp/App）绑定到
    // DigitalHuman::ReloadTheme，实现"翻槽即热替换"（REQ-15.3 修订）。
    // 在更新任务上下文同步调用——回调实现须自重入安全（ReloadTheme 内部自保序）。
    void SetOnCommitted(std::function<void()> cb) { on_committed_ = std::move(cb); }

    // 下载进度上报出口（20261106_dh-expr-pack-ui · AC-93）：下载期间按节流周期回调
    // (theme_id, progress 0~100, failed)。装配侧绑定到协议层 SendXiaozhiThemeProgress；
    // 未注入时零上报（观测出口可缺省）。**仅观测**：上报失败不影响更新闭环（F-8 契约不变）。
    void SetProgressSink(std::function<void(const char*, int, bool)> sink) {
        progress_sink_ = std::move(sink);
    }

    // 受理一次更新请求。url 为空 / 已有更新在进行 → 返回 false（忙拒，调用方回显）。
    // reload=true 时翻槽成功后触发热替换回调（V16，服务端下发/REPL 均用 true）。
    // 实际执行投递到共享下载 worker（Update 只入队，任意上下文可调）。
    bool Update(const char* url, bool reload = true);

    // 是否正在更新中（REPL 忙拒判定）。
    bool Busy() const { return running_.load(std::memory_order_acquire); }

private:
    static void JobThunk(void* arg);  // 共享 worker 作业入口：转调 RunOnce
    void RunOnce();  // 单轮更新流程（下载→校验→提交→回调）

    // 忙标记必须是原子：MCP 下发可能从多个任务上下文并发进入 Update()，普通 bool 的
    // check-then-set 会漏放第二个请求，覆盖 url_ 并重复建连（白吃一个 16KB 片内接收栈）。
    std::atomic<bool> running_{false};
    bool reload_ = false;     // 翻槽成功后是否触发热替换（V16）
    std::function<void(const char*, int, bool)> progress_sink_{};  // AC-93 进度上报出口
    char url_[256] = {0};     // 作业自持的 URL 副本（调用方缓冲可能随即失效）
    std::function<void()> on_committed_{};  // committed 回调（V16：ReloadTheme）
};

}  // namespace app
