// emote_view.cc — 表情视图实现（REQ-21 修订 / REQ-22，specs/wake D-wake-view）。
//
// 呈现口径（2026-10-15 修订）：表情经本门面**转发数字人（小猫）呈现**（app_->PushServerEmotion
// 驱动 12 预设），取代早期"表情英文名文字上屏"占位；数字人接管画面后由小猫渲染，本类不再自绘
// 文字。调用方接口（ShowEmote / ReleaseEmote / BeginDraw…）不变；真实图形表情由数字人引擎呈现。

#include "emote_view.h"

#include <esp_log.h>
#include <esp_err.h>

#include "application.h"    // app::App（转发表情 PushServerEmotion / 接管态查询 HumanTakeover）
#include "device/board.h"   // framework::Board（取显示设备）
#include "device/display.h"  // framework::DisplayDevice（绘制原语）

namespace app {
namespace {

constexpr char kTag[] = "emote";

}  // namespace

esp_err_t EmoteView::Start(App* app) {
    app_ = app;
    return ESP_OK;   // 不订阅事件总线（REQ-22：互斥在视图内建，不经应用域事件）
}

framework::DisplayDevice* EmoteView::GetDisplay() const {
    framework::Board* board = (app_ != nullptr) ? app_->GetBoard() : nullptr;
    return (board != nullptr) ? board->GetDisplay() : nullptr;
}

bool EmoteView::ShowEmote(const char* name) {
    if (app_ == nullptr) {
        return false;   // 未装配：静默降级（AC-21③）
    }
    if (!app_->WakeAcceptedForDigitalHuman()) {
        // 门禁必须早于 emote_active_ 置位：否则表情持有态会挡住钟面绘制却不出数字人，画面冻结。
        ESP_LOGI(kTag, "show %s 跳过：无唤醒受理，不出数字人", name);
        return false;
    }
    {
        // 短临界判定：时钟帧绘制中（drawing_）则放弃本帧（毫秒级窗口，<1% 概率，
        // 由后续表情消息 / 30s 回退兜底）。已持有（emote_active_）时正常切新表情名。
        std::lock_guard<std::mutex> lock(mtx_);
        if (drawing_) {
            ESP_LOGW(kTag, "show %s 被拒：时钟帧绘制中，放弃该帧", name);
            return false;
        }
        emote_active_ = true;   // 先置位再转发：转发期间 BeginDraw 必然被拒，保证帧完整
    }
    // 锁外转发：经 App 驱动小猫呈现目标表情（接管由 PushServerEmotion / gate 管理）。
    app_->PushServerEmotion(name);
    ESP_LOGI(kTag, "emote=%s (转发数字人)", name);
    return true;
}

void EmoteView::ReleaseEmote() {
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!emote_active_) return;
        emote_active_ = false;
    }
    // 释放表情：让小猫回归中性/倾听基线（会话全程接管下小猫仍在，仅切回倾听平静态）。
    // AC-110 直连直播：直传主题表情名 LISTENING（原 neutral 经已退役的硬编码映射落 LISTENING，行为等价）。
    if (app_ != nullptr) {
        app_->PushServerEmotion("LISTENING");
    }
    ESP_LOGI(kTag, "emote released (小猫回归倾听基线 LISTENING)");
}

bool EmoteView::BeginDraw() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (emote_active_) {
        return false;   // 表情持有画面中：本拍放弃（调用方不感知表情细节，REQ-22）
    }
    // 数字人接管态全局抑制（会话全程接管，REQ-4 跨态保持协调）：接管期间小猫由 RenderTask
    // 独占帧缓冲，常规绘制（钟表 / 会话）一律让位，防与切回时钟的 AppManager::Resume 抢屏。
    if (app_ != nullptr && app_->HumanTakeover()) {
        return false;
    }
    drawing_ = true;
    return true;
}

void EmoteView::EndDraw() {
    std::lock_guard<std::mutex> lock(mtx_);
    drawing_ = false;
}

void EmoteView::Clear() {
    framework::DisplayDevice* display = GetDisplay();
    if (display != nullptr) {
        display->Clear();
    }
}

int EmoteView::Height() const {
    framework::DisplayDevice* display = GetDisplay();
    return (display != nullptr) ? display->Height() : 0;
}

void EmoteView::DrawTextCentered(const char* text, uint32_t color) {
    framework::DisplayDevice* display = GetDisplay();
    if (display != nullptr) {
        display->DrawTextCentered(text, color);
    }
}

void EmoteView::DrawTextCenteredAt(const char* text, int y, uint32_t color) {
    framework::DisplayDevice* display = GetDisplay();
    if (display != nullptr) {
        display->DrawTextCenteredAt(text, y, color);
    }
}

void EmoteView::Refresh() {
    framework::DisplayDevice* display = GetDisplay();
    if (display != nullptr) {
        display->Refresh();
    }
}

}  // namespace app
