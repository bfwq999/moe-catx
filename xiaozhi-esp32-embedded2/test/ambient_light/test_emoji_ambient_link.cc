/* test_emoji_ambient_link.cc — F-17（emoji-ambient-link）host 纯逻辑测试（AC-95/96/97；
 * 20261122_user-brightness-two-dimensions 改写：表情只定颜色，亮度永远跟随用户设定幅值）。
 *
 * 纯逻辑零硬件依赖：映射表 + 共存仲裁器表情色通道（会话态按用户亮度缩放下发 /
 * 空闲缓存待补发 / 无灯板降级）。
 * 经替身 LampSink 断言 SetRgb 入参与调用次数；单写入点证据见
 * AmbientLightController::TryPush 唯一调 sink_->SetRgb（grep 约束，AC-98）。
 *
 * 构建（环境可用时）：test/ambient_light 内 `cmake -B build . && cmake --build build && ctest --test-dir build`。
 * 注：当前实现环境无 ESP-IDF，本测试文件随组件一并登记，运行级 SKIPPED(env) 待 ESP-IDF 环境补跑。
 */
#include <cassert>

#include "ambient_light_light.h"  // ambient_light::AmbientLightController / AmbientLightSink
#include "emotion_rgb_map.h"      // ambient_light::EmotionRgbByName
#include "app_states.h"           // app::kAiChatting（会话态二级态，main/state 扩展区）

namespace {

// 替身 LampSink：记录最近一次 SetRgb 入参与调用次数（验证单写入点 + 入参 == 预期色）。
class LampSink : public ambient_light::AmbientLightSink {
public:
    ambient_light::LightOutcome SetRgb(int32_t r, int32_t g, int32_t b) override {
        last_ = {r, g, b};
        calls_++;
        return ambient_light::LightOutcome::kApplied;
    }
    ambient_light::Rgb last_{};
    int calls_ = 0;
};

}  // namespace

// AC-95：12 预设 → RGB 等于 DEC-2 定稿表；未知名/空/nullptr 不兜底；大小写不敏感。
static void test_emotion_rgb_map() {
    struct Case {
        const char* name;
        int r, g, b;
    };
    const Case kCases[] = {
        {"HAPPY", 255, 205, 70},       {"WINK", 255, 150, 60},
        {"HEART_EYES", 255, 90, 130},  {"STAR_EYES", 120, 150, 255},
        {"SHY", 255, 140, 170},        {"WRONGED", 70, 120, 255},
        {"CUTE_ANGRY", 255, 60,50},    {"DAZE", 160, 150, 210},
        {"DROWSY", 190, 165, 100},     {"SLEEP", 50, 80, 170},
        {"LISTENING", 50, 200, 180},   {"LOW_BATTERY", 255, 90, 40},
    };
    ambient_light::Rgb rgb{};
    for (const auto& c : kCases) {
        assert(ambient_light::EmotionRgbByName(c.name, &rgb));
        assert(rgb.r == c.r && rgb.g == c.g && rgb.b == c.b);
    }
    // 未知名 / 空 / nullptr：不兜底
    assert(!ambient_light::EmotionRgbByName("NOT_AN_EMOTION", &rgb));
    assert(!ambient_light::EmotionRgbByName("", &rgb));
    assert(!ambient_light::EmotionRgbByName(nullptr, &rgb));
    // 大小写不敏感
    assert(ambient_light::EmotionRgbByName("happy", &rgb));
    assert(rgb.r == 255 && rgb.g == 205 && rgb.b == 70);
}

// AC-96：会话态下发表情色；用户未写入亮度前（幅值默认 255 满幅）SetRgb 入参 == 映射色原值。
static void test_push_emotion_in_session() {
    LampSink sink;
    ambient_light::AmbientLightController ctrl(&sink);
    ctrl.OnStateChanged(app::kAiChatting);  // 进会话态
    ctrl.PushEmotion({255, 205, 70});                        // HAPPY
    assert(sink.calls_ == 1);
    assert(sink.last_.r == 255 && sink.last_.g == 205 && sink.last_.b == 70);
}

// AC-96（亮度跟随用户设定）：用户写入亮度幅值后，会话中表情色按峰值等比缩放——
// 表情只定颜色、亮度恒定跟随用户设置；随后再调亮度 ⇒ 按新亮度重发当前表情色。
static void test_emotion_scaled_by_user_brightness() {
    LampSink sink;
    ambient_light::AmbientLightController ctrl(&sink);
    ctrl.OnStateChanged(app::kAiChatting);       // 进会话态
    ctrl.PushEmotion({255, 205, 70});            // 表情亮灯（用户未设亮度：满幅原色）
    assert(sink.calls_ == 1);
    assert(sink.last_.r == 255 && sink.last_.g == 205 && sink.last_.b == 70);
    (void)ctrl.OnAmbientWritten({100, 100, 100});  // 调亮度 ⇒ 按峰值 100 重发当前表情色
    assert(sink.calls_ == 2);
    assert(sink.last_.r == 100 && sink.last_.g == 80 && sink.last_.b == 27);  // 颜色比例不变
    ctrl.PushEmotion({255, 150, 60});            // 新表情（WINK）⇒ 同样按亮度 100 缩放
    assert(sink.calls_ == 3);
    assert(sink.last_.r == 100 && sink.last_.g == 59 && sink.last_.b == 24);
    (void)ctrl.OnAmbientWritten({255, 255, 255});  // 拉满亮度 ⇒ 恢复原幅值（255 满幅不缩放）
    assert(sink.calls_ == 4);
    assert(sink.last_.r == 255 && sink.last_.g == 150 && sink.last_.b == 60);
}

// AC-97（亮灭维度口径不变）：空闲态不发表情色（缓存）+ 亮度写入零下发（灯灭不点灯）；
// 进会话态按亮度缩放补发表情色；会话退出 → **灭 (0,0,0)**（不回落、不残留表情色常亮）。
static void test_idle_falls_back() {
    LampSink sink;
    ambient_light::AmbientLightController ctrl(&sink);
    ctrl.PushEmotion({255, 205, 70});  // 空闲态表情色不显示（缓存待进会话）
    assert(sink.calls_ == 0);
    (void)ctrl.OnAmbientWritten({30, 30, 30});   // 亮度写入（灯未点亮）：零下发、仅幅值更新
    assert(sink.calls_ == 0);
    assert(ctrl.brightness() == 30);
    ctrl.OnStateChanged(app::kAiChatting);  // 进会话态 → 按亮度 30 缩放补发表情色
    assert(sink.calls_ == 1);
    // (255,205,70) 峰值 255 → 30：round(205*30/255)=24，round(70*30/255)=8
    assert(sink.last_.r == 30 && sink.last_.g == 24 && sink.last_.b == 8);
    ctrl.OnStateChanged(framework::MainState::kRunning);     // 退出会话态 → 灭 (0,0,0)
    assert(sink.calls_ == 2);
    assert(sink.last_.r == 0 && sink.last_.g == 0 && sink.last_.b == 0);
}

// AC-96（无灯板降级）：sink 为 nullptr（GetLamp 返回 kNoLamp）时不阻断、不崩溃。
static void test_no_lamp_degrade() {
    ambient_light::AmbientLightController ctrl(nullptr);
    ctrl.OnStateChanged(app::kAiChatting);
    ctrl.PushEmotion({255, 205, 70});  // sink==nullptr：TryPush 返回 kNoLamp，不崩溃
}

// Unity 框架桩（本测试用纯 assert + main，不依赖 Unity 运行时；unity.c 以 C 链接引用，
// 故必须以 extern "C" 提供，否则 C++ 名字改编后与 unity.c 的引用符号不匹配 → 链接失败）。
extern "C" {
void setUp(void) {}
void tearDown(void) {}
}

int main() {
    test_emotion_rgb_map();
    test_push_emotion_in_session();
    test_emotion_scaled_by_user_brightness();
    test_idle_falls_back();
    test_no_lamp_degrade();
    return 0;
}
