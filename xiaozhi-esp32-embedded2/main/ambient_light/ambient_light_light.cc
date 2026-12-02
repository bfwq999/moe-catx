#include "ambient_light_light.h"

#include "app_states.h"  // app::kAiChatting（会话态：聆听/说话，main/state 扩展区）

namespace ambient_light {

namespace {

// 三分量最大值（亮度幅值：WS2812 无独立亮度通道，幅值即亮度）。
int32_t MaxComponent(const Rgb& v) {
    const int32_t rg = v.r >= v.g ? v.r : v.g;
    return rg >= v.b ? rg : v.b;
}

}  // namespace

const char* ToString(LightOutcome o) {
    switch (o) {
        case LightOutcome::kApplied:
            return "applied";
        case LightOutcome::kNotLit:
            return "not-lit";
        case LightOutcome::kNoLamp:
            return "no-lamp";
        case LightOutcome::kFailed:
            return "failed";
    }
    return "?";
}

bool SessionOccupied(framework::MainState state) {
    // 会话态（聆听/说话等）表情联动立即下发（AC-5①）：占用集合仅 app::kAiChatting。
    return state == app::kAiChatting;
}

LightOutcome AmbientLightController::TryPush(const Rgb& v) {
    if (sink_ == nullptr) {
        return LightOutcome::kNoLamp;  // 无灯板：跳过不阻断（AC-5②，QEMU 虚拟板同口径）
    }
    return sink_->SetRgb(v.r, v.g, v.b);  // 执行侧事实三态直通（无灯板/失败/成功由缝报告）
}

Rgb AmbientLightController::ScaleToBrightness(const Rgb& v) const {
    // 表情色按用户亮度幅值等比缩放：峰值对齐 brightness_（四舍五入）；
    // 黑色表情（峰值 0）或未限幅（brightness_ = 255）原样返回。
    const int32_t peak = MaxComponent(v);
    if (peak <= 0 || brightness_ >= 255) {
        return v;
    }
    Rgb out{};
    out.r = (v.r * brightness_ + peak / 2) / peak;
    out.g = (v.g * brightness_ + peak / 2) / peak;
    out.b = (v.b * brightness_ + peak / 2) / peak;
    return out;
}

LightOutcome AmbientLightController::OnAmbientWritten(const Rgb& v) {
    // 两维度模型（20261122_user-brightness-two-dimensions）：亮灭由 chat 决定，氛围灯只定
    // 亮度。写入仅更新亮度幅值，不触发点灯；仅当会话态且表情色正亮着时，按新亮度重发
    // 当前表情色（改亮度不改颜色）；灯未点亮 ⇒ 零下发（回执 not-lit）。
    value_ = v;
    brightness_ = MaxComponent(v);
    if (SessionOccupied(state_) && has_emotion_) {
        return TryPush(ScaleToBrightness(emotion_value_));
    }
    return LightOutcome::kNotLit;
}

void AmbientLightController::OnStateChanged(framework::MainState to) {
    // 记录切出前是否处于会话态：仅「从会话态切出」才灭灯；非会话态之间切换 / 初始
    // setup（kRunning→kIdle 等）零下发——一级状态联动不主动亮灯。
    const bool was_session = SessionOccupied(state_);
    state_ = to;
    if (!SessionOccupied(to)) {
        if (was_session) {
            // 切出会话态：灭 (0,0,0) 恰一次（不残留上一帧表情色）。
            has_emotion_ = false;
            (void)TryPush(Rgb{0, 0, 0});
        }
        // 非会话态之间切换：零下发（一级状态联动不亮灯）
    } else {
        // 进会话态：若表情色活跃则按用户亮度缩放补发（DEC-1：否则空闲期推送的表情进会话不亮）
        if (has_emotion_) {
            (void)TryPush(ScaleToBrightness(emotion_value_));
        }
    }
}

void AmbientLightController::PushEmotion(const Rgb& v) {
    emotion_value_ = v;
    has_emotion_ = true;
    // 表情只定颜色、亮度跟随用户设定：会话态按亮度幅值缩放后立即显示；
    // 空闲态缓存原色（待进会话按当时亮度缩放补发）。
    if (SessionOccupied(state_)) {
        (void)TryPush(ScaleToBrightness(v));
    }
}

void AmbientLightController::OnRestored(const Rgb& restored_value) {
    // 启动恢复：只恢复数值与亮度幅值，不主动亮灯（上电板级驱动已 clear 为灭；
    // 一级状态联动不亮灯）。
    // 局限说明：NVS 无独立亮度键，恢复值 (0,0,0)（从未写入 / 用户设灭）回落满幅 255；
    // 非零恢复值以三分量最大值作为亮度幅值。
    value_ = restored_value;
    const int32_t peak = MaxComponent(restored_value);
    brightness_ = peak > 0 ? peak : 255;
}

}  // namespace ambient_light
