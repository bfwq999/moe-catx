#ifndef APP_EMOTE_EMOTE_VIEW_H_
#define APP_EMOTE_EMOTE_VIEW_H_

#include <mutex>

#include "app.h"           // framework::App（app::App 继承之：经其公开接口取板级显示 / 转发 / 接管态）

namespace app {

class App;        // 前向声明 app::App（main 派生入口：转发表情 / 接管态查询，避免与 application.h 循环包含）
class EmoteView;  // 前向声明（xiaozhi_app.h 经 getter 取用，完整类型在 .cc 内使用）

// 表情视图（REQ-21 修订 / REQ-22，specs/wake D-wake-view；2026-10-15 修订：文字占位 → 转发数字人）。
//
// 职责：本类是**全画面共用的唯一显示出口（显示门面）**——钟表常规画面经本类渲染，小智暂态
// 表情经本类**转发数字人（小猫）呈现**，互斥仲裁在类内建（REQ-22），应用之间零感知：
//   - 表情路径：ShowEmote(name) 经 app_->PushServerEmotion(name) 驱动小猫呈现目标表情并
//     **持有画面**，直至 ReleaseEmote() 释放（回归中性/倾听基线）；数字人接管画面后由小猫
//     渲染，不再自绘文字（REQ-21 修订）。
//   - 常规路径：BeginDraw() 拿到绘制权 → 绘制原语转发（Clear / Height /
//     DrawTextCenteredAt / Refresh）→ EndDraw()；表情持有期间 BeginDraw 返回 false，
//     调用方放弃本拍（不感知表情细节）。
// 互斥原子性：ShowEmote 与 BeginDraw 经同一把短临界互斥量判定（时钟帧绘制期间表情被拒、
// 表情持有期间时钟帧被拒），转发本体在锁外。
// 无板 / 无显示设备静默降级（不崩溃、不刷错误日志）。
class EmoteView {
public:
    EmoteView() = default;
    ~EmoteView() = default;

    // 装配：只缓存 App 指针（显示 / 转发表情 / 接管态查询经其现取），不订阅任何事件
    // （REQ-22：呈现不经事件总线）。
    esp_err_t Start(App* app);

    // ── 表情路径（小智应用内部动作，REQ-21 修订 / 2026-10-15：转发数字人）──
    // 表情暂态呈现：经 app_->PushServerEmotion(name) 驱动小猫呈现目标表情；成功后画面被
    // 表情持有，其它绘制请求（BeginDraw）被拒直至 ReleaseEmote()。已持有期间再次调用 =
    // 用新表情名切换（服务端连续下发情感名的正常路径）。被时钟绘制帧占用（毫秒级窗口）时
    // 返回 false 放弃该帧（后续消息 / 回退兜底）。
    bool ShowEmote(const char* name);
    // 释放表情：经 app_->PushServerEmotion("LISTENING") 让小猫回归中性/倾听基线（轻量短临界，
    // 可在 esp_timer 回调上下文调用）。
    void ReleaseEmote();

    // ── 常规路径（钟表等画面，REQ-22）──
    // 申请一帧绘制权：表情持有中返回 false（调用方放弃本拍）；**数字人接管态（App::
    // HumanTakeover）下同样返回 false**（会话全程接管全局抑制常规绘制，REQ-4 跨态保持协调）。
    bool BeginDraw();
    void EndDraw();

    // 绘制原语转发（须在 BeginDraw 成功后调用；原样转发板级 display）。
    void Clear();
    int Height() const;
    void DrawTextCentered(const char* text, uint32_t color = 0xFFFFFFFF);
    void DrawTextCenteredAt(const char* text, int y, uint32_t color = 0xFFFFFFFF);
    void Refresh();

private:
    // 取板级显示（无板 / 无屏返回 nullptr，调用方静默降级）。
    framework::DisplayDevice* GetDisplay() const;

    App* app_ = nullptr;  // app::App（只借用，不持有：显示 / 转发表情 / 接管态查询经其现取）
    mutable std::mutex mtx_;         // 短临界：仅保护 emote_active_ / drawing_ 判定
    bool emote_active_ = false;      // 表情持有画面中（ShowEmote..ReleaseEmote 之间）
    bool drawing_ = false;           // 常规绘制事务进行中（BeginDraw..EndDraw 之间）
};

}  // namespace app

#endif  // APP_EMOTE_EMOTE_VIEW_H_
