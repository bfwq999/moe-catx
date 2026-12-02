// 钟表应用（clock-theme 20261027_rebuild-clock-theme，T-9 / T-14 / T-19 / T-20）
//
// 契约见 plan/embedded2-api.md §1.1~§1.5：
//   · Init 只做订阅，不读任何主题资源（板级尚未就绪）；
//   · 进入前台当帧呈现；离开立即停写屏并就地在 Pause/Stop 内交还大块资源；
//   · 再度进入时按需重装（不得永久降级，也不得复用已释放的空底图）；
//   · 主题不可用 ⇒ **改用内置默认主题呈现完整钟面**（不再降级为纯文本钟面），
//     不崩溃、告警至多一次；
//   · 每日零点且已校时 ⇒ 主动拉取服务端今日主题并覆盖呈现。

#ifndef APP_CLOCK_CLOCK_APP_H_
#define APP_CLOCK_CLOCK_APP_H_

#include <string>

#include "app.h"           // framework::App 完整定义（GetBoard 取显示与网络）
#include "app_interface.h"
#include "event_bus.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "clock_canvas_pool.h"
#include "clock_face.h"
#include "clock_theme.h"
#include "clock_updater.h"

namespace app {
namespace clock {

class ClockApp : public Application, public framework::Subscriber {
public:
    ClockApp() = default;
    ~ClockApp() override;

    esp_err_t Init() override;
    esp_err_t Start() override;
    esp_err_t Stop() override;
    esp_err_t Pause() override;
    esp_err_t Resume() override;
    framework::MainState State() const override;
    bool ReleaseHeavyResources() override;

    // boot 期预留钟面画布池（2026-11-27）：在 PSRAM 尚完整、数字人长驻预装载**之前**调用，
    // 一次性切出两块 align16(design²×2B) 连续缓冲，此后 fb_/base_ 只做池内借还，
    // 运行期不再走堆分配（根治数字人占用导致的碎片化 NO_MEM）。
    // 入参取面板宽高（boot 期主题尚未装载，design 未知；按面板最大边长预留，宁可略大）。
    // 返回 false 表示预留失败（内存不足），此时回退原有运行期分配路径，不影响功能。
    bool PreallocateCanvas(int panel_w, int panel_h);

    // 服务端下发更新（由小智应用的下行分发调用）
    bool UpdateTheme(const std::string& url);

    // 注册时钟主题下发的 MCP 工具（self.clock.update_and_reload，user_only，
    // 与 clock_handler.py 的 MCP_CLOCK_TOOL 对齐；服务端经 MCP 直调，不进 tools/list）。
    void RegisterMcpTools();

    // framework::Subscriber
    void OnEvent(esp_event_base_t base, int32_t id, const void* payload) override;

private:
    struct TextCtx;

    static void RenderTask(void* arg);
    void RenderLoop();
    bool EnsureLoaded();        // 惰性装载主题；外部不可用即回落内置默认主题（AC-4）
    bool EnsureDay();          // 解码固定底图与动态层（同一天不重复解码）
    bool AllocCanvasIfNeeded();  // 视口计算 + 画布分配；失败返回 false（可重试）
    void AllocCanvas();
    void FreeCanvas();
    void WaitTaskExit();         // 等渲染任务自行退出（交还资源与重建任务前的必要同步）
    void PresentDirty(const Rect& r);
    void DrawTextOverlay();
    void MaybeFetchDaily();      // 跨零点且已校时 ⇒ 触发今日主题拉取（AC-16 / AC-17）
    void InjectNetworkIfNeeded();  // 受理入口现取板级网络接口（Init 阶段板级未装配，不可注入）

    static void DrawTextCb(void* ctx, uint16_t* fb, int w, int h);

    // 上行时钟下载进度通知（notifications/clock-download-progress，携带 status
    // 终态口径），供服务端落任务终态与 /progress 轮询驱动进度条。
    void SendClockProgress(ClockUpdater::DownloadPhase phase, int progress, size_t received,
                           size_t total);

    ClockTheme theme_;
    ClockUpdater updater_;
    // boot 期预留的画布池（2026-11-27）：底层块常驻，fb_/base_ 为该池的借出视图。
    ClockCanvasPool canvas_pool_;
    bool canvas_from_pool_ = false;   // 当前两块画布是否借自池（决定 FreeCanvas 是否归还池）
    uint16_t* base_ = nullptr;   // 当日底图（外部扩展内存）
    uint16_t* fb_ = nullptr;     // 合成画布（外部扩展内存）
    int W_ = 0;
    int H_ = 0;
    int design_ = 0;
    int offset_ = 0;
    int day_ = -1;
    DayAnim anim_{};
    DayLayout layout_{};
    TextCtx* text_ctx_ = nullptr;

    TaskHandle_t task_ = nullptr;
    volatile bool foreground_ = false;
    volatile bool running_ = false;
    volatile bool online_ = false;   // 网络链路是否就绪（日更触发的必要条件之一）
    int last_daily_day_ = -1;        // 上一次日更成功的年积日（同一天幂等）
    bool degraded_ = false;
    bool warned_ = false;
    bool tried_ = false;
    std::string clock_task_id_;      // 最近一次 MCP 下发的任务 id（进度通知携带）
    // 表盘配置（20261126_clock-device-config）：设备端为唯一真源，Init 装载内存
    // 缓存，set_config / 下载成功终态时同步更新内存 + NVS。
    volatile bool use_24h_ = true;   // 时间制式（true=24h；false=12h+上下午前缀）
    std::string package_id_;         // 最近成功应用的主题包 id（空 = 未绑定过包）
    std::string pending_package_id_; // 本次下发对应的包 id（下载成功终态时落 NVS）
};

}  // namespace clock
}  // namespace app

#endif  // APP_CLOCK_CLOCK_APP_H_
